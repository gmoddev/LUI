#ifndef LUI_NETWORK_RESOURCES_H
#define LUI_NETWORK_RESOURCES_H
#include "LuiRuntime.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Trusted owner configuration, once before scripts or networking. Counts/bytes
   are finite positive budgets, not preallocations or grants. Existing hosts keep
   their compatibility defaults. TLS/kernel/libpq allocations are not RSS quotas. */
typedef struct LuiNetworkResourcesV1 {
    uint32_t StructSize, AbiVersion;
    uint32_t MaxTcpConnections, MaxHttpConnections, MaxHttpConnectionsPerServer;
    uint32_t MaxPendingOperations, MaxTcpQueuedBytes;
    uint32_t MaxWebSocketConnections, MaxWebSocketMessageBytes, MaxWebSocketFrameBytes;
    uint32_t MaxWebSocketQueuedBytes, MaxWebSocketQueuedMessages;
    uint32_t MaxHttpClientRequests;
    uint64_t MaxWebSocketReservedBytes, MaxHttpReservedBytes, MaxHttpClientReservedBytes;
} LuiNetworkResourcesV1;
typedef struct LuiNetworkResourceStatsV1 {
    uint32_t StructSize, AbiVersion;
    uint64_t TcpRetained, TcpAdmitted, HttpRetained, HttpReservedBytes;
    uint64_t RejectedTcp, RejectedHttp, PendingOperations;
} LuiNetworkResourceStatsV1;
#define LUI_NETWORK_RESOURCE_LARGE_CONNECTIONS 1u
#define LUI_NETWORK_RESOURCE_LARGE_BUFFERS 2u
LUI_API int LUI_CALL Lui_GetNetworkResourcesV1(LuiRuntime*, LuiNetworkResourcesV1*);
LUI_API int LUI_CALL Lui_ConfigureNetworkResourcesV1(LuiRuntime*, const LuiNetworkResourcesV1*);
/* Warning bits are advisory. A warning never disables a configured budget. */
LUI_API uint32_t LUI_CALL Lui_GetNetworkResourceWarningsV1(LuiRuntime*);
LUI_API int LUI_CALL Lui_GetNetworkResourceStatsV1(LuiRuntime*, LuiNetworkResourceStatsV1*);
/* Stop accepting new connections; admitted work may finish on the existing
   owner pump. The host/application owns its finite drain/cancel deadline. */
LUI_API int LUI_CALL Lui_BeginNetworkDrainV1(LuiRuntime*);
#ifdef __cplusplus
}
#endif
#endif
