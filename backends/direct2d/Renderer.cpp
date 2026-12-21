#include "Renderer.h"
#include <charconv>
#include <cstring>

using namespace Direct;
namespace {
constexpr wchar_t WindowClass[] = L"Lui.Direct2D.Surface.1";

template<class F>
int Guard(void* Context, F&& Operation) noexcept {
    auto& Host = *static_cast<LuiDirect2D*>(Context);
    try { return Operation(Host); }
    catch (...) {
        Lui_ReportBackendError(Host.Runtime, "[LUI:Direct2D] Invalid native operation");
        return 0;
    }
}

int Integer(std::string_view& Text) {
    auto Comma = Text.find(',');
    auto Part = Text.substr(0, Comma);
    int Result = 0;
    auto End = std::from_chars(Part.data(), Part.data()+Part.size(), Result);
    if (End.ec != std::errc{} || End.ptr != Part.data()+Part.size()) throw std::invalid_argument("integer");
    Text = Comma == std::string_view::npos ? std::string_view{} : Text.substr(Comma+1);
    return Result;
}

LRESULT CALLBACK Procedure(HWND Handle, UINT Msg, WPARAM W, LPARAM L) noexcept {
    if (Msg == WM_NCCREATE) {
        auto* Params = reinterpret_cast<const CREATESTRUCTW*>(L);
        auto* S = static_cast<Surface*>(Params->lpCreateParams);
        S->Handle = Handle;
        SetWindowLongPtrW(Handle, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(S));
    }
    auto* S = reinterpret_cast<Surface*>(GetWindowLongPtrW(Handle, GWLP_USERDATA));
    if (!S) return DefWindowProcW(Handle, Msg, W, L);
    // Luau callbacks may synchronously remove the sender or its root.
    auto KeepAlive = S->Host.Window(S->Id);
    try {
        if (Msg == WM_NCDESTROY) {
            SetWindowLongPtrW(Handle, GWLP_USERDATA, 0);
            S->Handle = nullptr;
            return DefWindowProcW(Handle, Msg, W, L);
        }
        if (!S->Retired) return S->Message(Msg, W, L);
    } catch (...) {
        S->Host.Failed = true;
        return 0;
    }
    return DefWindowProcW(Handle, Msg, W, L);
}

void* WakeHandle(LuiDirect2D& Host) {
    Host.WakeWindow = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    if (!Host.WakeWindow) throw std::runtime_error("Wake window");
    return Host.WakeWindow;
}
}

LuiDirect2D::~LuiDirect2D() {
    for (auto& Pair : Windows) Pair.second->Retire();
    if (WakeWindow) DestroyWindow(WakeWindow);
}

