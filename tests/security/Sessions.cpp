#include "Sessions.h"
#include <atomic>
#include <functional>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>
#include <openssl/evp.h>

using namespace Lui::Security;
namespace {
size_t Assertions=0, Cases=0;
void Check(bool Value) { ++Assertions; if(!Value)throw std::runtime_error("assertion failed"); }
void Check(Status Actual, Status Expected=Status::Ok) { Check(Actual==Expected); }
bool Empty(const Token& Value) { return Value==Token{}; }
struct ManualTime:TimeSource {
    TimeSample Value{1800000000000LL,1000}; bool Available=true;
    bool Read(TimeSample& Output) noexcept override { Output=Value; return Available; }
    void Advance(uint64_t Ms) { Value.UtcMs+=static_cast<int64_t>(Ms); Value.ElapsedMs+=Ms; }
};
Identity Principal(std::string Subject="synthetic-person") { return {"fixture-provider","https://issuer.invalid",Subject,1800000600000LL}; }
SessionBinding Recipient{"fixture-audience","fixture-device","fixture-channel"};
HandleBinding Resource{"fixture-read","fixture-resource","revision-1"};
struct Fixture {
    ManualTime Time;
    SessionStore Store;
    Token Session{};
    Snapshot Result{};
    explicit Fixture(Limits Bounds={}):Store(Time,Bounds) { Check(Store.Create(Principal(),Recipient,10000,Session)); }
};
void Run(const char* Name, const std::function<void()>& Body) {
    Body(); ++Cases; std::cout<<"[LUI:Security] Passed "<<Name<<"\n";
}
}
int main(int Argc, char** Argv) {
    try {
        if(Argc>1) {
            if(std::string(Argv[1])=="--hash-unavailable") {
                Fixture F;
                Check(EVP_set_default_properties(nullptr,"provider=lui-unavailable-fixture")==1);
                Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::CryptoUnavailable);
                Check(F.Result.Principal.Subject.empty());
                Check(F.Store.Revoke(F.Session),Status::CryptoUnavailable);
                F.Store.Clear(); Check(F.Store.GetStatistics().Sessions==0);
                std::cout<<"[LUI:Security] HashUnavailable passed; assertions="<<Assertions<<"\n"; return 0;
            }
            // Separate process: required crypto provider unavailable, no fallback.
            Check(EVP_set_default_properties(nullptr,"provider=lui-unavailable-fixture")==1);
            ManualTime Time; SessionStore Store(Time); Token Value{};
            Check(Store.Create(Principal(),Recipient,100,Value),Status::CryptoUnavailable);
            Check(Empty(Value)); Check(Store.GetStatistics().Sessions==0);
            std::cout<<"[LUI:Security] CryptoUnavailable passed; assertions="<<Assertions<<"\n"; return 0;
        }
        Run("exact identity and recipient binding",[] {
            Fixture F; Check(!Empty(F.Session)); Check(F.Store.Validate(F.Session,Recipient,F.Result));
            Check(F.Result.Principal.Issuer==Principal().Issuer && F.Result.Principal.Subject==Principal().Subject);
            Check(F.Result.ExpiresAtUtcMs==F.Time.Value.UtcMs+10000);
            for(unsigned Field=0;Field<3;++Field) {
                auto Other=Recipient;
                if(Field==0)Other.Audience="other"; if(Field==1)Other.Device="other"; if(Field==2)Other.Channel="other";
                Check(F.Store.Validate(F.Session,Other,F.Result),Status::Denied);
                Check(F.Result.Principal.Subject.empty() && F.Result.ExpiresAtUtcMs==0);
            }
        });
        Run("input and lifetime bounds",[] {
            ManualTime Time; SessionStore Store(Time); Token Value{}; auto Who=Principal();
            Who.Subject.clear(); Check(Store.Create(Who,Recipient,1,Value),Status::InvalidInput);
            Who=Principal(); Who.Issuer=std::string(2049,'x'); Check(Store.Create(Who,Recipient,1,Value),Status::InvalidInput);
            Who=Principal(); Who.Subject=std::string("a\0b",3); Check(Store.Create(Who,Recipient,1,Value),Status::InvalidInput);
            Who=Principal(); Who.ExpiresAtUtcMs=Time.Value.UtcMs; Check(Store.Create(Who,Recipient,1,Value),Status::InvalidInput);
            Check(Store.Create(Principal(),Recipient,0,Value),Status::InvalidInput);
            Check(Store.Create(Principal(),Recipient,3600001,Value),Status::InvalidInput);
            Check(Empty(Value)); Check(Store.GetStatistics().Sessions==0);
            Limits Bad{}; Bad.Sessions=4097; SessionStore Invalid(Time,Bad);
            Check(Invalid.Create(Principal(),Recipient,1,Value),Status::InvalidInput);
            Bad={}; Bad.Handles=0; SessionStore InvalidHandles(Time,Bad);
            Check(InvalidHandles.Create(Principal(),Recipient,1,Value),Status::InvalidInput);
        });
        Run("exact expiry and after-wait check",[] {
            Fixture F; F.Time.Advance(9999); Check(F.Store.Validate(F.Session,Recipient,F.Result));
            F.Time.Advance(1); Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::Denied);
            Check(F.Result.Principal.Subject.empty()); Check(F.Store.GetStatistics().Sessions==0);
        });
        Run("identity expiry caps session and handle",[] {
            ManualTime Time; SessionStore Store(Time); auto Who=Principal(); Who.ExpiresAtUtcMs=Time.Value.UtcMs+50;
            Token Session{}, Handle{}; Snapshot Result{};
            Check(Store.Create(Who,Recipient,1000,Session));
            Check(Store.IssueHandle(Session,Recipient,Resource,1000,Handle));
            Check(Store.ResolveHandle(Handle,Session,Recipient,Resource,Result)); Check(Result.ExpiresAtUtcMs==Who.ExpiresAtUtcMs);
            Time.Advance(50); Check(Store.ResolveHandle(Handle,Session,Recipient,Resource,Result),Status::Denied);
            Check(Store.GetStatistics().Sessions==0 && Store.GetStatistics().Handles==0);
        });
        Run("elapsed deadline independently expires",[] {
            ManualTime Time; SessionStore Store(Time); Token Session{}; Snapshot Result{};
            Check(Store.Create(Principal(),Recipient,100,Session));
            Time.Value.UtcMs+=50; Time.Value.ElapsedMs+=100;
            Check(Store.Validate(Session,Recipient,Result),Status::Denied);
        });
        Run("resource purpose revision and session binding",[] {
            Fixture F; Token Handle{}, OtherSession{};
            Check(F.Store.IssueHandle(F.Session,Recipient,Resource,1000,Handle));
            Check(F.Store.ResolveHandle(Handle,F.Session,Recipient,Resource,F.Result));
            for(unsigned Field=0;Field<3;++Field) {
                auto Other=Resource;
                if(Field==0)Other.Purpose="other"; if(Field==1)Other.Resource="other"; if(Field==2)Other.Revision="other";
                Check(F.Store.ResolveHandle(Handle,F.Session,Recipient,Other,F.Result),Status::Denied);
                Check(F.Result.Principal.Subject.empty());
            }
            Check(F.Store.Create(Principal(),Recipient,10000,OtherSession));
            Check(F.Store.ResolveHandle(Handle,OtherSession,Recipient,Resource,F.Result),Status::Denied);
            auto Changed=Handle; Changed[0]^=1;
            Check(F.Store.ResolveHandle(Changed,F.Session,Recipient,Resource,F.Result),Status::Denied);
            Check(F.Store.Validate(Token{},Recipient,F.Result),Status::Denied);
        });
        Run("handle expiry and reuse of bounded capacity",[] {
            Fixture F({1,1,10000,1000}); Token First{}, Second{};
            Check(F.Store.IssueHandle(F.Session,Recipient,Resource,10,First));
            Check(F.Store.IssueHandle(F.Session,Recipient,Resource,10,Second),Status::Capacity); Check(Empty(Second));
            F.Time.Advance(10); Check(F.Store.ResolveHandle(First,F.Session,Recipient,Resource,F.Result),Status::Denied);
            Check(F.Store.IssueHandle(F.Session,Recipient,Resource,10,Second));
            Check(F.Store.GetStatistics().Handles==1);
        });
        Run("session capacity and expired pruning",[] {
            Fixture F({1,2,10000,1000}); Token Second{};
            Check(F.Store.Create(Principal(),Recipient,1,Second),Status::Capacity); Check(Empty(Second));
            F.Time.Advance(10000); Check(F.Store.Create(Principal(),Recipient,1,Second));
            Check(F.Store.GetStatistics().Sessions==1);
        });
        Run("local session revocation retires child handles",[] {
            Fixture F; Token Handle{}; Check(F.Store.IssueHandle(F.Session,Recipient,Resource,1000,Handle));
            Check(F.Store.Revoke(F.Session)); Check(F.Store.Revoke(F.Session));
            Check(F.Store.ResolveHandle(Handle,F.Session,Recipient,Resource,F.Result),Status::Denied);
            Check(F.Store.GetStatistics().Sessions==0 && F.Store.GetStatistics().Handles==0);
        });
        Run("identity revocation preserves other issuer and provider",[] {
            Fixture F; Token Same{}, Issuer{}, Provider{}; auto Who=Principal();
            Check(F.Store.Create(Who,Recipient,1000,Same));
            Who.Issuer="https://other.invalid"; Check(F.Store.Create(Who,Recipient,1000,Issuer));
            Who=Principal(); Who.Provider="other-provider"; Check(F.Store.Create(Who,Recipient,1000,Provider));
            F.Store.RevokeIdentity(Principal().Provider,Principal().Issuer,Principal().Subject);
            Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::Denied);
            Check(F.Store.Validate(Same,Recipient,F.Result),Status::Denied);
            Check(F.Store.Validate(Issuer,Recipient,F.Result)); Check(F.Store.Validate(Provider,Recipient,F.Result));
        });
        Run("unavailable time fails closed and cannot be cleared away",[] {
            Fixture F; Token Handle{}; Check(F.Store.IssueHandle(F.Session,Recipient,Resource,100,Handle));
            F.Time.Available=false; Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::ClockUnavailable);
            Check(F.Result.Principal.Subject.empty());
            auto Stats=F.Store.GetStatistics(); Check(Stats.ClockFaulted && Stats.Sessions==0 && Stats.Handles==0);
            F.Time.Available=true; F.Store.Clear();
            Check(F.Store.Create(Principal(),Recipient,100,Handle),Status::ClockUnavailable); Check(Empty(Handle));
        });
        Run("UTC rollback elapsed rollback and forward discontinuity",[] {
            for(unsigned Mode=0;Mode<3;++Mode) {
                Fixture F;
                if(Mode==0)--F.Time.Value.UtcMs;
                if(Mode==1)--F.Time.Value.ElapsedMs;
                if(Mode==2)F.Time.Value.UtcMs+=1001;
                Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::ClockUnavailable);
                Check(F.Store.GetStatistics().ClockFaulted);
            }
        });
        Run("clock drift is cumulative from anchor",[] {
            Fixture F;
            F.Time.Value.UtcMs+=600; Check(F.Store.Validate(F.Session,Recipient,F.Result));
            F.Time.Value.UtcMs+=600; Check(F.Store.Validate(F.Session,Recipient,F.Result),Status::ClockUnavailable);
        });
        Run("deadline overflow and upper UTC boundary",[] {
            ManualTime Time; Time.Value.ElapsedMs=std::numeric_limits<uint64_t>::max()-5;
            SessionStore Store(Time); Token Value{};
            Check(Store.Create(Principal(),Recipient,10,Value),Status::InvalidInput); Check(Empty(Value));
            ManualTime High; High.Value.UtcMs=std::numeric_limits<int64_t>::max()-10;
            auto Who=Principal(); Who.ExpiresAtUtcMs=std::numeric_limits<int64_t>::max();
            SessionStore Upper(High); Snapshot Result{};
            Check(Upper.Create(Who,Recipient,100,Value)); High.Advance(10);
            Check(Upper.Validate(Value,Recipient,Result),Status::Denied);
        });
        Run("restart invalidates retained tokens",[] {
            Fixture F; Token Handle{}; Check(F.Store.IssueHandle(F.Session,Recipient,Resource,100,Handle));
            SessionStore Restart(F.Time);
            Check(Restart.Validate(F.Session,Recipient,F.Result),Status::Denied);
            Check(Restart.ResolveHandle(Handle,F.Session,Recipient,Resource,F.Result),Status::Denied);
        });
        Run("real CSPRNG tokens unique in fixture sample",[] {
            ManualTime Time; SessionStore Store(Time,{1024,1024,10000,1000}); std::set<Token> Values;
            for(unsigned Index=0;Index<1024;++Index) { Token Value{}; Check(Store.Create(Principal(),Recipient,100,Value)); Check(Values.insert(Value).second); }
            Check(Store.GetStatistics().Sessions==1024); Store.Clear(); Check(Store.GetStatistics().Sessions==0);
        });
        Run("retirement independent of retained caller tokens",[] {
            Fixture F; std::vector<Token> Retained;
            for(unsigned Index=0;Index<2000;++Index) {
                Token Session{}, Handle{}; Check(F.Store.Create(Principal(),Recipient,100,Session));
                Check(F.Store.IssueHandle(Session,Recipient,Resource,100,Handle)); Retained.push_back(Session); Retained.push_back(Handle);
                Check(F.Store.Revoke(Session)); Check(F.Store.GetStatistics().Handles==0);
            }
            Check(Retained.size()==4000); Check(F.Store.GetStatistics().Sessions==1);
        });
        Run("concurrent capacity bound",[] {
            ManualTime Time; SessionStore Store(Time,{64,64,1000,1000}); std::atomic<unsigned> Accepted{0}, Refused{0}, Failed{0};
            std::vector<std::thread> Threads;
            for(unsigned Worker=0;Worker<10;++Worker)Threads.emplace_back([&] {
                for(unsigned Index=0;Index<10;++Index) { Token Value{}; auto Result=Store.Create(Principal(),Recipient,100,Value);
                    if(Result==Status::Ok)++Accepted; else if(Result==Status::Capacity && Empty(Value))++Refused; else ++Failed;
                }
            });
            for(auto& Thread:Threads)Thread.join();
            Check(Accepted==64 && Refused==36 && Failed==0); Check(Store.GetStatistics().Sessions==64);
        });
        Run("revocation versus validation serialization",[] {
            Fixture F;
            for(unsigned Round=0;Round<64;++Round) {
                Token Session{}, Handle{}; Check(F.Store.Create(Principal(),Recipient,100,Session));
                Check(F.Store.IssueHandle(Session,Recipient,Resource,100,Handle));
                std::atomic<bool> Start{false}; Status Validated=Status::InvalidInput, Revoked=Status::InvalidInput;
                std::thread Reader([&] { while(!Start.load())std::this_thread::yield(); Snapshot Value{}; Validated=F.Store.ResolveHandle(Handle,Session,Recipient,Resource,Value); });
                std::thread Writer([&] { while(!Start.load())std::this_thread::yield(); Revoked=F.Store.Revoke(Session); });
                Start=true; Reader.join(); Writer.join();
                Check(Validated==Status::Ok || Validated==Status::Denied); Check(Revoked);
                Check(F.Store.ResolveHandle(Handle,Session,Recipient,Resource,F.Result),Status::Denied);
            }
        });
        Run("system time observation smoke only",[] {
            TimeSample First{}, Second{}; Check(ReadSystemTime(First)); Check(ReadSystemTime(Second));
            Check(First.UtcMs>0 && Second.ElapsedMs>=First.ElapsedMs);
        });
        std::cout<<"[LUI:Security] Completed cases="<<Cases<<" assertions="<<Assertions<<"; synthetic identity only\n";
        return 0;
    } catch(const std::exception&) {
        std::cerr<<"[LUI:Security] Failed case="<<(Cases+1)<<" assertion="<<Assertions<<"\n"; return 1;
    }
}
