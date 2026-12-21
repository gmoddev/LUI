// Run with no arguments on a Windows build worker. Even a failing test
// uses its own non-input desktop. No shell operations or input injection.
#include "Direct2D.h"
#include <windows.h>
#include <ole2.h>
#include <UIAutomation.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstdlib>
#include <string>

using Microsoft::WRL::ComPtr;
namespace {
int Inspect(const wchar_t* ExpectedDesktop, DWORD Owner, HWND Window, const wchar_t* Label) {
    DWORD Process = 0;
    wchar_t Class[96]{}, Desktop[128]{};
    if (std::wstring(ExpectedDesktop).rfind(L"LuiRenderer",0)!=0 ||
        !GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()),UOI_NAME,Desktop,sizeof(Desktop),nullptr) ||
        wcscmp(Desktop,ExpectedDesktop)!=0 || FindWindowW(L"Shell_TrayWnd",nullptr) ||
        !GetWindowThreadProcessId(Window,&Process) || Process!=Owner ||
        !GetClassNameW(Window,Class,96) || wcscmp(Class,L"Lui.Direct2D.Surface.1")!=0 ||
        !IsWindowVisible(Window) || !*Label) return 3;
    ComPtr<IUIAutomation> Client;
    ComPtr<IUIAutomationElement> Root;
    ComPtr<IUIAutomationCondition> All;
    ComPtr<IUIAutomationElementArray> Elements;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&Client))) ||
        FAILED(Client->ElementFromHandle(Window,&Root)) || !Root ||
        FAILED(Client->CreateTrueCondition(&All)) ||
        FAILED(Root->FindAll(TreeScope_Children,All.Get(),&Elements)) || !Elements) return 4;
    int Count = 0;
    if (FAILED(Elements->get_Length(&Count)) || Count<1 || Count>4096) return 5;
    int Buttons = 0;
    bool Found = false;
    for (int I=0; I<Count; ++I) {
        ComPtr<IUIAutomationElement> Item;
        CONTROLTYPEID Type = 0;
        if (FAILED(Elements->GetElement(I,&Item)) || !Item ||
            FAILED(Item->get_CurrentControlType(&Type)) || Type!=UIA_ButtonControlTypeId) continue;
        ++Buttons;
        BSTR Name = nullptr;
        if (FAILED(Item->get_CurrentName(&Name)) || !Name) continue;
        bool Match = wcsstr(Name,Label)!=nullptr;
        SysFreeString(Name);
        if (!Match) continue;
        ComPtr<IUIAutomationInvokePattern> Invoke;
        RECT Area{};
        BOOL Enabled = FALSE;
        Found |= SUCCEEDED(Item->get_CurrentBoundingRectangle(&Area)) && !IsRectEmpty(&Area)
            && SUCCEEDED(Item->get_CurrentIsEnabled(&Enabled)) && Enabled
            && SUCCEEDED(Item->GetCurrentPatternAs(UIA_InvokePatternId,IID_PPV_ARGS(&Invoke))) && Invoke;
    }
    // Inspect the pattern, never invoke arbitrary applications.
    std::printf("[LUI:Direct2D] UIA children=%d buttons=%d match=%d\n",Count,Buttons,int(Found));
    return Found ? 0 : 6;
}

struct Fixture {
    LuiRuntime* Runtime = nullptr;
    LuiDirect2D* Backend = nullptr;
    HWND Top = nullptr;
    int Retired = 0, Tick = 0, Attempt = 0;
    bool Passed = false;
    ~Fixture() {
        if (Runtime) Lui_Destroy(Runtime);
        if (Backend) Lui_ReleaseDirect2D(Backend);
    }