void LuiDirect2D::Initialize() {
    WNDCLASSEXW Class{sizeof(WNDCLASSEXW)};
    Class.hInstance = GetModuleHandleW(nullptr);
    Class.lpszClassName = WindowClass;
    Class.lpfnWndProc = Procedure;
    Class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    Class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassExW(&Class) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Surface registration");
    WakeHandle(*this);
    Lui_SetBackendName(Runtime, "direct2d");
    LuiFocusCallbacksV1 Focus{sizeof(Focus),1,this,[](void* C, int Id) -> int {
        return Guard(C,[&](LuiDirect2D& Host) {
            auto* N = Host.Find(Id);
            if (!N || !N->Focusable()) return 0;
            auto S = Host.Window(N->Owner);
            if (!S || !S->Handle || S->Retired || !IsWindowVisible(S->Handle) || GetForegroundWindow()!=S->Handle) return 0;
            S->Focus(Id, true);
            return S->Focused == Id ? 1 : 0;
        });
    }};
    LuiWindowCallbacksV1 Lifecycle{sizeof(Lifecycle),1,this,[](void* C, int Id) -> int {
        return Guard(C,[&](LuiDirect2D& Host) {
            auto S = Host.Window(Id);
            if (!S || S->Retired) return 0;
            S->Retire();
            Lui_WindowClosed(Host.Runtime, Id);
            return 1;
        });
    }};
    LuiPresentationCallbacksV1 Presentation{sizeof(Presentation),1,this,
        [](void* C, int Id, int Flags, double X, double Y, double Width, double Height, int Rank, int Input) {
            return Guard(C,[&](LuiDirect2D& Host) { return Host.Present(Id, Flags, X,Y,Width,Height,Rank,Input!=0); });
        }};
    LuiImageCallbacksV1 Files{sizeof(Files),1,this,[](void* C, int Id, uint64_t Token, const char* Name) {
        return Guard(C,[&](LuiDirect2D& Host) {
            auto It = Host.Assets.find(Name);
            if (It==Host.Assets.end()) return Host.Image(Id,Token,nullptr);
            auto Item=It->second.Active.lock();
            if (!Item) {
                Item=std::make_shared<Direct::Image>();
                Item->Encoded=It->second.Encoded;
                It->second.Active=Item;
            }
            return Host.Image(Id,Token,std::move(Item));
        });
    },[](void* C, uint64_t Token) { static_cast<LuiDirect2D*>(C)->CancelImage(Token); }};
    LuiImageSourceCallbacksV1 Pixels{sizeof(Pixels),1,this,[](void* C, int Id, uint64_t Token, LuiImageSource* Source) {
        return Guard(C,[&](LuiDirect2D& Host) {
            LuiImageSourceViewV1 View{sizeof(View),1};
            if (!Lui_ImageSourceViewV1(Source, &View)) return 0;
            auto& Cached = Host.Images[View.Identity];
            auto Item = Cached.lock();
            if (!Item) {
                Item = std::make_shared<Direct::Image>();
                Lui_RetainImageSourceV1(Source);
                Item->Source = Source;
                // Raw images already carry immutable BGRA pixels. Admit them
                // before the first paint so a resize never shows an empty
                // frame. Completion and cancellation still run on the owner.
                if (View.Kind==2) Host.Graphics.Decode(*Item);
                Cached = Item;
                ++Host.NewImages;
            }
            return Host.Image(Id,Token,std::move(Item));
        });
    }};
    if (!Lui_SetFocusCallbacks(Runtime,&Focus) || !Lui_SetWindowCallbacks(Runtime,&Lifecycle) ||
        !Lui_SetPresentationCallbacks(Runtime,&Presentation) || !Lui_SetImageCallbacks(Runtime,&Files) ||
        !Lui_SetImageSourceCallbacksV1(Runtime,&Pixels) || !Lui_SetAppearanceSupportV1(Runtime,1))
        throw std::runtime_error("Renderer registration");
    LuiBackendCallbacks Callbacks{this,
        [](void* C, int Id, const char* Name) {
            return Guard(C,[&](LuiDirect2D& Host) { return Host.Create(Id,Name); });
        },
        [](void* C, int Id, const char* Name, const char* Value) {
            return Guard(C,[&](LuiDirect2D& Host) { return Host.Property(Id,Name,Value); });
        },
        [](void* C, int Id, int Parent) {
            return Guard(C,[&](LuiDirect2D& Host) {
                Node* N = Host.Find(Id);
                if (!N) return 0;
                if (N->Parent != Parent) {
                    Host.Invalidate(*N, true);
                    ++N->Version;
                    N->Parent = Parent;
                    auto P = Host.Find(Parent);
                    N->Owner = P ? P->Owner : 0;
                    Host.Invalidate(*N, true);
                }
                return 1;
            });
        },
        [](void* C, int Id, double X, double Y, double Width, double Height, int Resize) {
            return Guard(C,[&](LuiDirect2D& Host) { return Host.Arrange(Id,X,Y,Width,Height,Resize!=0); });
        },
        [](void* C, int Id) {
            return Guard(C,[&](LuiDirect2D& Host) { return Host.Destroy(Id); });
        }};
    Lui_SetBackend(Runtime,Callbacks);
    UpdateTheme();
}

int LuiDirect2D::Notify(Surface& S, Event Reason, const char* Value) {
    if (!Services.Surface) return 1;
    int Status = Services.Surface(Services.Context, S.Id, S.Handle, Reason, Value);
    if (Status <= 0) Failed = true;
    return Status;
}

