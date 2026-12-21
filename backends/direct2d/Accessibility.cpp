#include "Renderer.h"
#include <UIAutomation.h>
#include <atomic>
#include <new>

namespace Direct {
namespace {
// One root per queried window, virtual fragments on demand. STA marshaling
// keeps all geometry and focus reads on the runtime owner. No client owns
// a strong reference to the surface or a node after it has been retired.
class Provider final : public IRawElementProviderSimple, public IRawElementProviderFragment,
    public IRawElementProviderFragmentRoot, public IInvokeProvider {
    std::atomic<ULONG> References{1};
    std::weak_ptr<Surface> Owner;
    int Id;
    uint64_t Version;
    bool Button;

    static bool Exposed(const Node& N) {
        return N.Visible && N.Opacity>0 && (N.Focusable() || (!N.Label.empty() && N.Type!=Kind::Window)) &&
            !Empty(Intersect(N.Box,N.Cut));
    }
    std::shared_ptr<Surface> Get(Node** Result=nullptr) {
        auto S=Owner.lock();
        if (!S || S->Retired || !S->Handle) return {};
        if (Id) {
            Node* N=S->Host.Find(Id);
            if (!N || N->Version!=Version || N->Owner!=S->Id || !Exposed(*N)) return {};
            if (Result) *Result=N;
        }
        return S;
    }
    static HRESULT Child(Surface& S,int Id,IRawElementProviderFragment** Out) {
        if (!Id) return S.Accessibility->QueryInterface(IID_PPV_ARGS(Out));
        auto* N=S.Host.Find(Id);
        if (!N || !Exposed(*N)) return UIA_E_ELEMENTNOTAVAILABLE;
        auto* P=new(std::nothrow) Provider(S,Id,N);
        if (!P) return E_OUTOFMEMORY;
        *Out=static_cast<IRawElementProviderFragment*>(P);
        return S_OK;
    }
public:
    Provider(Surface& S,int Id=0,Node* N=nullptr) : Owner(S.Host.Window(S.Id)),Id(Id),
        Version(N ? N->Version : 0), Button(N && N->Type==Kind::Button) {}

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID Interface, void** Out) override {
        if (!Out) return E_POINTER;
        *Out=nullptr;
        if (Interface==__uuidof(IUnknown) || Interface==__uuidof(IRawElementProviderSimple))
            *Out=static_cast<IRawElementProviderSimple*>(this);
        else if (Interface==__uuidof(IRawElementProviderFragment)) *Out=static_cast<IRawElementProviderFragment*>(this);
        else if (!Id && Interface==__uuidof(IRawElementProviderFragmentRoot)) *Out=static_cast<IRawElementProviderFragmentRoot*>(this);
        else if (Button && Interface==__uuidof(IInvokeProvider)) *Out=static_cast<IInvokeProvider*>(this);
        if (!*Out) return E_NOINTERFACE;
        AddRef();return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {return ++References;}
    ULONG STDMETHODCALLTYPE Release() override {
        ULONG N=--References;
        if (!N) delete this;
        return N;
    }
    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* Options) override {
        *Options=ProviderOptions(ProviderOptions_ServerSideProvider|ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID Pattern, IUnknown** Out) override {
        *Out=nullptr;
        if (!Get()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (Button && Pattern==UIA_InvokePatternId) { *Out=static_cast<IInvokeProvider*>(this); AddRef(); }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID Property, VARIANT* Value) override {
        VariantInit(Value);
        Node* N=nullptr;
        auto S=Get(&N);
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!N) return S_OK; // HWND supplies the window's name and role.
        switch (Property) {
        case UIA_NamePropertyId:
            Value->vt=VT_BSTR;
            Value->bstrVal=SysAllocString(!N->Label.empty() ? N->Label.c_str() : N->Type==Kind::Edit ?
                N->Placeholder.c_str() : N->Text.c_str());
            return Value->bstrVal ? S_OK : E_OUTOFMEMORY;
        case UIA_HelpTextPropertyId:
            if (N->Description.empty()) break;
            Value->vt=VT_BSTR;
            Value->bstrVal=SysAllocString(N->Description.c_str());
            return Value->bstrVal ? S_OK : E_OUTOFMEMORY;
        case UIA_ControlTypePropertyId:
            Value->vt=VT_I4;
            Value->lVal=Button ? UIA_ButtonControlTypeId : N->Type==Kind::Edit ? UIA_EditControlTypeId :
                N->Type==Kind::CheckBox ? UIA_CheckBoxControlTypeId : N->Type==Kind::Slider ?
                UIA_SliderControlTypeId : N->Type==Kind::Scroll ? UIA_ListControlTypeId : UIA_TextControlTypeId;
            break;
        case UIA_IsControlElementPropertyId: case UIA_IsContentElementPropertyId:
            Value->vt=VT_BOOL; Value->boolVal=VARIANT_TRUE; break;
        case UIA_IsEnabledPropertyId: Value->vt=VT_BOOL; Value->boolVal=N->Eligible ? VARIANT_TRUE:VARIANT_FALSE; break;
        case UIA_HasKeyboardFocusPropertyId: Value->vt=VT_BOOL; Value->boolVal=S->Focused==Id ? VARIANT_TRUE:VARIANT_FALSE; break;
        case UIA_IsKeyboardFocusablePropertyId: Value->vt=VT_BOOL; Value->boolVal=N->Focusable()?VARIANT_TRUE:VARIANT_FALSE; break;
        case UIA_IsPasswordPropertyId: Value->vt=VT_BOOL; Value->boolVal=N->Secret ? VARIANT_TRUE:VARIANT_FALSE; break;
        case UIA_IsOffscreenPropertyId: Value->vt=VT_BOOL; Value->boolVal=IsWindowVisible(S->Handle)?VARIANT_FALSE:VARIANT_TRUE; break;
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** Out) override {
        *Out=nullptr;
        auto S=Get();
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        return Id ? S_OK : UiaHostProviderFromHwnd(S->Handle,Out);
    }
    HRESULT STDMETHODCALLTYPE Navigate(NavigateDirection Direction,IRawElementProviderFragment** Out) override {
        *Out=nullptr;
        auto S=Get();
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        if (Id && Direction==NavigateDirection_Parent) return Child(*S,0,Out);
        if (Id ? Direction!=NavigateDirection_NextSibling && Direction!=NavigateDirection_PreviousSibling :
                 Direction!=NavigateDirection_FirstChild && Direction!=NavigateDirection_LastChild) return S_OK;
        bool Ready=!Id, Reverse=Direction==NavigateDirection_LastChild || Direction==NavigateDirection_PreviousSibling;
        for (size_t I=0; I<S->Order.size(); ++I) {
            const auto& E=S->Order[Reverse ? S->Order.size()-1-I : I];
            if (E.Id==Id) {Ready=true;continue;}
            if (!Ready || !(E.Flags&LUI_PRESENTATION_VISIBLE)) continue;
            Node* N=S->Host.Find(E.Id);
            if (N && Exposed(*N)) return Child(*S,E.Id,Out);
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRuntimeId(SAFEARRAY** Out) override {
        *Out=nullptr;
        if (!Get()) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!Id) return S_OK;
        *Out=SafeArrayCreateVector(VT_I4,0,3);
        if (!*Out) return E_OUTOFMEMORY;
        int Parts[]{UiaAppendRuntimeId,Id,int(Version)};
        for (LONG I=0; I<3; ++I) SafeArrayPutElement(*Out,&I,&Parts[I]);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_BoundingRectangle(UiaRect* Area) override {
        *Area={};
        Node* N=nullptr;
        auto S=Get(&N);
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!N) return S_OK;
        POINT Origin{};
        if (!ClientToScreen(S->Handle,&Origin)) return UIA_E_ELEMENTNOTAVAILABLE;
        auto R=Intersect(N->Box,N->Cut);
        *Area={Origin.x+double(R.left)*S->Scale,Origin.y+double(R.top)*S->Scale,
            double(R.right-R.left)*S->Scale,double(R.bottom-R.top)*S->Scale};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetEmbeddedFragmentRoots(SAFEARRAY** Out) override { *Out=nullptr;return S_OK; }
    HRESULT STDMETHODCALLTYPE SetFocus() override {
        auto S=Get();
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        if (GetForegroundWindow()!=S->Handle) return E_ACCESSDENIED;
        if (!Id) return S_OK;
        if (!S->Host.Find(Id)->Eligible) return UIA_E_ELEMENTNOTENABLED;
        S->Focus(Id,true);
        return S->Focused==Id ? S_OK : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE get_FragmentRoot(IRawElementProviderFragmentRoot** Out) override {
        *Out=nullptr;
        auto S=Get();
        return S ? S->Accessibility->QueryInterface(IID_PPV_ARGS(Out)) : UIA_E_ELEMENTNOTAVAILABLE;
    }
    HRESULT STDMETHODCALLTYPE ElementProviderFromPoint(double X,double Y,IRawElementProviderFragment** Out) override {
        *Out=nullptr;
        auto S=Get();
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        POINT Start{};
        if (!ClientToScreen(S->Handle,&Start)) return UIA_E_ELEMENTNOTAVAILABLE;
        X=(X-Start.x)/S->Scale; Y=(Y-Start.y)/S->Scale;
        for (auto It=S->Order.rbegin(); It!=S->Order.rend(); ++It) {
            auto* N=S->Host.Find(It->Id);
            if (!N || !(It->Flags&LUI_PRESENTATION_VISIBLE) || !Exposed(*N)) continue;
            auto R=Intersect(N->Box,N->Cut);
            if (X>=R.left && X<R.right && Y>=R.top && Y<R.bottom) return Child(*S,It->Id,Out);
        }
        return Child(*S,0,Out);
    }
    HRESULT STDMETHODCALLTYPE GetFocus(IRawElementProviderFragment** Out) override {
        *Out=nullptr;
        auto S=Get();
        if (!S) return UIA_E_ELEMENTNOTAVAILABLE;
        return S->Focused ? Child(*S,S->Focused,Out) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE Invoke() override {
        Node* N=nullptr;
        auto S=Get(&N);
        if (!S || !Button || !N) return UIA_E_ELEMENTNOTAVAILABLE;
        if (!N->Eligible || !IsWindowVisible(S->Handle)) return UIA_E_ELEMENTNOTENABLED;
        return PostMessageW(S->Handle,InvokeMessage,Id,LPARAM(Version)) ? S_OK : E_FAIL;
    }
};
}

LRESULT Surface::AccessibilityObject(WPARAM W, LPARAM L) {
    if (LONG(L)!=UiaRootObjectId || Retired || !Host.Running) return 0;
    if (!Accessibility) Accessibility.Attach(static_cast<IRawElementProviderSimple*>(new Provider(*this)));
    ComPtr<IRawElementProviderSimple> Root;
    if (FAILED(Accessibility.As(&Root))) return 0;
    return UiaReturnRawElementProvider(Handle,W,L,Root.Get());
}

void Surface::NotifyFocus(int Target) {
    Node* N=Host.Find(Target);
    if (!N || !Accessibility || !UiaClientsAreListening()) return;
    ComPtr<IRawElementProviderSimple> Element;
    Element.Attach(new Provider(*this,Target,N));
    UiaRaiseAutomationEvent(Element.Get(),UIA_AutomationFocusChangedEventId);
}

void Surface::StopAccessibility() {
    if (!Accessibility) return;
    if (Handle) UiaReturnRawElementProvider(Handle,0,0,nullptr);
    Accessibility.Reset();
}
}
