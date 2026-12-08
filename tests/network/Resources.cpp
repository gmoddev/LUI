#include "LuiNetworkResources.h"
#include "LuiExecution.h"
#include "LuiWebSocket.h"
#include "LuiHttp.h"
#include <cstdio>
#include <thread>
#include <chrono>
#include <cstring>

struct LogState {bool Ready=false,HttpReady=false,Failed=false;};
static void LUI_CALL Log(void* Context,const char* Level,const char* Message) {
    auto& Value=*static_cast<LogState*>(Context);
    if(std::strcmp(Level,"Error")==0) Value.Failed=true;
    if(std::strcmp(Message,"[LUI:Resources] Tcp200")==0) Value.Ready=true;
    if(std::strcmp(Message,"[LUI:Resources] Http64")==0) Value.HttpReady=true;
}

int main() {
    int Failures=0;
    auto Check=[&](bool Condition,const char* Name){if(!Condition){++Failures;std::fprintf(stderr,"[LUI:Resources] Failed=%s\n",Name);}};
    auto* Runtime=Lui_Create();
    LuiNetworkResourcesV1 Value{sizeof(Value),1};
    Check(Lui_GetNetworkResourcesV1(Runtime,&Value)==1,"get defaults");
    Check(Value.MaxTcpConnections==64 && Value.MaxHttpConnections==32 && Value.MaxWebSocketConnections==8,"compatibility defaults");
    Value.MaxHttpReservedBytes=1024ull*1024*1024;
    auto Bad=Value;Bad.MaxPendingOperations=0;
    Check(!Lui_ConfigureNetworkResourcesV1(Runtime,&Bad),"zero rejected without consuming configuration");
    Bad=Value;Bad.MaxHttpConnectionsPerServer=33;
    Check(!Lui_ConfigureNetworkResourcesV1(Runtime,&Bad),"inconsistent total rejected");
    bool Foreign=false;std::thread Worker([&]{Foreign=Lui_ConfigureNetworkResourcesV1(Runtime,&Value)!=0;});Worker.join();
    Check(!Foreign,"foreign thread rejected");
    Value.MaxTcpConnections=200;Value.MaxHttpConnections=256;Value.MaxHttpConnectionsPerServer=256;
    Value.MaxWebSocketConnections=256;Value.MaxPendingOperations=2048;
    Value.MaxHttpClientRequests=128;
    Check(Lui_ConfigureNetworkResourcesV1(Runtime,&Value)==1,"higher budgets accepted");
    Check(Lui_GetNetworkResourceWarningsV1(Runtime)&LUI_NETWORK_RESOURCE_LARGE_CONNECTIONS,"advisory warning");
    Check(!Lui_ConfigureNetworkResourcesV1(Runtime,&Value),"configure once");
    LuiHttpOptionsV1 Client{sizeof(Client),1,0,1048576,1048576,33,512ull*1024*1024,nullptr,0,0};
    Check(!Lui_SetHttpOptionsV1(Runtime,&Client),"HTTP V1 narrowing contract preserved");
    Client.AbiVersion=2;Client.MaxConcurrent=Value.MaxHttpClientRequests;
    Check(Lui_SetHttpOptionsV2(Runtime,&Client)==1,"HTTP V2 resource budget policy");
    LuiNetworkResourceStatsV1 Stats{sizeof(Stats),1};
    Check(Lui_GetNetworkResourceStatsV1(Runtime,&Stats)==1 && Stats.HttpReservedBytes==0 && Stats.TcpRetained==0,"no eager allocation");
    LuiCapabilityDeclarationV1 Grants{sizeof(Grants),1,LUI_CAPABILITY_NETWORK_CLIENT|LUI_CAPABILITY_NETWORK_SERVER|LUI_CAPABILITY_NETWORK_RAW};
    Check(Lui_DeclareCapabilities(Runtime,&Grants)==1,"explicit raw network grant");
    LogState Output;Lui_SetLogCallback(Runtime,&Output,Log);
    Check(Lui_RunScript(Runtime,R"(
        local Network=app:GetService('NetworkService')
        local Listener=Network:ListenTcp({Address='127.0.0.1',Port=0})
        local Held={}
        local function Keep(Connection)
            table.insert(Held,Connection)
            if #Held==200 then
                local Ok=pcall(function() Network:ConnectTcp({Port=Listener.Port}) end)
                assert(not Ok)
                for _, Value in Held do Value:Close() end
                Listener:Close()
                print('[LUI:Resources] Tcp200')
            end
        end
        task.delay(60,function() assert(#Held>=0) end)
        task.spawn(function() for _=1,100 do Keep(Listener:AcceptAsync()) end end)
        for _=1,100 do task.spawn(function() Keep(Network:ConnectTcp({Address='127.0.0.1',Port=Listener.Port})) end) end
    )","Resources")==1,"raw scaling entry");
    const auto Deadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    while(!Output.Ready && !Output.Failed && std::chrono::steady_clock::now()<Deadline) {Lui_Pump(Runtime);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    Check(Output.Ready && !Output.Failed,"100 raw connection pairs beyond legacy ceiling");
    Check(Lui_GetNetworkResourceStatsV1(Runtime,&Stats)==1 && Stats.TcpRetained==200 && Stats.TcpAdmitted==200 && Stats.RejectedTcp>0,"retained and in-flight admission accounting");
    Check(Lui_RunScript(Runtime,R"(
        local Server=app:GetService('HttpServerService'):CreateServer({Address='127.0.0.1',Port=0})
        Server:Route('GET','/',function() return {Body='ok'} end)
        Server:Start()
        local Finished=0
        for _=1,64 do task.spawn(function()
            assert(app:GetService('HttpService'):GetAsync('http://127.0.0.1:'..Server.Port..'/').Body=='ok')
            Finished+=1
            if Finished==64 then Server:Close();print('[LUI:Resources] Http64') end
        end) end
    )","HttpResources")==1,"HTTP client scaling entry");
    const auto HttpDeadline=std::chrono::steady_clock::now()+std::chrono::seconds(6);
    while(!Output.HttpReady && !Output.Failed && std::chrono::steady_clock::now()<HttpDeadline) {Lui_Pump(Runtime);std::this_thread::sleep_for(std::chrono::milliseconds(1));}
    LuiHttpStatsV1 Http{sizeof(Http),1};
    Check(Output.HttpReady && !Output.Failed && Lui_GetHttpStatsV1(Runtime,&Http)==1 && Http.PeakRequests>32,"64 HTTP calls with concurrent roots beyond V1 ceiling");
    std::printf("[LUI:Resources] HttpClientPeak=%llu\n",static_cast<unsigned long long>(Http.PeakRequests));
    Check(Lui_BeginNetworkDrainV1(Runtime)==1,"idle drain");
    Lui_Destroy(Runtime);
    return Failures?1:0;
}
