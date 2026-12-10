#include "Authority.h"
#include <mutex>
#include <limits>

namespace Lui::Security {
namespace Detail {
struct AuthorityState {
    std::mutex Mutex;
    uint64_t Epoch=1, Pending=0;
    bool Blocked=false,Closed=false;
};
}
AuthorityGate::AuthorityGate():State(std::make_shared<Detail::AuthorityState>()) {}
AuthorityGate::~AuthorityGate() { Close(); }
Status AuthorityGate::Capture(std::unique_ptr<OutputLease>& Output) {
    Output.reset(); std::lock_guard<std::mutex> Lock(State->Mutex);
    if(State->Closed || State->Blocked)return Status::Denied;
    auto Value=std::unique_ptr<OutputLease>(new OutputLease(State)); Value->Epoch=State->Epoch; Output=std::move(Value); return Status::Ok;
}
Status AuthorityGate::BeginChange(std::unique_ptr<AuthorityChange>& Output) {
    // Output destruction can acquire this mutex; always drain before locking.
    Output.reset(); std::lock_guard<std::mutex> Lock(State->Mutex);
    if(State->Closed)return Status::Denied;
    if(State->Pending)return Status::Capacity;
    if(State->Epoch==std::numeric_limits<uint64_t>::max()) { State->Closed=true; return Status::Denied; }
    auto Value=std::unique_ptr<AuthorityChange>(new AuthorityChange(State));
    ++State->Epoch; State->Blocked=true; State->Pending=State->Epoch;
    Value->Id=State->Pending; Output=std::move(Value); return Status::Ok;
}
Status AuthorityGate::CaptureForChange(AuthorityChange& Change,std::unique_ptr<OutputLease>& Output) {
    Output.reset();std::lock_guard<std::mutex> Lock(State->Mutex);
    if(State->Closed || !State->Blocked || Change.State!=State || !Change.Id || Change.Id!=State->Pending)return Status::Denied;
    auto Value=std::unique_ptr<OutputLease>(new OutputLease(State));Value->Epoch=State->Epoch;Output=std::move(Value);return Status::Ok;
}
Status AuthorityGate::CompleteChange(AuthorityChange& Change) {
    std::lock_guard<std::mutex> Lock(State->Mutex);
    if(Change.State!=State || State->Closed || !Change.Id || Change.Id!=State->Pending)return Status::Denied;
    Change.Id=0; State->Pending=0; State->Blocked=false; return Status::Ok;
}
AuthorityChange::~AuthorityChange() {
    std::lock_guard<std::mutex> Lock(State->Mutex);
    if(Id && State->Pending==Id)State->Pending=0; // Abandonment never unblocks.
}
Status AuthorityGate::Admit(OutputLease& Lease,const std::function<void()>& Admission) {
    std::lock_guard<std::mutex> Lock(State->Mutex);
    if(Lease.State!=State || Lease.Consumed)return Status::Denied;
    Lease.Consumed=true;
    if(State->Closed || State->Blocked || Lease.Epoch!=State->Epoch)return Status::Denied;
    Admission(); return Status::Ok;
}
void AuthorityGate::Synchronize(const std::function<void()>& Mutation) {
    std::lock_guard<std::mutex> Lock(State->Mutex); Mutation();
}
void AuthorityGate::Close() { std::lock_guard<std::mutex> Lock(State->Mutex); State->Closed=true; State->Blocked=true; }
}
