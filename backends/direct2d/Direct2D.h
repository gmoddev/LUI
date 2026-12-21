#pragma once
#include "LuiRuntime.h"

// Private Windows renderer ABI. The supplied runtime belongs to the host.
// One STA owner thread creates the renderer before starting the project, runs
// its loop, stops desktop integrations, destroys the runtime and *then* calls
// Release. Wake messages never contain object addresses or native handles.
#ifdef LUI_DIRECT2D_BUILD
#define LUI_D2D __declspec(dllexport)
#else
#define LUI_D2D __declspec(dllimport)
#endif
extern "C" {
struct LuiDirect2D;
enum class LuiSurfaceEvent : int {
    Created, Named, Showing, Hiding, Retiring, Activation, Displays, Deactivation
};
struct LuiDirect2DServices {
    uint32_t StructSize;
    uint32_t Version;
    void* Context;
    // Return 0 on failure, 1 on success, 2 for show without activation.
    int (LUI_CALL* Surface)(void*, int, void*, LuiSurfaceEvent, const char*);
    int (LUI_CALL* Pump)(void*);
    int (LUI_CALL* Wheel)(void*, int, double, double, int);
};
LUI_D2D LuiDirect2D* LUI_CALL Lui_CreateDirect2D(LuiRuntime*, const LuiDirect2DServices*);
LUI_D2D int LUI_CALL Lui_Direct2DRun(LuiDirect2D*);
LUI_D2D void LUI_CALL Lui_ReleaseDirect2D(LuiDirect2D*);
LUI_D2D int LUI_CALL Lui_Direct2DCapture(LuiDirect2D*, const char* Name, const void* Data, uint32_t Bytes);
LUI_D2D void* LUI_CALL Lui_Direct2DWakeWindow(LuiDirect2D*);
LUI_D2D void LUI_CALL Lui_Direct2DWake(void* WakeWindow);
}