int LuiDirect2D::Create(int Id, std::string_view Name) {
    Kind K;
    if (Name=="Window") K=Kind::Window;
    else if (Name=="Frame") K=Kind::Box;
    else if (Name=="ScrollingFrame") K=Kind::Scroll;
    else if (Name=="TextLabel") K=Kind::Label;
    else if (Name=="TextButton") K=Kind::Button;
    else if (Name=="TextBox") K=Kind::Edit;
    else if (Name=="ImageLabel") K=Kind::Picture;
    else if (Name=="CheckBox") K=Kind::CheckBox;
    else if (Name=="Slider") K=Kind::Slider;
    else if (Name=="ProgressBar") K=Kind::Progress;
    else if (Name=="UIListLayout" || Name=="UIGridLayout" || Name=="UIPadding" || Name=="Folder" ||
             Name=="UIAspectRatioConstraint" || Name=="UISizeConstraint") K=Kind::Layout;
    else {
        Lui_ReportBackendError(Runtime, "[LUI:Direct2D] Unsupported control");
        return 0;
    }
    auto& N = Nodes[Id];
    if (N) return 0;
    N = std::make_unique<Node>(K);
    if (K!=Kind::Window) return 1;
    N->Owner = Id;
    auto S = std::make_shared<Surface>(*this,Id);
    Windows.emplace(Id,S);
    HWND Handle = CreateWindowExW(0,WindowClass,L"LUI", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
        CW_USEDEFAULT,CW_USEDEFAULT,640,480,nullptr,nullptr,GetModuleHandleW(nullptr),S.get());
    if (!Handle) return 0;
    S->Scale = std::max(1u,GetDpiForWindow(Handle))/96.f;
    return Notify(*S,Event::Created);
}

void LuiDirect2D::Invalidate(Node& N, bool Geometry) {
    if (auto S = Window(N.Owner)) {
        S->Geometry |= Geometry;
        S->Invalidate(Geometry ? nullptr : &N);
    }
}

int LuiDirect2D::Property(int Id, std::string_view Name, const char* Raw) {
    auto* N = Find(Id);
    if (!N) return 0;
    auto S = Window(N->Owner);
    std::string_view Value(Raw);
    bool On = Value=="true";
    if (Name=="__Style" || Name=="__Appearance") {
        // The runtime suppresses unchanged projections in LuiStyle::Project.
        auto Previous = N->Look.Opacity;
        N->Look.Parse(Value,N->Type);
        if (N->Look.Opacity!=Previous) Invalidate(*N,true);
        N->Layout.Reset();
    } else if (Name=="Visible") {
        if (N->Visible!=On) ++N->Version;
        N->Visible=On;
        if (N->Type==Kind::Window && S && !S->Retired) {
            // Show only once the owner has settled layout and the initial
            // content size. A hidden panel never flashes a decorated window.
            S->ShowPending=On;
            S->ActivateOnShow=Notify(*S,On?Event::Showing:Event::Hiding)!=2;
            if (!On) ShowWindow(S->Handle, SW_HIDE);
            else if (Running) {
                // Make the HWND available before the next deferred focus request.
                S->ShowPending=false;
                ShowWindow(S->Handle,S->ActivateOnShow ? SW_SHOW : SW_SHOWNOACTIVATE);
            }
        }
        Invalidate(*N,true);
        return 1;
    } else if (Name=="Enabled") {
        N->Enabled=On;
        Invalidate(*N,true);
        return 1;
    } else if (Name=="Title" && S && S->Handle) {
        SetWindowTextW(S->Handle,Wide(Value).c_str());
        return 1;
    } else if (Name=="Name" && N->Type==Kind::Window && S) {
        return Notify(*S,Event::Named,Raw);
    } else if (Name=="Text") {
        ++N->Version;
        N->Text=Wide(Value);
        N->Layout.Reset();
    } else if (Name=="AccessibilityLabel") {
        auto Next=Wide(Value);
        if (N->Label!=Next) ++N->Version;
        N->Label=std::move(Next);
        return 1;
    } else if (Name=="AccessibilityDescription") {
        N->Description=Wide(Value);
        return 1;
    } else if (Name=="__TextConfig") {
        N->Multiline=Integer(Value)!=0;
        N->Secret=Integer(Value)!=0;
        N->Limit=Integer(Value);
        N->Placeholder=Wide(Value);
        N->Layout.Reset();
    } else if (Name=="__Selection") {
        N->Selection=Integer(Value);
        N->Length=Integer(Value);
    } else if (Name=="Source") {
        // FlushChanges invokes Load *before* the Source notification. A
        // token here identifies the newly assigned image, not its predecessor.
        // Cancellation of the old request belongs to the runtime.
        if (!N->Token) N->Picture.reset();
    } else if (Name=="__ImageRegion") {
        for (auto& V : N->Region) V=Integer(Value);
    } else if (Name=="Checked") N->Checked=On;
    else if (Name=="Minimum") N->Minimum=std::strtod(Raw,nullptr);
    else if (Name=="Maximum") N->Maximum=std::strtod(Raw,nullptr);
    else if (Name=="Value") N->Value=std::strtod(Raw,nullptr);
    else return 1;
    if (S && S->Editing==Id) S->ApplyEdit(Name=="__Style" || Name=="__TextConfig" || Name=="__Appearance");
    Invalidate(*N);
    return 1;
}

