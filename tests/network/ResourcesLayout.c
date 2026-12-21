#include "LuiNetworkResources.h"
#include <stddef.h>
_Static_assert(sizeof(LuiNetworkResourcesV1)==80,"resource ABI size");
_Static_assert(offsetof(LuiNetworkResourcesV1,MaxWebSocketReservedBytes)==56,"resource ABI alignment");
_Static_assert(sizeof(LuiNetworkResourceStatsV1)==64,"stats ABI size");