    static int LUI_CALL Surface(void* Data,int,void* Handle,LuiSurfaceEvent Reason,const char*) {
        Fixture& Self = *static_cast<Fixture*>(Data);
        if (Reason==LuiSurfaceEvent::Created) Self.Top=static_cast<HWND>(Handle);
        if (Reason==LuiSurfaceEvent::Retiring) ++Self.Retired;
        return Reason==LuiSurfaceEvent::Showing ? 2 : 1;
    }
    static int LUI_CALL Pump(void* Data) {
        Fixture& Self = *static_cast<Fixture*>(Data);
        if (++Self.Attempt>12) return 0;
        if (!Self.Top || !(GetWindowLongPtrW(Self.Top,GWL_STYLE) & WS_VISIBLE)) return 1;
        ++Self.Tick;
        if (Self.Tick==3) {
            if (!Lui_RunScript(Self.Runtime,"assert(A.LoadState=='Ready' and B.LoadState=='Ready' and Bad.LoadState=='Failed')","ResourceCompletion"))
                return 0;
            // Exercise keyboard routing, hover, capture, reparenting and the
            // lifetime of a resource after its Luau handle has been closed.
            PostMessageW(Self.Top,WM_KEYDOWN,VK_TAB,0);
            PostMessageW(Self.Top,WM_KEYDOWN,VK_RETURN,0);
        } else if (Self.Tick==5) {
            if (!Lui_RunScript(Self.Runtime,R"(
                assert(Clicks==1)
                A.Parent = Other
                B:Destroy()
                Bad:Destroy()
                local _ = A.AbsoluteSize
                assert(A.LoadState=='Ready')
            )","Reparent")) return 0;
            PostMessageW(Self.Top,WM_MOUSEMOVE,0,MAKELPARAM(16,16));
            PostMessageW(Self.Top,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(16,16));
            PostMessageW(Self.Top,WM_CANCELMODE,0,0);
            PostMessageW(Self.Top,WM_LBUTTONUP,0,MAKELPARAM(16,16));
            PostMessageW(Self.Top,WM_MOUSELEAVE,0,0);
        } else if (Self.Tick==7) {
            if (!Lui_RunScript(Self.Runtime,"assert(Clicks==1 and Canceled==1 and Entered>=1 and Left==Entered)","Cancellation")) return 0;
            Self.Passed=PostMessageW(Self.Top,WM_CLOSE,0,0)!=FALSE;
        }
        return 1;
    }

    int Smoke() {
        Runtime=Lui_Create();
        if (!Runtime) return 10;
        LuiDirect2DServices Services{sizeof(Services),2,this,Surface,Pump,nullptr};
        if (Lui_CreateDirect2D(Runtime,&Services)) return 11;
        Services.Version=1;
        Backend=Lui_CreateDirect2D(Runtime,&Services);
        if (!Backend || !Lui_Direct2DWakeWindow(Backend)) return 12;
        const char Invalid[] = "invalid";
        if (!Lui_RegisterAsset(Runtime,"bad.png") ||
            !Lui_Direct2DCapture(Backend,"bad.png",Invalid,sizeof(Invalid)) ||
            Lui_Direct2DCapture(Backend,"bad.png",Invalid,sizeof(Invalid)) ||
            Lui_Direct2DCapture(Backend,"blank",nullptr,1)) return 13;
        bool Ok = Lui_RunScript(Runtime,R"(
            local Platform = app:GetService('PlatformService')
            assert(Platform.BackendName=='direct2d' and Platform:Supports('RuntimeImages'))
            Top=Instance.new('Window',{Title='LUI Direct2D check',Size=UDim2.fromOffset(400,300),Visible=true})
            Clicks,Canceled,Entered,Left=0,0,0,0
            Parent=Instance.new('Frame',{Parent=Top,Size=UDim2.fromOffset(110,40)})
            Parent.MouseEnter:Connect(function() Entered+=1 end)
            Parent.MouseLeave:Connect(function() Left+=1 end)
            Button=Instance.new('TextButton',{Parent=Parent,Text='Activate',Size=UDim2.fromOffset(110,36)})
            Button.Activated:Connect(function() Clicks+=1 end)
            Button.InputEnded:Connect(function(Input)
                if Input.IsCanceled then Canceled+=1 end
            end)
            Other=Instance.new('Frame',{Parent=Top,Position=UDim2.fromOffset(0,44),Size=UDim2.fromOffset(200,100)})
            local Pixels=buffer.create(16)
            buffer.writeu32(Pixels,0,0xffff0000)
            local Resource=assert(app:GetService('AssetService'):FromPixels(Pixels,2,2,8,'BGRA8Premultiplied'))
            A=Instance.new('ImageLabel',{Parent=Top,ImageResource=Resource,Position=UDim2.fromOffset(120,0),Size=UDim2.fromOffset(24,24)})
            B=A:Clone()
            B.Parent=Other
            Bad=Instance.new('ImageLabel',{Parent=Top,Source='bad.png'})
            Resource:Close()
        )","Renderer");
        if (!Ok || !Lui_Direct2DRun(Backend) || !Passed || Retired!=1) {
            std::printf("[LUI:Direct2D] displayed=%d valid=%d style=%lx closed=%d\n", IsWindowVisible(Top),IsWindow(Top),GetWindowLongW(Top,GWL_STYLE),Passed);
            std::printf("[LUI:Direct2D] Failed turn=%d retired=%d %s\n",Tick,Retired,Lui_GetLastError(Runtime));
            return 14;
        }
        return 0;
    }
};
}

int wmain(int Count,wchar_t** Args) {
    SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
    if (Count==6 && wcscmp(Args[1],L"--inspect")==0) {
        if (FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return 7;
        int Result=Inspect(Args[2],wcstoul(Args[3],nullptr,10),
            reinterpret_cast<HWND>(wcstoull(Args[4],nullptr,10)),Args[5]);
        CoUninitialize();
        return Result;
    }
    if (Count!=1) return 2;
    HDESK Previous=GetThreadDesktop(GetCurrentThreadId());
    std::wstring Name=L"LuiDirect2DTest"+std::to_wstring(GetCurrentProcessId())+L"-"+std::to_wstring(GetTickCount64());
    HDESK Desktop=CreateDesktopW(Name.c_str(),nullptr,nullptr,0,GENERIC_ALL,nullptr);
    if (!Desktop || !SetThreadDesktop(Desktop) || FindWindowW(L"Shell_TrayWnd",nullptr)) return 8;
    if (FAILED(OleInitialize(nullptr))) return 9;
    int Code=0;
    for (int I=0; I<3 && !Code; ++I) Code=Fixture{}.Smoke();
    OleUninitialize();
    SetThreadDesktop(Previous);
    CloseDesktop(Desktop);
    if (!Code) std::puts("[LUI:Direct2D] Private renderer lifecycle and input passed three times");
    return Code;
}