int LuiDirect2D::Arrange(int Id, double X, double Y, double Width, double Height, bool ResizeWindow) {
    auto* N = Find(Id);
    if (!N) return 0;
    if (N->Type==Kind::Window && ResizeWindow) {
        if (auto S = Window(Id); S && S->Handle && !S->Retired) {
            RECT Before{};
            int W = int(std::clamp(std::round(Width),1.,32767.));
            int H = int(std::clamp(std::round(Height),1.,32767.));
            if (GetWindowRect(S->Handle,&Before) && (W!=Before.right-Before.left || H!=Before.bottom-Before.top)) {
                if (!SetWindowPos(S->Handle,nullptr,0,0,W,H,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)) return 0;
            }
        }
    }
    Rect Next{Dip(X),Dip(Y),Dip(X+Width),Dip(Y+Height)};
    if (std::memcmp(&Next,&N->Box,sizeof(Rect))!=0) {
        if (Next.right-Next.left!=N->Box.right-N->Box.left || Next.bottom-Next.top!=N->Box.bottom-N->Box.top)
            N->Layout.Reset();
        N->Box = Next;
        Invalidate(*N,true);
    }
    return 1;
}

int LuiDirect2D::Present(int Id, int Flags, double X, double Y, double W, double H, int Rank, bool Input) {
    auto* N=Find(Id);
    if (!N) return 0;
    // Clip is node-local. Keep the last geometry for dirty-region detection.
    // The runtime's bounded, canonical snapshot supplies the actual paint order.
    Rect Next = (Flags&1) ? Rect{N->Box.left+Dip(X), N->Box.top+Dip(Y),
        N->Box.left+Dip(X+W),N->Box.top+Dip(Y+H)} : N->Box;
    if (N->Rank!=Rank || N->Eligible!=Input || std::memcmp(&Next,&N->Cut,sizeof(Rect))!=0) {
        N->Rank=Rank;
        N->Eligible=Input;
        N->Cut=Next;
        Invalidate(*N,true);
    }
    return 1;
}

int LuiDirect2D::Destroy(int Id) {
    auto* N=Find(Id);
    if (!N) return 1;
    CancelImage(N->Token);
    Invalidate(*N,true);
    if (auto S=Window(Id)) {
        S->Retire();
        Windows.erase(Id);
    }
    Nodes.erase(Id);
    return 1;
}

int LuiDirect2D::Image(int Id, uint64_t Token, std::shared_ptr<Direct::Image> Asset) {
    auto* N=Find(Id);
    if (!N || N->Type!=Kind::Picture || Token==0) return 0;
    CancelImage(N->Token);
    N->Token=Token;
    N->Picture=std::move(Asset);
    Pending.emplace(Token,Id);
    return 1;
}

void LuiDirect2D::CancelImage(uint64_t Token) {
    if (!Token) return;
    auto It=Pending.find(Token);
    if (It==Pending.end()) return;
    if (auto* N=Find(It->second); N && N->Token==Token) {
        N->Picture.reset();
        N->Token=0;
        Invalidate(*N);
    }
    Pending.erase(It);
}

Surface::~Surface() {
    if (EditFont) DeleteObject(EditFont);
    if (EditBackground) DeleteObject(EditBackground);
}

void Surface::Retire() {
    if (Retired) return;
    Retired=true;
    StopAccessibility();
    EndEdit();
    Host.Notify(*this, Event::Retiring);
    if (Handle) {
        // Do not let the OS destroy a runtime-owned popup behind its back.
        for (auto& Pair : Host.Windows) {
            HWND Child=Pair.second->Handle;
            if (Child && GetWindow(Child,GW_OWNER)==Handle) SetWindowLongPtrW(Child,GWLP_HWNDPARENT,0);
        }
        DestroyWindow(Handle);
    }
}

