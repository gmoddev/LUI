#include "Renderer.h"
#include <imm.h>

namespace Direct {
namespace {
std::string Portable(WPARAM V) {
    if ((V>='0' && V<='9') || (V>='A' && V<='Z')) return std::string(1,char(V));
    if (V>=VK_F1 && V<=VK_F12) return "F"+std::to_string(V-VK_F1+1);
    switch (V) {
    case VK_RETURN:return "Enter"; case VK_ESCAPE:return "Escape"; case VK_TAB:return "Tab";
    case VK_SPACE:return "Space"; case VK_BACK:return "Backspace"; case VK_DELETE:return "Delete";
    case VK_INSERT:return "Insert"; case VK_HOME:return "Home"; case VK_END:return "End";
    case VK_PRIOR:return "PageUp"; case VK_NEXT:return "PageDown";
    case VK_LEFT:return "ArrowLeft"; case VK_RIGHT:return "ArrowRight";
    case VK_UP:return "ArrowUp"; case VK_DOWN:return "ArrowDown";
    case VK_SHIFT:return "Shift"; case VK_CONTROL:return "Control"; case VK_MENU:return "Alt";
    case VK_CAPITAL:return "CapsLock";
    }
    return {};
}

bool Down(int Key) { return GetKeyState(Key)<0; }

void Activate(LuiDirect2D& Host, int Id) {
    auto* N=Host.Find(Id);
    if (!N || !N->Enabled || !N->Eligible) return;
    if (N->Type==Kind::Button) Lui_Activate(Host.Runtime,Id);
    else if (N->Type==Kind::CheckBox) {
        N->Checked=!N->Checked;
        Host.Invalidate(*N);
        Lui_CheckedChanged(Host.Runtime,Id,N->Checked);
    }
}

int Scalars(std::wstring_view Text) {
    int Count=0;
    for (auto C : Text) if (C<0xdc00 || C>0xdfff) ++Count;
    return Count;
}
int Units(std::wstring_view Text, int Count) {
    int I=0;
    while (I<int(Text.size()) && Count>0) {
        if (Text[I]>=0xd800 && Text[I]<=0xdbff && I+1<int(Text.size())) ++I;
        ++I; --Count;
    }
    return I;
}
COLORREF Rgb(Color C) { return RGB(BYTE(C.r*255+.5f),BYTE(C.g*255+.5f),BYTE(C.b*255+.5f)); }
}

void Surface::Hover(int Target) {
    // Match a routed MouseEnter/MouseLeave path. Moving from one button to
    // another does not leave the shared panel or dismiss its open flyout.
    if (!Target && HoverPath.empty()) return;
    if (Target==Hovered && !HoverPath.empty()) {
        int Current=Target;
        for (auto It=HoverPath.rbegin(); It!=HoverPath.rend(); ++It) {
            auto* N=Host.Find(Current);
            if (!N || Current!=*It || !N->Eligible || N->Owner!=Id) { Current=0; break; }
            Current=N->Parent;
        }
        if (Current==Id) return;
    }
    std::vector<int> Path;
    for (int Current=Target; Current && Current!=Id;) {
        auto* N=Host.Find(Current);
        if (!N || N->Owner!=Id || Path.size()>=Host.Nodes.size()) break;
        if (N->Eligible && N->Type!=Kind::Layout) Path.push_back(Current);
        Current=N->Parent;
    }
    std::reverse(Path.begin(),Path.end());
    size_t Shared=0;
    while (Shared<Path.size() && Shared<HoverPath.size() && Path[Shared]==HoverPath[Shared]) ++Shared;
    auto Generation=++HoverGeneration;
    while (HoverPath.size()>Shared) {
        int Old=HoverPath.back();
        HoverPath.pop_back();
        Hovered=HoverPath.empty()?0:HoverPath.back();
        if (auto* N=Host.Find(Old)) {
            Invalidate(N);
            Lui_HoverChanged(Host.Runtime,Old,0);
            if (Retired || Generation!=HoverGeneration) return;
        }
    }
    for (size_t I=Shared; I<Path.size(); ++I) {
        int Next=Path[I];
        auto* N=Host.Find(Next);
        if (!N || N->Owner!=Id || !N->Eligible || Retired) break;
        HoverPath.push_back(Next);
        Hovered=Next;
        Invalidate(N);
        Lui_HoverChanged(Host.Runtime,Next,1);
        if (Retired || Generation!=HoverGeneration) return;
    }
}

void Surface::Cancel() {
    int Old=Capture;
    Capture=0;
    Buttons=0;
    if (Handle && GetCapture()==Handle) ReleaseCapture();
    if (Old && Host.Find(Old)) {
        Invalidate(Host.Find(Old));
        Lui_PointerInputV2(Host.Runtime,Old,3,0,1,0,0,0);
    }
}

void Surface::Focus(int Target, bool ByKeyboard) {
    if (Retired) return;
    if (Target) {
        auto* N=Host.Find(Target);
        if (!N || !N->Focusable() || !N->Eligible || !N->Enabled || N->Owner!=Id) return;
    }
    Keyboard=ByKeyboard;
    if (Target==Focused) {
        if (Target) Invalidate(Host.Find(Target));
        return;
    }
    int Old=Focused;
    Focused=0;
    Space=false;
    EndEdit();
    if (Old && Host.Find(Old)) {
        Invalidate(Host.Find(Old));
        Lui_FocusChanged(Host.Runtime,Old,0);
    }
    if (!Target || Retired || Focused) return;
    auto* N=Host.Find(Target);
    if (!N || !N->Eligible || N->Owner!=Id) return;
    Focused=Target;
    Invalidate(N);
    if (N->Type==Kind::Edit) StartEdit(Target);
    else if (GetFocus()!=Handle && GetForegroundWindow()==Handle) SetFocus(Handle);
    if (!Retired && Focused==Target) Lui_FocusChanged(Host.Runtime,Target,1);
    if (!Retired && Focused==Target && Accessibility) NotifyFocus(Target);
}

void Surface::Tab(bool Reverse) {
    if (!Sync()) return;
    std::vector<int> Stops;
    for (const auto& E : Order) {
        auto* N=Host.Find(E.Id);
        if (N && N->Eligible && N->Focusable()) Stops.push_back(E.Id);
    }
    if (Stops.empty()) return;
    auto It=std::find(Stops.begin(),Stops.end(),Focused);
    if (Reverse) Focus(It==Stops.end() || It==Stops.begin()?Stops.back():*(It-1),true);
    else Focus(It==Stops.end() || It+1==Stops.end()?Stops.front():*(It+1),true);
}

void Surface::Mouse(UINT Msg, WPARAM W, LPARAM L) {
    if (!Sync()) return;
    int Hit=0;
    POINT Point{GET_X_LPARAM(L),GET_Y_LPARAM(L)};
    bool Wheel=Msg==WM_MOUSEWHEEL || Msg==WM_MOUSEHWHEEL;
    if (Wheel) ScreenToClient(Handle,&Point);
    double X=Point.x/double(Scale),Y=Point.y/double(Scale);
    if (!Lui_HitTest(Host.Runtime,Id,X,Y,&Hit)) return;
    if (Wheel) {
        int Delta=GET_WHEEL_DELTA_WPARAM(W);
        bool Horizontal=Msg==WM_MOUSEHWHEEL || Down(VK_SHIFT);
        double Step=Delta*40.0/WHEEL_DELTA;
        if (Hit && Lui_ScrollInput(Host.Runtime,Hit,Horizontal ? Step : 0,Horizontal ? 0 : -Step)==1) return;
        if (!Horizontal && Host.Services.Wheel) Host.Services.Wheel(Host.Services.Context,Id,X,Y,Delta);
        return;
    }
    if (!Tracking) {
        TRACKMOUSEEVENT Track{sizeof(Track),TME_LEAVE,Handle,0};
        Tracking=TrackMouseEvent(&Track)!=FALSE;
    }
    Hover(Hit);
    if (Retired) return;
    bool Press=Msg==WM_LBUTTONDOWN || Msg==WM_RBUTTONDOWN || Msg==WM_MBUTTONDOWN || Msg==WM_XBUTTONDOWN;
    bool Move=Msg==WM_MOUSEMOVE;
    int Button=Move?0 : Msg==WM_LBUTTONDOWN || Msg==WM_LBUTTONUP ? 1 :
        Msg==WM_RBUTTONDOWN || Msg==WM_RBUTTONUP ? 2 :
        Msg==WM_MBUTTONDOWN || Msg==WM_MBUTTONUP ? 3 : GET_XBUTTON_WPARAM(W)==XBUTTON1 ? 4 : 5;
    unsigned Bit=Button ? 1u<<(Button-1) : 0;
    int Target=Capture ? Capture : Hit;
    auto* N=Host.Find(Target);
    if (!N || !N->Eligible || N->Owner!=Id) {
        if (Capture) Cancel();
        if (Press && Button==1) Focus(0,false);
        return;
    }
    if (!Move && !Press && !(Buttons&Bit)) return;
    if (Press) {
        if (N->Focusable()) Focus(Target,false);
        else Focus(0,false);
        N=Host.Find(Target);
        if (!N || Retired || !N->Eligible) return;
        Capture=Target;
        Buttons|=Bit;
        SetCapture(Handle);
        Invalidate(N);
    }
    if (!Press && !Move) {
        Buttons&=~Bit;
        if (!Buttons) {
            Capture=0;
            if (GetCapture()==Handle) ReleaseCapture();
        }
        Invalidate(N);
    }
    Rect R=N->Box;
    int Result=Lui_PointerInputV2(Host.Runtime,Target,Press?0:Move?1:2,0,1,X-R.left,Y-R.top,Button);
    if (Retired || !Result) {
        if (Press && Capture==Target) Cancel();
        return;
    }
    if (auto* Current=Host.Find(Target); Current && Current->Type==Kind::Slider &&
        ((Buttons&1) || Button==1) && R.right>R.left) {
        Current->Value=Current->Minimum+std::clamp((X-R.left)/(R.right-R.left),0.,1.)*(Current->Maximum-Current->Minimum);
        Invalidate(Current);
        Lui_ValueChanged(Host.Runtime,Target,Current->Value);
    }
    if (!Press && !Move && Button==1 && Hit==Target) Activate(Host,Target);
}

bool Surface::Key(UINT Msg, WPARAM W, LPARAM L) {
    bool Release=Msg==WM_KEYUP || Msg==WM_SYSKEYUP;
    bool Repeat=(L&(1LL<<30))!=0;
    Host.Signal();
    if (!Focused && W==VK_TAB && !Release) {Tab(Down(VK_SHIFT));return true;}
    int Origin=Focused;
    auto* N=Host.Find(Origin);
    if (!N || !N->Eligible) return false;
    auto Name=Portable(W);
    if (Name.empty()) return false;
    bool Button=N->Type==Kind::Button || N->Type==Kind::CheckBox;
    bool Text=N->Type==Kind::Edit;
    unsigned Mods=(Down(VK_CONTROL)?1:0)|(Down(VK_SHIFT)?2:0)|(Down(VK_MENU)?4:0);
    Lui_KeyInput(Host.Runtime,Origin,Release?2:Repeat?1:0,Name.c_str());
    if (Retired || Origin!=Focused || !Host.Find(Origin)) return true;
    if (W==VK_TAB && !(Mods&5)) {
        if (!Release) Tab((Mods&2)!=0);
        return true;
    }
    if (Button && W==VK_SPACE && !(Mods&5)) {
        bool WasPressed=Space;
        Space=!Release;
        Invalidate(Host.Find(Origin));
        if (Release && WasPressed) Activate(Host,Origin);
        return true;
    }
    if (Button && W==VK_RETURN && !Mods) {
        if (!Repeat && !Release) Activate(Host,Origin);
        return true;
    }
    if (!Release && W!=VK_CONTROL && W!=VK_SHIFT && W!=VK_MENU && W!=VK_CAPITAL)
        Lui_WindowShortcut(Host.Runtime,Id,Origin,Name.c_str(),Mods,Repeat);
    return Retired || Focused!=Origin || !Host.Find(Origin) || (Text && (W==VK_ESCAPE || (W==VK_RETURN && !Composing && !Host.Find(Origin)->Multiline)));
}

void Surface::StartEdit(int Target) {
    auto* N=Host.Find(Target);
    if (!N || !Handle) return;
    // Only the focused editor owns a native control. Keep Windows IME,
    // selection, undo, system caret, clipboard and screen-reader behavior.
    DWORD Flags=WS_CHILD | WS_TABSTOP | ES_LEFT | ES_NOHIDESEL |
        (N->Multiline ? ES_MULTILINE|ES_AUTOVSCROLL|ES_WANTRETURN : ES_AUTOHSCROLL);
    if (N->Secret) Flags|=ES_PASSWORD;
    Edit=CreateWindowExW(0,L"EDIT",L"",Flags,0,0,1,1,Handle,nullptr,GetModuleHandleW(nullptr),nullptr);
    if (!Edit) return;
    Editing=Target;
    SetWindowSubclass(Edit,EditProc,1,reinterpret_cast<DWORD_PTR>(this));
    ApplyEdit(true);
    ShowWindow(Edit,SW_SHOWNOACTIVATE);
    SetFocus(Edit);
}

void Surface::PlaceEdit() {
    auto* N=Host.Find(Editing);
    if (!N || !Edit) return;
    Rect R=Intersect(N->Box,N->Cut);
    float Height=std::min(R.bottom-R.top,N->Look.Size*1.55f);
    if (!N->Multiline) {
        R.top=(R.top+R.bottom-Height)/2;
        R.bottom=R.top+Height;
    } else { R.top+=4; R.bottom-=4; }
    R.left+=8; R.right-=8;
    if (Empty(R)) { ShowWindow(Edit,SW_HIDE); return; }
    SetWindowPos(Edit,HWND_TOP,int(std::round(R.left*Scale)),int(std::round(R.top*Scale)),
        int(std::round((R.right-R.left)*Scale)),int(std::round((R.bottom-R.top)*Scale)),
        SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

void Surface::ApplyEdit(bool RefreshStyle) {
    auto* N=Host.Find(Editing);
    if (!N || !Edit || Applying) return;
    Applying=true;
    if (RefreshStyle) {
        int Height=-int(std::round(N->Look.Size*Scale));
        if (!EditFont || EditHeight!=Height || EditWeight!=N->Look.Weight || EditFamily!=N->Look.Font) {
            HFONT Font=CreateFontW(Height,0,0,0,N->Look.Weight,FALSE,FALSE,FALSE,
                DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,N->Look.Font.c_str());
            if (Font) {
                SendMessageW(Edit,WM_SETFONT,reinterpret_cast<WPARAM>(Font),TRUE);
                if (EditFont) DeleteObject(EditFont);
                EditFont=Font;
                EditHeight=Height;
                EditWeight=N->Look.Weight;
                EditFamily=N->Look.Font;
            }
        }
        auto Color=Rgb(N->Look.Colors[0].Background);
        if (!EditBackground || EditColor!=Color) {
            if (EditBackground) DeleteObject(EditBackground);
            EditBackground=CreateSolidBrush(Color);
            EditColor=Color;
        }
        SendMessageW(Edit,EM_SETLIMITTEXT,std::min(131068,N->Limit*2),0);
        SendMessageW(Edit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(N->Placeholder.c_str()));
        InvalidateRect(Edit,nullptr,TRUE);
    }
    std::wstring Current(GetWindowTextLengthW(Edit)+1,L'\0');
    Current.resize(GetWindowTextW(Edit,Current.data(),int(Current.size())));
    if (Current!=N->Text) SetWindowTextW(Edit,N->Text.c_str());
    if (!N->Secret) SendMessageW(Edit,EM_SETSEL,Units(N->Text,N->Selection),Units(N->Text,N->Selection+N->Length));
    Applying=false;
    if (RefreshStyle) PlaceEdit();
}

void Surface::ReadEdit() {
    int Target=Editing;
    auto* N=Host.Find(Target);
    if (Applying || !Edit || Composing || !N || Retired) return;
    std::wstring Text(GetWindowTextLengthW(Edit)+1,L'\0');
    Text.resize(GetWindowTextW(Edit,Text.data(),int(Text.size())));
    DWORD Start=0,End=0;
    SendMessageW(Edit,EM_GETSEL,reinterpret_cast<WPARAM>(&Start),reinterpret_cast<LPARAM>(&End));
    if (!Text.empty() && Text.back()>=0xd800 && Text.back()<=0xdbff) return; // First half of WM_CHAR pair.
    int First=N->Secret ? 0 : Scalars(std::wstring_view(Text).substr(0,Start));
    int Length=N->Secret ? 0 : Scalars(std::wstring_view(Text).substr(0,End))-First;
    if (Text==N->Text && First==N->Selection && Length==N->Length) return;
    std::string Bytes;
    try { Bytes=Utf8(Text); }
    catch (const std::invalid_argument&) { ApplyEdit();return; }
    if (Scalars(Text)>N->Limit || Bytes.size()>65534) { ApplyEdit();return; }
    N->Text=Text; N->Selection=First; N->Length=Length;
    N->Layout.Reset();
    Host.Signal();
    Lui_TextInput(Host.Runtime,Target,Bytes.c_str(),First,Length);
}

void Surface::EndEdit() {
    auto Previous=Edit;
    if (!Previous) return;
    Edit=nullptr;
    Editing=0;
    Composing=false;
    RemoveWindowSubclass(Previous,EditProc,1);
    DestroyWindow(Previous);
    if (EditFont) { DeleteObject(EditFont); EditFont=nullptr; }
    if (EditBackground) { DeleteObject(EditBackground); EditBackground=nullptr; }
}

LRESULT CALLBACK Surface::EditProc(HWND Child, UINT Msg, WPARAM W, LPARAM L, UINT_PTR, DWORD_PTR Data) {
    auto* S=reinterpret_cast<Surface*>(Data);
    auto Pin=S->Host.Window(S->Id);
    try {
        if (Msg==WM_IME_STARTCOMPOSITION) {
            S->Composing=true;
            Lui_TextComposition(S->Host.Runtime,S->Editing,0,"");
        } else if (Msg==WM_IME_COMPOSITION && (L&GCS_COMPSTR)) {
            HIMC Context=ImmGetContext(Child);
            if (Context) {
                wchar_t Buffer[1024];
                LONG Size=ImmGetCompositionStringW(Context,GCS_COMPSTR,Buffer,sizeof(Buffer));
                ImmReleaseContext(Child,Context);
                if (Size>=0 && Size<=sizeof(Buffer))
                    Lui_TextComposition(S->Host.Runtime,S->Editing,1,Utf8({Buffer,size_t(Size)/2}).c_str());
            }
        } else if (Msg==WM_KEYDOWN || Msg==WM_KEYUP || Msg==WM_SYSKEYDOWN || Msg==WM_SYSKEYUP) {
            if (!S->Composing && S->Key(Msg,W,L)) return 0;
        } else if (Msg==WM_CHAR && (W==VK_TAB || W==VK_ESCAPE ||
                   (W==VK_RETURN && S->Host.Find(S->Editing) && !S->Host.Find(S->Editing)->Multiline))) return 0;
        else if (Msg==WM_KILLFOCUS && reinterpret_cast<HWND>(W)!=S->Handle) {
            // Post focus loss. Destroying an edit from its own WM_KILLFOCUS
            // interrupts the native focus transfer.
            PostMessageW(S->Handle,WM_APP+0x723,0,0);
        }
        if (S->Edit!=Child) return 0;
        auto Result=DefSubclassProc(Child,Msg,W,L);
        if (S->Edit!=Child) return Result;
        if (Msg==WM_IME_ENDCOMPOSITION) {
            S->Composing=false;
            Lui_TextComposition(S->Host.Runtime,S->Editing,2,"");
        }
        if (Msg==WM_KEYUP || Msg==WM_LBUTTONUP || Msg==WM_CHAR || Msg==WM_PASTE ||
            Msg==WM_CUT || Msg==WM_UNDO || Msg==WM_IME_ENDCOMPOSITION) S->ReadEdit();
        return Result;
    } catch (...) { S->Host.Failed=true;return 0; }
}

LRESULT Surface::Message(UINT Msg, WPARAM W, LPARAM L) {
    switch (Msg) {
    case WM_GETOBJECT:
        if (auto Result=AccessibilityObject(W,L)) return Result;
        break;
    case InvokeMessage:
        if (auto* N=Host.Find(int(W)); N && N->Owner==Id && N->Eligible && N->Visible &&
            IsWindowVisible(Handle) && N->Version==uint64_t(L)) {
            Host.Signal();
            Activate(Host,int(W));
        }
        return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT State{};
        HDC DC=BeginPaint(Handle,&State);
        auto Begin=Clock::now();
        HWND Owner=Handle;
        if (!IsRectEmpty(&State.rcPaint)) {
            try { RetryPaint=!Host.Graphics.Paint(*this,DC,State.rcPaint); }
            catch (...) { EndPaint(Owner,&State);throw; }
        }
        EndPaint(Owner,&State);
        if (Host.Running && !Retired && !RetryPaint)
            Lui_RecordPerformance(Host.Runtime,2,std::chrono::duration<double,std::milli>(Clock::now()-Begin).count());
        return 0;
    }
    case WM_PRINT:
    case WM_PRINTCLIENT: {
        RECT R{};
        if (GetClientRect(Handle,&R)) Host.Graphics.Paint(*this,reinterpret_cast<HDC>(W),R);
        if (Msg==WM_PRINT && (L&PRF_CHILDREN)) DefWindowProcW(Handle,WM_PRINT,W,PRF_CHILDREN);
        return 0;
    }
    case WM_SIZE:
        if (W!=SIZE_MINIMIZED) { Resize=true; Geometry=true; Host.Wake=true; }
        return 0;
    case WM_DPICHANGED: {
        Scale=std::max(1,LOWORD(W)+0)/96.f;
        auto& R=*reinterpret_cast<const RECT*>(L);
        SetWindowPos(Handle,nullptr,R.left,R.top,R.right-R.left,R.bottom-R.top,SWP_NOACTIVATE|SWP_NOZORDER);
        Geometry=Resize=true;
        if (Edit) ApplyEdit(true);
        Host.Wake=true;
        Host.Notify(*this,Event::Displays);
        Invalidate();
        return 0;
    }
    case WM_SETTINGCHANGE: case WM_THEMECHANGED:
        Host.LastTheme=0;
        if (Msg!=WM_SETTINGCHANGE || W!=SPI_SETWORKAREA) {Host.Wake=true;break;}
        [[fallthrough]];
    case WM_DISPLAYCHANGE: Host.Notify(*this,Event::Displays); Host.Wake=true;break;
    case WM_ACTIVATE:
        if (LOWORD(W)==WA_INACTIVE) { Cancel(); Hover(0); }
        Host.Notify(*this,LOWORD(W)==WA_INACTIVE ? Event::Deactivation : Event::Activation);
        Host.Signal();
        break;
    case WM_KILLFOCUS:
        if (!Edit || reinterpret_cast<HWND>(W)!=Edit) Focus(0,false);
        return 0;
    case WM_APP+0x723:
        if (GetFocus()!=Handle && GetFocus()!=Edit) Focus(0,false);
        return 0;
    case WM_CLOSE:
        if (!CloseQueued) CloseQueued=PostMessageW(Handle,CloseMessage,0,0)!=FALSE;
        return 0;
    case CloseMessage:
        CloseQueued=false;
        if (Host.Running) {
            Lui_WindowCloseRequested(Host.Runtime,Id);
            Host.Signal();
        }
        return 0;
    case WM_MOUSELEAVE: Tracking=false;Hover(0);return 0;
    case WM_CANCELMODE: case WM_CAPTURECHANGED: if (Capture) Cancel();return 0;
    case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN: case WM_XBUTTONDOWN:
    case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_XBUTTONUP:
    case WM_MOUSEMOVE: case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL: {
        if (Host.Running) {
            Host.Signal();
            auto Begin=Clock::now();
            Mouse(Msg,W,L);
            Lui_RecordPerformance(Host.Runtime,1,std::chrono::duration<double,std::milli>(Clock::now()-Begin).count());
        }
        return Msg==WM_XBUTTONDOWN || Msg==WM_XBUTTONUP;
    }
    case WM_KEYDOWN: case WM_KEYUP: case WM_SYSKEYDOWN: case WM_SYSKEYUP:
        if (Key(Msg,W,L)) return 0;
        break;
    case WM_COMMAND: if (Edit && reinterpret_cast<HWND>(L)==Edit && HIWORD(W)==EN_CHANGE) ReadEdit();return 0;
    case WM_CTLCOLOREDIT:
        if (auto* N=Host.Find(Editing); N && EditBackground) {
            auto DC=reinterpret_cast<HDC>(W);
            SetTextColor(DC,Rgb(N->Look.Colors[0].Foreground));
            SetBkColor(DC,Rgb(N->Look.Colors[0].Background));
            return reinterpret_cast<LRESULT>(EditBackground);
        }
        break;
    }
    return Handle ? DefWindowProcW(Handle,Msg,W,L) : 0;
}
}
