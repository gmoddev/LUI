// Included after private network/HTTP definitions. All configuration is owner-only
// before entry; workers observe immutable budgets and atomic occupancy counters.
extern "C" LUI_API int LUI_CALL Lui_GetNetworkResourcesV1(LuiRuntime* Runtime,LuiNetworkResourcesV1* Value) {
    if(!Runtime || Runtime->Owner!=std::this_thread::get_id() || !Value ||
       Value->StructSize!=sizeof(*Value) || Value->AbiVersion!=1 || Runtime->ShuttingDown) return 0;
    *Value=Runtime->NetworkResources;return 1;
}
extern "C" LUI_API int LUI_CALL Lui_ConfigureNetworkResourcesV1(LuiRuntime* Runtime,const LuiNetworkResourcesV1* Value) {
    if(!Runtime || Runtime->Owner!=std::this_thread::get_id() || !Value ||
       Value->StructSize!=sizeof(*Value) || Value->AbiVersion!=1 || Runtime->ShuttingDown ||
       Runtime->ApplicationStarted || Runtime->Network || Runtime->NetworkResourcesConfigured ||
       (Runtime->HttpState && Runtime->HttpState->Configured) ||
       (Runtime->WebSocketState && Runtime->WebSocketState->Configured)) return 0;
    if(!Value->MaxTcpConnections || !Value->MaxHttpConnections || !Value->MaxHttpConnectionsPerServer ||
       Value->MaxHttpConnectionsPerServer>Value->MaxHttpConnections || !Value->MaxPendingOperations ||
       !Value->MaxTcpQueuedBytes || !Value->MaxWebSocketConnections || !Value->MaxWebSocketMessageBytes ||
       !Value->MaxWebSocketFrameBytes || Value->MaxWebSocketFrameBytes>Value->MaxWebSocketMessageBytes ||
       !Value->MaxWebSocketQueuedBytes || !Value->MaxWebSocketQueuedMessages ||
       !Value->MaxWebSocketReservedBytes || !Value->MaxHttpReservedBytes || !Value->MaxHttpClientRequests || Value->MaxHttpClientReservedBytes<256*1024) return 0;
    try {
        auto Next=std::make_shared<WebSocketRuntimeState>();
        Next->MaxConnections=Value->MaxWebSocketConnections;
        Next->MaxMessageBytes=Value->MaxWebSocketMessageBytes;Next->MaxFrameBytes=Value->MaxWebSocketFrameBytes;
        Next->MaxQueuedBytes=Value->MaxWebSocketQueuedBytes;Next->MaxQueuedMessages=Value->MaxWebSocketQueuedMessages;
        Next->MaxReservedBytes=Value->MaxWebSocketReservedBytes;Next->Configured=true;
        Runtime->NetworkResources=*Value;Runtime->WebSocketState=std::move(Next);
        Runtime->NetworkResourcesConfigured=true;return 1;
    } catch(...) {return 0;}
}
extern "C" LUI_API uint32_t LUI_CALL Lui_GetNetworkResourceWarningsV1(LuiRuntime* Runtime) {
    if(!Runtime || Runtime->Owner!=std::this_thread::get_id()) return 0;
    const auto& Value=Runtime->NetworkResources;uint32_t Flags=0;
    if(Value.MaxTcpConnections>64 || Value.MaxHttpConnections>32 || Value.MaxWebSocketConnections>8 ||
       Value.MaxPendingOperations>128 || Value.MaxHttpClientRequests>32) Flags|=LUI_NETWORK_RESOURCE_LARGE_CONNECTIONS;
    if(Value.MaxWebSocketMessageBytes>1024*1024 || Value.MaxWebSocketQueuedBytes>4*1024*1024 ||
       Value.MaxWebSocketReservedBytes>128ull*1024*1024 || Value.MaxHttpReservedBytes>512ull*1024*1024 ||
       Value.MaxTcpQueuedBytes>256*1024 || Value.MaxHttpClientReservedBytes>608ull*1024*1024) Flags|=LUI_NETWORK_RESOURCE_LARGE_BUFFERS;
    return Flags;
}
extern "C" LUI_API int LUI_CALL Lui_GetNetworkResourceStatsV1(LuiRuntime* Runtime,LuiNetworkResourceStatsV1* Stats) {
    if(!Runtime || Runtime->Owner!=std::this_thread::get_id() || !Stats || Stats->StructSize!=sizeof(*Stats) ||
       Stats->AbiVersion!=1 || Runtime->ShuttingDown) return 0;
    LuiNetworkResourceStatsV1 Value{sizeof(Value),1};
    Value.PendingOperations=Runtime->PendingAsyncReferences.size()+Runtime->PendingNativeRequests;
    if(auto* Network=Runtime->Network) {
        Value.TcpRetained=Network->Connections.size();Value.TcpAdmitted=*Network->TcpAdmitted;Value.HttpRetained=*Network->HostedSlots;
        Value.HttpReservedBytes=*Network->HttpReservedBytes;Value.RejectedTcp=Network->RejectedTcp;Value.RejectedHttp=Network->RejectedHttp;
    }
    *Stats=Value;return 1;
}
extern "C" LUI_API int LUI_CALL Lui_BeginNetworkDrainV1(LuiRuntime* Runtime) {
    if(!Runtime || Runtime->Owner!=std::this_thread::get_id() || Runtime->ShuttingDown) return 0;
    Runtime->NetworkDraining=true;
    auto* Network=Runtime->Network;if(!Network) return 1;
    Network->Draining=true;
    try {
        for(auto& Pair:Network->Listeners) {
            auto Listener=Pair.second;Listener->Open=false;
            asio::post(Network->Io,[Runtime,Listener] {CloseListenerWorker(Runtime,Listener);});
        }
        for(auto& Pair:Network->Servers) {
            auto Server=Pair.second;Server->Listener->Open=false;
            asio::post(Network->Io,[Server] {
                for(auto& Acceptor:Server->Listener->Acceptors) {ErrorCode Error;Acceptor->close(Error);}
                std::vector<std::shared_ptr<HostedSession>> Idle;
                for(const auto& Pair:Server->Network->Sessions)
                    if(Pair.second->Server==Server && !Pair.second->Received && Pair.second->State==HostedSession::Phase::Http)
                        Idle.push_back(Pair.second);
                for(const auto& Session:Idle) CloseHosted(Session);
            });
        }
        return 1;
    } catch(...) {return 0;}
}