void Surface::Invalidate(Node* N) {
    if (!Handle || Retired) return;
    if (!N || N->Type==Kind::Window || Geometry) InvalidateRect(Handle,nullptr,FALSE);
    else {
        Rect R = Intersect(N->Box,N->Cut);
        if (Empty(R)) return;
        RECT Dirty{LONG(std::floor(R.left*Scale))-2,LONG(std::floor(R.top*Scale))-2,
            LONG(std::ceil(R.right*Scale))+2,LONG(std::ceil(R.bottom*Scale))+2};
        InvalidateRect(Handle,&Dirty,FALSE);
    }
}

bool Surface::Sync() {
    if (!Geometry) return true;
    if (Retired || !Handle) return false;
    auto Capacity = std::min<size_t>(LUI_WINDOW_PRESENTATION_MAX_ENTRIES, Host.Nodes.size()+1);
    Order.resize(Capacity);
    LuiWindowPresentationV1 Layout{sizeof(Layout),1,UINT(Capacity),0,Order.data()};
    int Status=Lui_GetWindowPresentation(Host.Runtime,Id,&Layout);
    if (Status!=1) {
        Order.clear();
        if (Status==2) Host.Failed=true;
        return false;
    }
    Order.resize(Layout.Count);
    Geometry=false;
    bool FocusValid=false, HoverValid=false, CaptureValid=false;
    for (auto& E : Order) {
        auto* N=Host.Find(E.Id);
        if (!N) continue;
        auto* Parent=Host.Find(E.ParentId);
        N->Owner=Id;
        N->Box=Bounds(E);
        N->Cut=Clip(E);
        N->Opacity=N->Look.Opacity*(Parent ? Parent->Opacity : 1.f);
        N->Eligible=(E.Flags&LUI_PRESENTATION_INPUT_ELIGIBLE)!=0;
        if (N->Eligible) {
            FocusValid |= Focused==E.Id;
            HoverValid |= Hovered==E.Id;
            CaptureValid |= Capture==E.Id;
        }
    }
    if (Capture && !CaptureValid) Cancel();
    if (Hovered && !HoverValid) Hover(0);
    else if (Hovered) Hover(Hovered); // Reparenting may have changed the ancestors.
    if (Focused && !FocusValid) Focus(0,false);
    if (Editing) PlaceEdit();
    return !Geometry && !Retired;
}

void LuiDirect2D::UpdateTheme() {
    HIGHCONTRASTW Contrast{sizeof(Contrast)};
    DWORD Value=1, Bytes=sizeof(Value);
    RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&Value,&Bytes);
    int Current = SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(Contrast),&Contrast,0) &&
        (Contrast.dwFlags&HCF_HIGHCONTRASTON) ? 2 : (Value ? 1 : 0);
    if (Theme!=Current) {
        Theme=Current;
        Lui_SystemThemeChanged(Runtime,Current==2 ? "HighContrast" : Current ? "Light" : "Dark");
    }
    LastTheme=GetTickCount64();
}

