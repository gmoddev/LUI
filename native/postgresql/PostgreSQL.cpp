#include "PostgreSQL.h"
#include "ResultSize.h"
#include "../credentials/Resolve.h"
#include <libpq-fe.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>
#if defined(_WIN32)
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#else
#include <poll.h>
extern char** environ;
#endif

namespace Lui::PostgreSQL {
namespace {
using Json=nlohmann::json;
using Clock=std::chrono::steady_clock;
constexpr uint32_t PacketBytes=1048576;
struct Profile {
    std::string Id,Address,Host,Port,Database,User,RootCertificate;
    Lui::Credentials::Secret Password;
    bool Insecure=false;
    uint32_t Connections=4,Pending=32,TimeoutMs=30000,IdleTransactionTimeoutMs=300000,Rows=1024,ResultBytes=PacketBytes;
};
std::string ReadFile(const std::filesystem::path& Path,size_t Maximum) {
    std::ifstream Stream(Path,std::ios::binary);
    if(!Stream) throw std::runtime_error("InvalidPostgreSQLProfile");
    Stream.seekg(0,std::ios::end);const auto Size=Stream.tellg();
    if(Size<0 || static_cast<uint64_t>(Size)>Maximum) throw std::runtime_error("InvalidPostgreSQLProfile");
    Stream.seekg(0);std::string Bytes(static_cast<size_t>(Size),'\0');
    if(!Stream.read(Bytes.data(),Bytes.size())) throw std::runtime_error("InvalidPostgreSQLProfile");return Bytes;
}
bool HasAmbientConfiguration() {
#if defined(_WIN32)
    auto* Block=GetEnvironmentStringsW();if(!Block) return true;
    bool Found=false;
    for(auto* Item=Block;*Item;Item+=std::wcslen(Item)+1) if((Item[0]==L'P'||Item[0]==L'p') && (Item[1]==L'G'||Item[1]==L'g')) {Found=true;break;}
    FreeEnvironmentStringsW(Block);return Found;
#else
    for(auto** Item=environ;Item && *Item;++Item) if((*Item)[0]=='P' && (*Item)[1]=='G') return true;
    return false;
#endif
}
Profile LoadProfile(const std::string& File) {
    if(HasAmbientConfiguration()) throw std::runtime_error("AmbientPostgreSQLEnvironmentDenied");
    const auto Input=Json::parse(ReadFile(std::filesystem::u8path(File),16384));
    if(!Input.is_object()) throw std::runtime_error("InvalidPostgreSQLProfile");
    const std::vector<std::string> Allowed{"Id","Address","Host","Port","Database","User","PasswordFile","Credential","RootCertificate","AllowInsecureLoopback","MaxConnections","MaxPending","TimeoutMs","IdleTransactionTimeoutMs","MaxRows","MaxResultBytes"};
    for(auto Item=Input.begin();Item!=Input.end();++Item)
        if(std::find(Allowed.begin(),Allowed.end(),Item.key())==Allowed.end()) throw std::runtime_error("InvalidPostgreSQLProfile");
    auto Text=[&](const char* Key,size_t Max) {
        const auto Value=Input.at(Key).get<std::string>();
        if(Value.empty() || Value.size()>Max || Value.find('\0')!=std::string::npos) throw std::runtime_error("InvalidPostgreSQLProfile");return Value;
    };
    auto Number=[&](const char* Key,uint32_t Default,uint32_t Maximum=UINT32_MAX) {
        if(!Input.contains(Key)) return Default;
        const auto& Value=Input.at(Key);
        if(!Value.is_number_unsigned() || !Value.get<uint64_t>() || Value.get<uint64_t>()>Maximum) throw std::runtime_error("InvalidPostgreSQLProfile");
        return Value.get<uint32_t>();
    };
    Profile Value;Value.Id=Text("Id",64);Value.Address=Text("Address",64);Value.Host=Text("Host",253);
    if(!std::all_of(Value.Id.begin(),Value.Id.end(),[](unsigned char C){return (C>='A'&&C<='Z')||(C>='a'&&C<='z')||(C>='0'&&C<='9')||C=='_'||C=='.'||C=='-';})) throw std::runtime_error("InvalidPostgreSQLProfile");
    if(!std::all_of(Value.Address.begin(),Value.Address.end(),[](unsigned char C){return (C>='0'&&C<='9')||(C>='a'&&C<='f')||(C>='A'&&C<='F')||C=='.'||C==':';})) throw std::runtime_error("InvalidPostgreSQLProfile");
    Value.Port=std::to_string(Number("Port",5432,65535));Value.Database=Text("Database",128);Value.User=Text("User",128);
    if(Input.contains("PasswordFile")==Input.contains("Credential"))throw std::runtime_error("InvalidPostgreSQLProfile");
    auto Source=Lui::Credentials::Kind::File;std::string Reference;
    if(Input.contains("Credential")) {
        const auto& Credential=Input.at("Credential");
        if(!Credential.is_object() || Credential.size()!=2 || !Credential.contains("Kind") || !Credential.at("Kind").is_string())throw std::runtime_error("InvalidPostgreSQLProfile");
        const auto Kind=Credential.at("Kind").get<std::string>();
        if(Kind=="WindowsDpapi" && Credential.contains("Path") && Credential.at("Path").is_string()) {Source=Lui::Credentials::Kind::WindowsDpapi;Reference=Credential.at("Path").get<std::string>();}
        else if(Kind=="Supervisor" && Credential.contains("Id") && Credential.at("Id").is_string()) {Source=Lui::Credentials::Kind::Supervisor;Reference=Credential.at("Id").get<std::string>();}
        else throw std::runtime_error("InvalidPostgreSQLProfile");
    } else Reference=Text("PasswordFile",4096);
    const auto CredentialStatus=Lui::Credentials::Resolve(Source,Reference,Value.Password);
    if(CredentialStatus!=Lui::Credentials::Status::Ok) {
        if(!Input.contains("Credential"))throw std::runtime_error("InvalidPostgreSQLProfile");
        throw std::runtime_error(CredentialStatus==Lui::Credentials::Status::Unsupported?"ProtectedCredentialUnsupported":"ProtectedCredentialUnavailable");
    }
    Value.Insecure=Input.value("AllowInsecureLoopback",false);
    if(Value.Insecure && Value.Address!="127.0.0.1" && Value.Address!="::1") throw std::runtime_error("InvalidPostgreSQLProfile");
    if(!Value.Insecure) {Value.RootCertificate=Text("RootCertificate",4096);if(!std::filesystem::u8path(Value.RootCertificate).is_absolute()) throw std::runtime_error("InvalidPostgreSQLProfile");}
    Value.Connections=Number("MaxConnections",4);Value.Pending=Number("MaxPending",32);
    Value.TimeoutMs=Number("TimeoutMs",30000,300000);Value.Rows=Number("MaxRows",1024);
    if(Input.contains("IdleTransactionTimeoutMs")) {
        const auto& Idle=Input.at("IdleTransactionTimeoutMs");
        if(!Idle.is_number_unsigned() || Idle.get<uint64_t>()>INT32_MAX) throw std::runtime_error("InvalidPostgreSQLProfile");
        Value.IdleTransactionTimeoutMs=Idle.get<uint32_t>();
    }
    Value.ResultBytes=Number("MaxResultBytes",PacketBytes,PacketBytes);
    return Value;
}
struct Work {
    std::shared_ptr<RequestAdmission> Admission;
    RequestAdmission::Permit Permit;
    LuiNativeHostV2 Host{};
    LuiNativeIdV2 Request{},Input{},Handle{};
    uint32_t Method=0;
    std::atomic<bool> Canceled{false};
    bool SessionHeld=false,InputHeld=false,HandleHeld=false;
    mutable bool Sent=false; // Worker-only conservative handoff marker, never a retry instruction.
    Clock::time_point Deadline;
    ~Work() {
        if(HandleHeld) Host.ReleaseHandle(Host.Session,Handle);
        if(InputHeld) Host.ReleaseBytes(Host.Session,Input);
        if(SessionHeld) Host.ReleaseSession(Host.Session);
    }
};
struct Provider;
struct Worker {
    Provider* Owner;
    size_t Index;
    std::thread Thread;
    std::atomic<bool> Done{false};
    PGconn* Connection=nullptr; // Accessed by this executor only, including cancel/reset/finish.
    std::atomic<bool> Connected{false};
    uint64_t Transaction=0;
    RequestAdmission::Permit TransactionPermit;
    bool AdmissionTransaction=false;
    bool TransactionClosed=false,TransactionBusy=false,Busy=false;
    std::deque<std::shared_ptr<Work>> Exclusive;
    void Run() noexcept;
    void Disconnect();
    ~Worker(){if(Thread.joinable()) Thread.join();Disconnect();}
};
struct Provider {
    std::string Name;
    std::shared_ptr<RequestAdmission> Admission;
    Profile Config;
    LuiNativeHostV2 Host{};
    std::mutex Mutex;
    std::condition_variable Changed;
    bool Closed=false,PoolClosed=true;
    uint64_t Pool=0;
    std::map<uint64_t,std::shared_ptr<Work>> Active;
    std::map<uint64_t,Worker*> Transactions;
    std::deque<std::shared_ptr<Work>> Queue;
    std::vector<std::unique_ptr<Worker>> Workers;
    uint64_t Accepted=0,Rejected=0,Completed=0,Canceled=0,Peak=0;
    std::atomic<uint64_t> LiveConnections{0},PeakConnections{0},Notices{0};
    ~Provider() {
        Workers.clear();
    }
};
void Worker::Disconnect() {
    if(Connection) {PQfinish(Connection);Connection=nullptr;}
    if(AdmissionTransaction) {
        Owner->Admission->Transaction(TransactionPermit,false);AdmissionTransaction=false;TransactionPermit.reset();
    }
    if(Connected.exchange(false)) --Owner->LiveConnections;
}
void Notice(void* Context,const PGresult*) {++static_cast<Provider*>(Context)->Notices;}
Json Failure(const char* Code,const char* Outcome="Unknown",const char* State="") {
    return {{"Ok",false},{"Code",Code},{"Outcome",Outcome},{"SqlState",State}};
}
void Deliver(Provider& Owner,const std::shared_ptr<Work>& Item,uint32_t Status,const Json& Value,LuiNativeIdV2 Handle={}) {
    LuiNativeIdV2 Bytes{};
    if(!Status) {
        const auto Text=Value.dump();
        if(Text.size()>Owner.Config.ResultBytes) Status=LUI_NATIVE_LIMIT_EXCEEDED;
        else Status=Owner.Host.CopyBytes(Owner.Host.Session,Item->Request,Text.data(),Text.size(),&Bytes);
    }
    Owner.Host.Complete(Owner.Host.Session,Item->Request,Status,Bytes,Status?LuiNativeIdV2{}:Handle);
    if(Bytes.Value) Owner.Host.ReleaseBytes(Owner.Host.Session,Bytes);
    if(Handle.Value) Owner.Host.ReleaseHandle(Owner.Host.Session,Handle);
}
void WaitSocket(int Socket,bool Write) {
    if(Socket<0) throw std::runtime_error("ConnectionFailed");
#if defined(_WIN32)
    WSAPOLLFD Item{static_cast<SOCKET>(Socket),static_cast<SHORT>(Write?POLLOUT:POLLIN),0};WSAPoll(&Item,1,25);
#else
    pollfd Item{Socket,static_cast<short>(Write?POLLOUT:POLLIN),0};poll(&Item,1,25);
#endif
}
void Check(const Work& Item) {
    if(Item.Canceled) throw uint32_t(LUI_NATIVE_CANCELED);
    if(Clock::now()>=Item.Deadline) throw uint32_t(LUI_NATIVE_DEADLINE_EXCEEDED);
}
void CheckAdmission(const Work& Item,bool Fresh=false) {
    Check(Item);
    if(Item.Admission && (!Item.Permit || !Item.Admission->Check(Item.Permit,Item.Canceled,Fresh)))throw uint32_t(LUI_NATIVE_CAPABILITY_DENIED);
}
template<typename EffectType>
int Admit(const Work& Item,EffectType&& Effect) {
    int Result=0;
    if(Item.Admission) {
        if(!Item.Permit || !Item.Admission->Admit(Item.Permit,[&]{Check(Item);return Effect();},Result))throw uint32_t(LUI_NATIVE_CAPABILITY_DENIED);
    } else Result=Effect();
    return Result;
}
void Connect(Worker& Executor,const Work& Item) {
    if(Executor.Connection && PQstatus(Executor.Connection)==CONNECTION_OK) return;
    Executor.Disconnect();const auto& Config=Executor.Owner->Config;
    const auto Options="-c statement_timeout="+std::to_string(Config.TimeoutMs)+" -c idle_in_transaction_session_timeout="+std::to_string(Config.IdleTransactionTimeoutMs);
    const char* Keys[]={"hostaddr","host","port","dbname","user","password","sslmode","sslrootcert","sslcertmode","gssencmode","channel_binding","client_encoding","application_name","options",nullptr};
    const char* Values[]={Config.Address.c_str(),Config.Host.c_str(),Config.Port.c_str(),Config.Database.c_str(),Config.User.c_str(),Config.Password.Data(),Config.Insecure?"disable":"verify-full",Config.RootCertificate.c_str(),"disable","disable","prefer","UTF8","LUIPostgreSQL",Options.c_str(),nullptr};
    Executor.Connection=PQconnectStartParams(Keys,Values,0);
    if(!Executor.Connection) throw std::runtime_error("ConnectionFailed");
    // libpq's default notice receiver prints raw server text to stderr. Keep
    // diagnostics structured/redacted; the server retains its own notice log.
    PQsetNoticeReceiver(Executor.Connection,Notice,Executor.Owner);
    for(;;) {
        Check(Item);const auto State=PQconnectPoll(Executor.Connection);
        if(State==PGRES_POLLING_OK) break;
        if(State==PGRES_POLLING_FAILED) throw std::runtime_error("ConnectionFailed");
        WaitSocket(PQsocket(Executor.Connection),State==PGRES_POLLING_WRITING);
    }
    if(PQsetnonblocking(Executor.Connection,1)) throw std::runtime_error("ConnectionFailed");
    if(!Executor.Connected.exchange(true)) {
        const uint64_t Live=++Executor.Owner->LiveConnections;
        auto Peak=Executor.Owner->PeakConnections.load();
        while(Peak<Live && !Executor.Owner->PeakConnections.compare_exchange_weak(Peak,Live)) {}
    }
}
void CancelAndDisconnect(Worker& Executor) noexcept {
    // Cancellation acknowledgement is not a rollback/commit acknowledgement.
    // Retire this physical connection even if the separate cancel exchange succeeds.
    if(!Executor.Connection) return;
    if(auto* Cancel=PQcancelCreate(Executor.Connection)) {
        if(PQcancelStart(Cancel)) {
            const auto Limit=Clock::now()+std::chrono::milliseconds(250);
            while(Clock::now()<Limit) {
                const auto State=PQcancelPoll(Cancel);
                if(State==PGRES_POLLING_OK || State==PGRES_POLLING_FAILED) break;
                try {WaitSocket(PQcancelSocket(Cancel),State==PGRES_POLLING_WRITING);}catch(...){break;}
            }
        }
        PQcancelFinish(Cancel);
    }
    Executor.Disconnect();
}
Json Query(Worker& Executor,const Work& Item,const std::string& Sql,const Json& Parameters) {
    if(Sql.empty() || Sql.size()>65536 || Sql.find('\0')!=std::string::npos || !Parameters.is_array() || Parameters.size()>64) return Failure("InvalidQuery","NotSent");
    std::vector<std::string> Storage;std::vector<Oid> Types;std::vector<const char*> Values;
    Storage.reserve(Parameters.size());Types.reserve(Parameters.size());Values.reserve(Parameters.size());
    for(const auto& Parameter:Parameters) {
        if(Parameter.is_null()) {Storage.emplace_back();Types.push_back(0);Values.push_back(nullptr);continue;}
        if(!Parameter.is_object() || Parameter.size()!=2 || !Parameter.contains("Value") || !Parameter.contains("Oid") ||
            !Parameter.at("Value").is_string() || !Parameter.at("Oid").is_number_unsigned() || Parameter.at("Oid").get<uint64_t>()>UINT32_MAX) return Failure("InvalidQuery","NotSent");
        Storage.push_back(Parameter.at("Value").get<std::string>());
        if(Storage.back().find('\0')!=std::string::npos) return Failure("InvalidQuery","NotSent");
        Types.push_back(Parameter.at("Oid").get<uint32_t>());Values.push_back(Storage.back().c_str());
    }
    CheckAdmission(Item,true);
    if(!Admit(Item,[&]{Item.Sent=true;return PQsendQueryParams(Executor.Connection,Sql.c_str(),static_cast<int>(Values.size()),Types.data(),Values.data(),nullptr,nullptr,0);}) || !PQsetSingleRowMode(Executor.Connection)) throw std::runtime_error("ConnectionFailed");
    for(;;) {CheckAdmission(Item);const int State=Admit(Item,[&]{return PQflush(Executor.Connection);});if(!State) break;if(State<0) throw std::runtime_error("ConnectionFailed");WaitSocket(PQsocket(Executor.Connection),true);}
    Json Result{{"Ok",true},{"Columns",Json::array()},{"Rows",Json::array()},{"AffectedRows",""},{"Command",""},{"Outcome","Completed"}};
    uint64_t Estimate=256;bool Columns=false;
    for(;;) {
        while(PQisBusy(Executor.Connection)) {CheckAdmission(Item);WaitSocket(PQsocket(Executor.Connection),false);if(!PQconsumeInput(Executor.Connection)) throw std::runtime_error("ConnectionFailed");}
        std::unique_ptr<PGresult,decltype(&PQclear)> Raw(PQgetResult(Executor.Connection),PQclear);
        if(!Raw) break;
        const auto State=PQresultStatus(Raw.get());
        if(State==PGRES_COPY_IN || State==PGRES_COPY_OUT || State==PGRES_COPY_BOTH) {Executor.Disconnect();return Failure("CopyUnsupported");}
        if(State!=PGRES_SINGLE_TUPLE && State!=PGRES_TUPLES_OK && State!=PGRES_COMMAND_OK) {
            const char* SqlState=PQresultErrorField(Raw.get(),PG_DIAG_SQLSTATE);
            const bool Valid=SqlState && std::strlen(SqlState)==5 && std::all_of(SqlState,SqlState+5,[](unsigned char C){return (C>='0'&&C<='9')||(C>='A'&&C<='Z');});
            Result=Failure("SqlError","KnownFailure",Valid?SqlState:"");continue;
        }
        if(!Result.at("Ok").get<bool>()) continue;
        const int Count=PQnfields(Raw.get());
        if(Count>128) {Executor.Disconnect();return Failure("ResultLimit");}
        if(!Columns) {
            for(int Column=0;Column<Count;++Column) {
                const auto* Name=PQfname(Raw.get(),Column);Estimate+=64;
                if(!AddJsonStringBytes(Estimate,Executor.Owner->Config.ResultBytes,Name,std::strlen(Name))) {Executor.Disconnect();return Failure("ResultLimit");}
                Result["Columns"].push_back({{"Name",Name},{"Oid",PQftype(Raw.get(),Column)},{"Format","Text"}});
            }
            Columns=true;
        }
        for(int Row=0;Row<PQntuples(Raw.get());++Row) {
            if(Result["Rows"].size()>=Executor.Owner->Config.Rows) {Executor.Disconnect();return Failure("ResultLimit");}
            Json Cells=Json::array();
            for(int Column=0;Column<Count;++Column) {
                Estimate+=8;
                const bool Null=PQgetisnull(Raw.get(),Row,Column)!=0;
                if(Null)Estimate+=4;
                if((Null && Estimate>Executor.Owner->Config.ResultBytes) || (!Null && !AddJsonStringBytes(Estimate,Executor.Owner->Config.ResultBytes,PQgetvalue(Raw.get(),Row,Column),PQgetlength(Raw.get(),Row,Column)))) {Executor.Disconnect();return Failure("ResultLimit");}
                if(Null) Cells.push_back(nullptr);
                else Cells.push_back(std::string(PQgetvalue(Raw.get(),Row,Column),PQgetlength(Raw.get(),Row,Column)));
            }
            Result["Rows"].push_back(std::move(Cells));
        }
        Result["Command"]=PQcmdStatus(Raw.get());Result["AffectedRows"]=PQcmdTuples(Raw.get());
    }
    if(PQstatus(Executor.Connection)!=CONNECTION_OK) throw std::runtime_error("ConnectionFailed");
    CheckAdmission(Item);
    return Result;
}
void Reset(Worker& Executor,const Work& Item) {
    if(!Executor.Connection) return;
    if(PQtransactionStatus(Executor.Connection)!=PQTRANS_IDLE) {Executor.Disconnect();return;}
    try {if(!Query(Executor,Item,"DISCARD ALL",Json::array()).at("Ok").get<bool>()) Executor.Disconnect();}
    catch(...) {Executor.Disconnect();}
}
void Worker::Run() noexcept {
    for(;;) {
        std::shared_ptr<Work> Item;bool Cleanup=false,Expired=false;
        {
            std::unique_lock<std::mutex> Lock(Owner->Mutex);
            auto Ready=[&]{return Owner->Closed || TransactionClosed || !Exclusive.empty() || (Owner->PoolClosed && !Transaction) || (!Transaction && !Owner->Queue.empty()) ||
                (!Owner->Queue.empty() && (Owner->Queue.front()->Canceled || Clock::now()>=Owner->Queue.front()->Deadline));};
            while(!Ready()) {
                if(Owner->Queue.empty()) Owner->Changed.wait(Lock);
                else {
                    // wait_until releases the mutex. Another executor may pop
                    // and retire this Work before it returns; never borrow a
                    // field from the queue across that unlocked interval.
                    const auto Deadline=Owner->Queue.front()->Deadline;
                    Owner->Changed.wait_until(Lock,Deadline);
                }
            }
            if(Owner->Closed) break;
            if(Owner->PoolClosed && !Transaction && Exclusive.empty() && Owner->Queue.empty()) break;
            if(TransactionClosed) {Owner->Transactions.erase(Transaction);Transaction=0;TransactionClosed=false;TransactionBusy=false;Cleanup=true;}
            else if(!Owner->Queue.empty() && (Owner->Queue.front()->Canceled || Clock::now()>=Owner->Queue.front()->Deadline)) {
                Item=std::move(Owner->Queue.front());Owner->Queue.pop_front();Expired=true;
            }
            else if(!Exclusive.empty()) {Item=std::move(Exclusive.front());Exclusive.pop_front();Busy=true;}
            else if(!Transaction && !Owner->Queue.empty()) {Item=std::move(Owner->Queue.front());Owner->Queue.pop_front();Busy=true;}
        }
        if(Cleanup) {Disconnect();continue;} // Closing a transaction always retires its connection.
        if(!Item) continue;
        if(Expired) {
            {std::lock_guard<std::mutex> Lock(Owner->Mutex);Owner->Active.erase(Item->Request.Value);++Owner->Completed;}
            Owner->Host.Complete(Owner->Host.Session,Item->Request,Item->Canceled?LUI_NATIVE_CANCELED:LUI_NATIVE_DEADLINE_EXCEEDED,{},{});
            continue; // Expiring queued work must never touch another transaction's connection.
        }
        uint32_t Status=0;Json Output;LuiNativeIdV2 ResultHandle{};bool Terminal=Item->Method==4 || Item->Method==5;
        try {
            Check(*Item);
            const void* Bytes=nullptr;uint64_t Length=0;
            if(Owner->Host.ViewBytes(Owner->Host.Session,Item->Input,&Bytes,&Length)) throw uint32_t(LUI_NATIVE_INVALID_ARGUMENT);
            const auto Input=Json::parse(static_cast<const char*>(Bytes),static_cast<const char*>(Bytes)+Length);
            if(!Input.is_object()) throw uint32_t(LUI_NATIVE_INVALID_ARGUMENT);
            Connect(*this,*Item);
            if(Item->Admission && Transaction && TransactionPermit!=Item->Permit)throw uint32_t(LUI_NATIVE_CAPABILITY_DENIED);
            if(Item->Method==1 || Item->Method==3) {
                Output=Query(*this,*Item,Input.at("Sql").get<std::string>(),Input.at("Parameters"));
                if(Connection) {
                    const auto State=PQtransactionStatus(Connection);
                    if((Item->Method==1 && State!=PQTRANS_IDLE) || (Item->Method==3 && State!=PQTRANS_INTRANS && State!=PQTRANS_INERROR)) {Output=Failure("TransactionStateChanged");Disconnect();}
                }
            } else if(Item->Method==2) {
                const auto Isolation=Input.value("Isolation",std::string("ReadCommitted"));
                const char* Level=Isolation=="ReadCommitted"?"READ COMMITTED":Isolation=="RepeatableRead"?"REPEATABLE READ":Isolation=="Serializable"?"SERIALIZABLE":nullptr;
                if(!Level) throw uint32_t(LUI_NATIVE_INVALID_ARGUMENT);
                Output=Query(*this,*Item,std::string("BEGIN ISOLATION LEVEL ")+Level+(Input.value("ReadOnly",false)?" READ ONLY":" READ WRITE"),Json::array());
                if(Output.at("Ok").get<bool>()) {
                    Status=Owner->Host.CreateHandle(Owner->Host.Session,2,&ResultHandle);
                    if(!Status) {
                        if(Item->Admission) {TransactionPermit=Item->Permit;Item->Admission->Transaction(TransactionPermit,true);AdmissionTransaction=true;}
                        std::lock_guard<std::mutex> Lock(Owner->Mutex);Transaction=ResultHandle.Value;Owner->Transactions.emplace(Transaction,this);
                    }
                    else Disconnect();
                }
            } else {
                Output=Query(*this,*Item,Item->Method==4?"COMMIT":"ROLLBACK",Json::array());
                if(Output.at("Ok").get<bool>()) {
                    const bool Committed=Item->Method==4 && Output.at("Command")=="COMMIT";
                    Output["Outcome"]=Committed?"Committed":"RolledBack";
                    if(Item->Method==4 && !Committed) Output["Ok"]=false;
                }
                if(AdmissionTransaction) {Owner->Admission->Transaction(TransactionPermit,false);AdmissionTransaction=false;TransactionPermit.reset();}
            }
            if(Item->Method==1 || Terminal) Reset(*this,*Item);
        } catch(uint32_t Code) {Status=Code;CancelAndDisconnect(*this);}
        catch(const Json::exception&) {Status=LUI_NATIVE_INVALID_ARGUMENT;Disconnect();}
        catch(...) {Output=Failure("ConnectionFailed",Item->Sent?"Unknown":"NotSent");Disconnect();}
        if(Item->Canceled) {Status=LUI_NATIVE_CANCELED;CancelAndDisconnect(*this);}
        if(!Connection && Transaction) Terminal=true;
        {
            std::lock_guard<std::mutex> Lock(Owner->Mutex);
            if(Terminal) {Owner->Transactions.erase(Transaction);Transaction=0;}
            TransactionBusy=false;Busy=false;
            Owner->Active.erase(Item->Request.Value);++Owner->Completed;if(Item->Canceled) ++Owner->Canceled;
        }
        try {Deliver(*Owner,Item,Status,Output,ResultHandle);}catch(...) {if(ResultHandle.Value) Owner->Host.ReleaseHandle(Owner->Host.Session,ResultHandle);Owner->Host.Complete(Owner->Host.Session,Item->Request,LUI_NATIVE_LIMIT_EXCEEDED,{},{});}
        Owner->Changed.notify_all();
    }
    Disconnect();Done=true;
}
void LUI_CALL Start(void* Context,LuiNativeIdV2 Request,uint32_t Method,LuiNativeIdV2 Input,LuiNativeIdV2 Handle) {
    auto& Owner=*static_cast<Provider*>(Context);
    uint32_t Status=LUI_NATIVE_LIMIT_EXCEEDED;
    try {
        auto Item=std::make_shared<Work>();Item->Host=Owner.Host;Item->Request=Request;Item->Input=Input;Item->Handle=Handle;Item->Method=Method;
        if(Owner.Admission && Method>=1 && Method<=5) {
            Item->Admission=Owner.Admission;Item->Permit=Owner.Admission->Capture();
            if(!Item->Permit) {Owner.Host.Complete(Owner.Host.Session,Request,LUI_NATIVE_CAPABILITY_DENIED,{},{});return;}
        }
        Item->Deadline=Clock::now()+std::chrono::milliseconds(Owner.Config.TimeoutMs);
        std::unique_lock<std::mutex> Lock(Owner.Mutex);
        if(Owner.Closed) Status=LUI_NATIVE_CLOSED;
        else if(Method==0) {
            const void* Bytes=nullptr;uint64_t Length=0;Status=Owner.Host.ViewBytes(Owner.Host.Session,Input,&Bytes,&Length);
            if(Status) throw Status;
            const auto Value=Json::parse(static_cast<const char*>(Bytes),static_cast<const char*>(Bytes)+Length);
            if(Value!=Json{{"Profile",Owner.Config.Id}}) Status=LUI_NATIVE_CAPABILITY_DENIED;
            else if(Owner.Pool && (!Owner.PoolClosed || !Owner.Active.empty() || !Owner.Transactions.empty() ||
                !std::all_of(Owner.Workers.begin(),Owner.Workers.end(),[](const auto& Value){return Value->Done.load();}))) Status=LUI_NATIVE_WOULD_BLOCK;
            else {
                for(auto& Executor:Owner.Workers) if(Executor->Thread.joinable()) Executor->Thread.join();
                Owner.Workers.clear();
                LuiNativeIdV2 Pool{};Status=Owner.Host.CreateHandle(Owner.Host.Session,1,&Pool);
                if(!Status) {Owner.Pool=Pool.Value;Owner.PoolClosed=false;Lock.unlock();Deliver(Owner,Item,0,Json{{"Ok",true},{"Lazy",true}},Pool);return;}
            }
        } else if(Method==6) {
            if(Owner.PoolClosed || Handle.Value!=Owner.Pool) Status=LUI_NATIVE_CLOSED;
            else {Json Value{{"Ok",true},{"Executors",Owner.Workers.size()},{"Connections",Owner.LiveConnections.load()},{"PeakConnections",Owner.PeakConnections.load()},{"Pending",Owner.Active.size()},{"Transactions",Owner.Transactions.size()},{"Accepted",Owner.Accepted},{"Rejected",Owner.Rejected},{"Completed",Owner.Completed},{"Canceled",Owner.Canceled},{"Notices",Owner.Notices.load()},{"PeakPending",Owner.Peak}};Lock.unlock();Deliver(Owner,Item,0,Value);return;}
        } else if(Owner.PoolClosed || ((Method==1 || Method==2) && Handle.Value!=Owner.Pool)) Status=LUI_NATIVE_CLOSED;
        else if(Owner.Active.size()>=Owner.Config.Pending) {Status=LUI_NATIVE_WOULD_BLOCK;++Owner.Rejected;}
        else {
            Worker* Executor=nullptr;
            if(Method>=3) {
                const auto Found=Owner.Transactions.find(Handle.Value);
                if(Found==Owner.Transactions.end() || Found->second->TransactionClosed) Status=LUI_NATIVE_CLOSED;
                else if(Found->second->TransactionBusy) Status=LUI_NATIVE_WOULD_BLOCK;
                else {Executor=Found->second;Status=0;}
            } else Status=0;
            if(!Status) {
                Status=Owner.Host.RetainSession(Owner.Host.Session);Item->SessionHeld=!Status;
                if(!Status) {Status=Owner.Host.RetainBytes(Owner.Host.Session,Input);Item->InputHeld=!Status;}
                if(!Status) {Status=Owner.Host.RetainHandle(Owner.Host.Session,Handle);Item->HandleHeld=!Status;}
                if(!Status) {
                    Owner.Active.emplace(Request.Value,Item);
                    try {
                        if(Executor) {Executor->Exclusive.push_back(Item);Executor->TransactionBusy=true;}
                        else {
                            const auto Idle=std::count_if(Owner.Workers.begin(),Owner.Workers.end(),[](const auto& Value){return !Value->Busy && !Value->Transaction;});
                            if(Owner.Queue.size()>=static_cast<size_t>(Idle) && Owner.Workers.size()<Owner.Config.Connections) {
                                auto Next=std::make_unique<Worker>();Next->Owner=&Owner;Next->Index=Owner.Workers.size();
                                auto* Pointer=Next.get();Owner.Workers.push_back(std::move(Next));
                                try {Pointer->Thread=std::thread([Pointer]{Pointer->Run();});}catch(...){Owner.Workers.pop_back();throw;}
                            }
                            Owner.Queue.push_back(Item);
                        }
                    } catch(...) {Owner.Active.erase(Request.Value);throw;}
                    ++Owner.Accepted;Owner.Peak=std::max<uint64_t>(Owner.Peak,Owner.Active.size());Owner.Changed.notify_all();return;
                }
            }
        }
    } catch(uint32_t Code) {Status=Code;}catch(const Json::exception&) {Status=LUI_NATIVE_INVALID_ARGUMENT;}
    catch(const std::bad_alloc&) {Status=LUI_NATIVE_LIMIT_EXCEEDED;}catch(const std::system_error&) {Status=LUI_NATIVE_WOULD_BLOCK;}
    catch(...) {Status=LUI_NATIVE_PROVIDER_FAILURE;}
    Owner.Host.Complete(Owner.Host.Session,Request,Status,{},{});
}
void LUI_CALL Cancel(void* Context,LuiNativeIdV2 Request) {
    auto& Owner=*static_cast<Provider*>(Context);std::lock_guard<std::mutex> Lock(Owner.Mutex);
    const auto Found=Owner.Active.find(Request.Value);if(Found!=Owner.Active.end()) Found->second->Canceled=true;
    Owner.Changed.notify_all();
}
void LUI_CALL CloseHandle(void* Context,LuiNativeIdV2 Handle,uint32_t Kind) {
    auto& Owner=*static_cast<Provider*>(Context);std::lock_guard<std::mutex> Lock(Owner.Mutex);
    if(Kind==1 && Handle.Value==Owner.Pool) {
        Owner.PoolClosed=true;
        for(auto& Pair:Owner.Active) Pair.second->Canceled=true;
        for(auto& Pair:Owner.Transactions) Pair.second->TransactionClosed=true;
    } else if(Kind==2) {
        const auto Found=Owner.Transactions.find(Handle.Value);
        if(Found!=Owner.Transactions.end()) {Found->second->TransactionClosed=true;for(auto& Pair:Owner.Active) if(Pair.second->Handle.Value==Handle.Value) Pair.second->Canceled=true;}
    }
    Owner.Changed.notify_all();
}
void LUI_CALL Shutdown(void* Context) {
    auto& Owner=*static_cast<Provider*>(Context);std::lock_guard<std::mutex> Lock(Owner.Mutex);Owner.Closed=true;
    for(auto& Pair:Owner.Active) Pair.second->Canceled=true;
    Owner.Changed.notify_all();
}
uint32_t LUI_CALL Poll(void* Context) {
    auto& Owner=*static_cast<Provider*>(Context);
    for(auto& Executor:Owner.Workers) if(!Executor->Done) return 0;
    for(auto& Executor:Owner.Workers) if(Executor->Thread.joinable()) Executor->Thread.join();
    // Release pending buffers/handles outside the provider mutex: releases may
    // invoke CloseHandle. No provider callback can run on a worker after join.
    Owner.Queue.clear();for(auto& Executor:Owner.Workers) Executor->Exclusive.clear();Owner.Active.clear();return 1;
}
void LUI_CALL Destroy(void* Context) {delete static_cast<Provider*>(Context);}
const LuiNativeMethodV2 Methods[]={
    {sizeof(LuiNativeMethodV2),2,"OpenPool",128,1024,0,1,300000,0},
    {sizeof(LuiNativeMethodV2),2,"Query",PacketBytes,PacketBytes,1,0,300000,0},
    {sizeof(LuiNativeMethodV2),2,"Begin",256,4096,1,2,300000,0},
    {sizeof(LuiNativeMethodV2),2,"TransactionQuery",PacketBytes,PacketBytes,2,0,300000,0},
    {sizeof(LuiNativeMethodV2),2,"Commit",2,4096,2,0,300000,0},
    {sizeof(LuiNativeMethodV2),2,"Rollback",2,4096,2,0,300000,0},
    {sizeof(LuiNativeMethodV2),2,"Stats",2,4096,1,0,300000,0}
};
}
void Install(LuiRuntime* Runtime,const std::string& File,std::shared_ptr<RequestAdmission> Admission,const std::string& ServiceName) {
    try {
        if(PQlibVersion()<170000 || !PQisthreadsafe()) throw std::runtime_error("PostgreSQLUnavailable");
        if(ServiceName.empty() || ServiceName.size()>64 || !std::all_of(ServiceName.begin(),ServiceName.end(),[](unsigned char C){return (C>='a'&&C<='z') || (C>='A'&&C<='Z') || (C>='0'&&C<='9') || C=='_';}))throw std::runtime_error("InvalidPostgreSQLProfile");
        auto Owner=std::make_unique<Provider>();Owner->Name=ServiceName;Owner->Admission=std::move(Admission);Owner->Config=LoadProfile(File);Owner->Host.StructSize=sizeof(Owner->Host);Owner->Host.AbiVersion=2;
        if(Owner->Admission && Owner->Admission->ValidateAddress && !Owner->Admission->ValidateAddress(Owner->Config.Address))throw std::runtime_error("InvalidPostgreSQLProfile");
        if(Owner->Config.Connections>4 || Owner->Config.Pending>32) std::fputs("{\"System\":\"LUI:PostgreSQL\",\"Code\":\"ResourceBudgetsAboveInitialProfile\"}\n",stderr);
        if(!Owner->Config.IdleTransactionTimeoutMs) std::fputs("{\"System\":\"LUI:PostgreSQL\",\"Code\":\"IdleTransactionTimeoutDisabled\"}\n",stderr);
        const LuiNativeServiceV2 Service{sizeof(Service),2,Owner->Name.c_str(),Methods,7,2,LUI_CAPABILITY_HOST_SERVICES,1,0};
        const LuiNativeProviderV2 Callbacks{sizeof(Callbacks),2,Start,Cancel,CloseHandle,Shutdown,Poll,Destroy};
        if(Lui_RegisterNativeServiceV2(Runtime,&Service,&Callbacks,Owner.get(),&Owner->Host)) throw std::runtime_error("PostgreSQLUnavailable");
        Owner.release();
    } catch(const Json::exception&) {throw std::runtime_error("InvalidPostgreSQLProfile");}
}
}