int LuiDirect2D::Run() {
    if (Running || Started) return 0;
    Running=Started=true;
    LastInput=GetTickCount64();
    ULONGLONG Due=LastInput;
    std::vector<std::shared_ptr<Surface>> Current;
    while (!Failed) {
        MSG Msg{};
        // Limit one turn so continuous mouse motion cannot starve owner work.
        for (int I=0; I<64 && PeekMessageW(&Msg,nullptr,0,0,PM_REMOVE); ++I) {
            if (Msg.message==WM_QUIT) return 1;
            if (Msg.hwnd==WakeWindow && Msg.message==WakeMessage) { Signal(); continue; }
            TranslateMessage(&Msg);
            DispatchMessageW(&Msg);
        }
        ULONGLONG Now=GetTickCount64();
        if (Wake || Now>=Due) {
            Wake=false;
            if (Lui_IsOwnerPumpReadyV1(Runtime)<0) return 0;
            if (!LastTheme) UpdateTheme();
            Current.clear();
            for (auto& Pair : Windows) if (!Pair.second->Retired) Current.push_back(Pair.second);
            for (auto& S : Current) {
                if (!S->Resize || !S->Handle || IsIconic(S->Handle)) continue;
                S->Resize=false;
                RECT R{};
                if (GetClientRect(S->Handle,&R) && R.right>0 && R.bottom>0)
                    Lui_WindowResized(Runtime,S->Id,R.right/double(S->Scale),R.bottom/double(S->Scale));
            }
            if (Services.Pump && !Services.Pump(Services.Context)) return 0;
            // A completion can replace another image. Take one token at a time.
            for (int I=0; I<64 && !Pending.empty(); ++I) {
                auto [Token,Id]=*Pending.begin();
                Pending.erase(Token);
                auto* N=Find(Id);
                if (!N || Token!=N->Token) continue;
                N->Token=0;
                bool Ok=N->Picture && Graphics.Decode(*N->Picture);
                if (!Ok) N->Picture.reset();
                Invalidate(*N);
                Lui_ImageCompleted(Runtime,Id,Token,Ok);
            }
            if (!Pending.empty()) Wake=true;
            if (NewImages>=64) {
                NewImages=0;
                for (auto It=Images.begin(); It!=Images.end();) {
                    if (It->second.expired()) It=Images.erase(It); else ++It;
                }
            }
            Lui_Pump(Runtime);
            if (Lui_IsOwnerPumpReadyV1(Runtime)<0) return 0;
            Current.clear();
            for (auto& Pair : Windows) if (!Pair.second->Retired) Current.push_back(Pair.second);
            if (Current.empty()) return 1;
            for (const auto& S : Current) {
                if (!S->Handle || S->Retired) continue;
                if (S->Resize) { Wake=true; continue; }
                if (S->ShowPending || IsWindowVisible(S->Handle)) {
                    if (!S->Sync()) continue;
                    if (S->ShowPending) {
                        S->ShowPending=false;
                        ShowWindow(S->Handle,S->ActivateOnShow ? SW_SHOW : SW_SHOWNOACTIVATE);
                        S->Invalidate();
                    }
                    if (S->RetryPaint) S->Invalidate();
                }
            }
            Due=Now+((Now-LastInput<350 || Lui_HasPendingWorkV1(Runtime)!=0) ? 16 : 250);
        }
        if (Wake) continue;
        Now=GetTickCount64();
        if (Now>=Due) continue;
        if (MsgWaitForMultipleObjectsEx(0,nullptr,DWORD(Due-Now),QS_ALLINPUT,MWMO_INPUTAVAILABLE)==WAIT_FAILED)
            return 0;
    }
    return 0;
}

extern "C" LuiDirect2D* LUI_CALL Lui_CreateDirect2D(LuiRuntime* Runtime, const LuiDirect2DServices* Services) {
    if (!Runtime || (Services && (Services->StructSize!=sizeof(*Services) || Services->Version!=1))) return nullptr;
    try {
        auto Host=std::make_unique<LuiDirect2D>(Runtime);
        if (Services) Host->Services=*Services;
        Host->Initialize();
        return Host.release();
    } catch (...) { return nullptr; }
}
extern "C" int LUI_CALL Lui_Direct2DRun(LuiDirect2D* Host) {
    try { return Host && Host->Run(); }
    catch (...) { return 0; }
}
extern "C" void LUI_CALL Lui_ReleaseDirect2D(LuiDirect2D* Host) { delete Host; }
extern "C" int LUI_CALL Lui_Direct2DCapture(LuiDirect2D* Host, const char* Name, const void* Data, uint32_t Bytes) {
    if (!Host || Host->Started || !Name || !*Name || !Data || !Bytes || Bytes>1024*1024 ||
        Host->AssetBytes+Bytes>64*1024*1024 || Host->Assets.size()>=1024) return 0;
    try {
        if (Host->Assets.count(Name)) return 0;
        const auto* First=static_cast<const BYTE*>(Data);
        auto Blob=std::make_shared<std::vector<BYTE>>(First,First+Bytes);
        Host->Assets.emplace(Name,LuiDirect2D::Asset{std::move(Blob),{}});
        Host->AssetBytes+=Bytes;
        return 1;
    } catch (...) {return 0;}
}
extern "C" void* LUI_CALL Lui_Direct2DWakeWindow(LuiDirect2D* Host) { return Host ? Host->WakeWindow : nullptr; }
extern "C" void LUI_CALL Lui_Direct2DWake(void* Window) {
    if (Window) PostMessageW(static_cast<HWND>(Window),WakeMessage,0,0);
}
