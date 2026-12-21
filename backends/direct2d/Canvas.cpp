#include "Renderer.h"
#include <nlohmann/json.hpp>

namespace Direct {
namespace {
using Json = nlohmann::json;
Color System(int Id) {
    COLORREF C=GetSysColor(Id);
    return {GetRValue(C)/255.f,GetGValue(C)/255.f,GetBValue(C)/255.f,1};
}
Color Read(const Json& Values, const char* Name, Color Default) {
    auto Item=Values.find(Name);
    if (Item==Values.end() || !Item->is_array() || Item->size()!=3) return Default;
    return {Item->at(0).get<float>(),Item->at(1).get<float>(),Item->at(2).get<float>(),1};
}
float Number(const Json& Values, const char* Name, float Default) {
    auto Item=Values.find(Name);
    return Item!=Values.end() && Item->is_number() ? Item->get<float>() : Default;
}
std::string String(const Json& Values, const char* Name, const char* Default) {
    auto Item=Values.find(Name);
    return Item!=Values.end() && Item->is_string() ? Item->get<std::string>() : Default;
}
DWRITE_FONT_WEIGHT WeightOf(const std::string& Name) {
    static const char* Names[]={"Thin","ExtraLight","Light","Normal","Medium","Semibold","Bold","ExtraBold","Black"};
    for (int I=0; I<9; ++I) if (Name==Names[I]) return DWRITE_FONT_WEIGHT((I+1)*100);
    return DWRITE_FONT_WEIGHT_NORMAL;
}
}

void Style::Parse(std::string_view Text, Kind Type) {
    auto Values=Json::parse(Text);
    bool Button=Type==Kind::Button;
    bool Edit=Type==Kind::Edit;
    bool Contrast=Values.value("HighContrast",false);
    Focus=Contrast ? System(COLOR_HIGHLIGHT) : Read(Values,"_FocusColor",System(COLOR_HIGHLIGHT));
    Opacity=Number(Values,"Opacity",1);
    Border=Number(Values,"BorderSizePixel",Button || Edit ? 1 : 0);
    Radius=Number(Values,"CornerRadius",Button || Edit ? 4 : 0);
    Size=Number(Values,"TextSize",14);
    Weight=WeightOf(String(Values,"FontWeight","Normal"));
    Font=Wide(String(Values,"FontFamily","System"));
    if (Font==L"System") Font=L"Segoe UI";
    if (Font==L"Monospace") Font=L"Consolas";
    auto X=String(Values,"TextXAlignment",Button?"Center":"Left");
    auto Y=String(Values,"TextYAlignment",Button || Edit?"Center":"Top");
    Horizontal=X=="Center"?DWRITE_TEXT_ALIGNMENT_CENTER:X=="Right"?DWRITE_TEXT_ALIGNMENT_TRAILING:DWRITE_TEXT_ALIGNMENT_LEADING;
    Vertical=Y=="Center"?DWRITE_PARAGRAPH_ALIGNMENT_CENTER:Y=="Bottom"?DWRITE_PARAGRAPH_ALIGNMENT_FAR:DWRITE_PARAGRAPH_ALIGNMENT_NEAR;
    Wrap=Values.contains("TextWrapped") && Values["TextWrapped"]==true && !Edit;
    float Fill=1-Number(Values,"BackgroundTransparency",0);
    auto States=Values.find("_States");
    constexpr const char* Keys[]{"Base","Hover","Pressed","Disabled"};
    for (size_t I=0; I<Colors.size(); ++I) {
        auto& P=Colors[I];
        const auto& From=States!=Values.end() && States->contains(Keys[I]) ? States->at(Keys[I]) : Values;
        Color Default=Type==Kind::Window || Edit ? System(COLOR_WINDOW) : Button ? System(COLOR_BTNFACE) : Color{};
        P.Background=Contrast ? Default : Read(From,"BackgroundColor3",Default);
        P.Foreground=Contrast ? System(COLOR_WINDOWTEXT) : Read(From,"TextColor3",System(COLOR_WINDOWTEXT));
        P.Border=Contrast ? System(COLOR_WINDOWTEXT) : Read(From,"BorderColor3",System(COLOR_3DSHADOW));
        P.Background.a*=Fill;
        if (!I && Values.value("_TransparentBackground",false)) P.Background.a=0;
        if (I==3 && States==Values.end()) P.Foreground=System(COLOR_GRAYTEXT);
    }
}

Canvas::Canvas() {
    Check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,Factory.GetAddressOf()));
    Check(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(Write.GetAddressOf())));
}

void Canvas::EnsureTarget() {
    if (Target) return;
    // All windows on the owner share this software DC and its device resources.
    // BindDC covers only the invalid rectangle, also for WM_PRINTCLIENT.
    auto Props=D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),96,96);
    Check(Factory->CreateDCRenderTarget(&Props,&Target));
    Check(Target->CreateSolidColorBrush(D2D1::ColorF(0u),&Brush));
    Target->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
}

void Canvas::Reset(LuiDirect2D& Host) {
    for (auto& Pair : Host.Nodes) if (Pair.second->Picture) Pair.second->Picture->Bitmap.Reset();
    Brush.Reset();
    Target.Reset();
    for (auto& Pair : Host.Windows) Pair.second->Invalidate();
}

bool Canvas::Decode(Image& Data) {
    if (Data.Bitmap || !Data.Decoded.empty()) return true;
    LuiImageSourceViewV1 V{sizeof(V),1};
    if (Data.Source) {
        if (!Lui_ImageSourceViewV1(Data.Source,&V)) return false;
        if (V.Kind==2) {
            if (!V.Data || !V.Width || !V.Height || V.Width>8192 || V.Height>8192 ||
                V.RowStride<4*V.Width || uint64_t(V.Height)*V.RowStride>V.ByteCount) return false;
            return Data.Admit(Pixels,V.Width,V.Height);
        }
        if (V.Kind!=1) return false;
    } else {
        if (!Data.Encoded) return false;
        V.Data=Data.Encoded->data();
        V.ByteCount=Data.Encoded->size();
    }
    if (!V.Data || V.ByteCount<4 || V.ByteCount>16*1024*1024) return false;
    if (!Wic && FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&Wic)))) return false;
    ComPtr<IWICStream> Stream;
    ComPtr<IWICBitmapDecoder> Decoder;
    ComPtr<IWICBitmapFrameDecode> Frame;
    ComPtr<IWICFormatConverter> Converter;
    UINT W=0,H=0;
    GUID Container{};
    if (FAILED(Wic->CreateStream(&Stream)) ||
        FAILED(Stream->InitializeFromMemory(static_cast<BYTE*>(const_cast<void*>(V.Data)),UINT(V.ByteCount))) ||
        FAILED(Wic->CreateDecoderFromStream(Stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&Decoder)) ||
        FAILED(Decoder->GetContainerFormat(&Container)) ||
        !(Container==GUID_ContainerFormatPng || Container==GUID_ContainerFormatJpeg) ||
        FAILED(Decoder->GetFrame(0,&Frame)) || FAILED(Frame->GetSize(&W,&H)) ||
        !W || !H || W>8192 || H>8192 || uint64_t(W)*H>4194304 ||
        FAILED(Wic->CreateFormatConverter(&Converter)) ||
        FAILED(Converter->Initialize(Frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,
            nullptr,0,WICBitmapPaletteTypeCustom))) return false;
    if (!Data.Admit(Pixels,W,H)) return false;
    std::vector<BYTE> Buffer(W*H*4);
    if (FAILED(Converter->CopyPixels(nullptr,W*4,UINT(Buffer.size()),Buffer.data()))) return false;
    Data.Decoded=std::move(Buffer);
    return true;
}

ID2D1Bitmap* Canvas::Upload(Image& Data) {
    if (Data.Bitmap || !Data.Width) return Data.Bitmap.Get();
    // Re-decode a captured blob only after device loss. Never keep a second
    // full-size decoded buffer while the target bitmap is resident.
    if (Data.Decoded.empty() && !Decode(Data)) return nullptr;
    const void* Pixels=Data.Decoded.data();
    uint32_t Pitch=Data.Width*4;
    if (Data.Decoded.empty()) {
        LuiImageSourceViewV1 V{sizeof(V),1};
        if (!Data.Source || !Lui_ImageSourceViewV1(Data.Source,&V) || V.Kind!=2) return nullptr;
        Pixels=V.Data;
        Pitch=V.RowStride;
    }
    auto Props=D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
    if (FAILED(Target->CreateBitmap(D2D1::SizeU(Data.Width,Data.Height),Pixels,Pitch,&Props,&Data.Bitmap))) return nullptr;
    std::vector<BYTE>().swap(Data.Decoded);
    return Data.Bitmap.Get();
}

ID2D1Brush* Canvas::Ink(Color C, float Alpha) {
    C.a*=Alpha;
    Brush->SetColor(C);
    return Brush.Get();
}

void Canvas::Label(Node& N, Rect R, Color Foreground) {
    if (Empty(R)) return;
    bool Placeholder=N.Type==Kind::Edit && N.Text.empty();
    auto& Value=Placeholder ? N.Placeholder : N.Text;
    if (Value.empty()) return;
    if (Placeholder) Foreground.a*=.7f;
    if (!N.Layout) {
        const auto& S=N.Look;
        ComPtr<IDWriteTextFormat> Format;
        if (FAILED(Write->CreateTextFormat(S.Font.c_str(),nullptr,S.Weight,DWRITE_FONT_STYLE_NORMAL,
                DWRITE_FONT_STRETCH_NORMAL,S.Size,L"",&Format))) return;
        Format->SetTextAlignment(S.Horizontal);
        Format->SetParagraphAlignment(N.Type==Kind::Edit ? DWRITE_PARAGRAPH_ALIGNMENT_CENTER : S.Vertical);
        Format->SetWordWrapping(S.Wrap ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (!S.Wrap && N.Type==Kind::Label && Value.size()>1) {
            ComPtr<IDWriteInlineObject> Ellipsis;
            DWRITE_TRIMMING Trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};
            if (SUCCEEDED(Write->CreateEllipsisTrimmingSign(Format.Get(),&Ellipsis))) Format->SetTrimming(&Trimming,Ellipsis.Get());
        }
        std::wstring Mask;
        if (N.Secret && !Placeholder) Mask.assign(Value.size(),L'\x2022');
        auto& Text=Mask.empty()?Value:Mask;
        if (FAILED(Write->CreateTextLayout(Text.c_str(),UINT(Text.size()),Format.Get(),
                R.right-R.left,R.bottom-R.top,&N.Layout))) return;
    }
    Target->DrawTextLayout({R.left,R.top},N.Layout.Get(),Ink(Foreground,N.Opacity),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void Canvas::PaintNode(Surface& S, Node& N, int Id) {
    auto R=N.Box;
    auto& Style=N.Look;
    auto Active=!N.Enabled ? State::Disabled :
        ((S.Capture==Id && (S.Buttons&1)) || (S.Focused==Id && S.Space)) ?
            State::Pressed : S.Hovered==Id ? State::Hover : State::Base;
    auto P=Style.Colors[size_t(Active)];
    float Radius=std::min({Style.Radius,(R.right-R.left)*.5f,(R.bottom-R.top)*.5f});
    if (P.Background.a>0) {
        if (Radius>0) Target->FillRoundedRectangle({R,Radius,Radius},Ink(P.Background,N.Opacity));
        else Target->FillRectangle(R,Ink(P.Background,N.Opacity));
    }
    if (Style.Border>0 && P.Border.a>0) {
        float B=Style.Border*.5f;
        Rect Inner{R.left+B,R.top+B,R.right-B,R.bottom-B};
        float Inside=std::max(0.f,Radius-B);
        if (!Empty(Inner)) Target->DrawRoundedRectangle({Inner,Inside,Inside},Ink(P.Border,N.Opacity),Style.Border);
    }
    // An icon-only or transparent hit target is still a keyboard tab stop.
    // Draw within the clip, independent of whether the button owns any text.
    if (S.Keyboard && S.Focused==Id && N.Focusable()) {
        Rect Focus{R.left+1,R.top+1,R.right-1,R.bottom-1};
        float Curve=std::max(0.f,Radius-1);
        if (!Empty(Focus)) Target->DrawRoundedRectangle({Focus,Curve,Curve},Ink(Style.Focus,N.Opacity),2);
    }
    switch (N.Type) {
    case Kind::CheckBox: {
        Rect Box{R.left+2,R.top+(R.bottom-R.top)*.5f-7,R.left+16,R.top+(R.bottom-R.top)*.5f+7};
        Target->DrawRectangle(Box,Ink(P.Foreground,N.Opacity));
        if (N.Checked) {
            Box.left+=3; Box.right-=3; Box.top+=3; Box.bottom-=3;
            Target->FillRectangle(Box,Ink(P.Foreground,N.Opacity));
        }
        R.left+=22;
        Label(N,R,P.Foreground);
        break;
    }
    case Kind::Label: case Kind::Button: Label(N,R,P.Foreground); break;
    case Kind::Edit:
        if (S.Editing!=Id) {
            R.left+=8;
            R.right-=8;
            Label(N,R,P.Foreground);
        }
        break;
    case Kind::Slider: case Kind::Progress: {
        float Ratio=N.Maximum>N.Minimum ? float(std::clamp((N.Value-N.Minimum)/(N.Maximum-N.Minimum),0.,1.)) : 0;
        float Y=(R.top+R.bottom)*.5f;
        Rect Line{R.left,Y-2,R.right,Y+2};
        Target->FillRectangle(Line,Ink(P.Foreground,N.Opacity*.3f));
        Line.right=Line.left+(Line.right-Line.left)*Ratio;
        Target->FillRectangle(Line,Ink(P.Foreground,N.Opacity));
        if (N.Type==Kind::Slider) Target->FillEllipse({{Line.right,Y},5,5},Ink(P.Foreground,N.Opacity));
        break;
    }
    case Kind::Picture:
        if (N.Picture) {
            auto* Bitmap=Upload(*N.Picture);
            if (!Bitmap) break;
            auto Size=Bitmap->GetSize();
            auto [X,Y,W,H]=N.Region;
            Rect Source{0,0,Size.width,Size.height};
            if (W || H) Source={float(X),float(Y),float(X)+W,float(Y)+H};
            if (Empty(Source) || Source.left<0 || Source.top<0 || Source.right>Size.width || Source.bottom>Size.height) break;
            float Width=Source.right-Source.left,Height=Source.bottom-Source.top;
            float Factor=std::min((R.right-R.left)/Width,(R.bottom-R.top)/Height);
            float Left=std::round((R.left+R.right-Width*Factor)*.5f*S.Scale)/S.Scale;
            float Top=std::round((R.top+R.bottom-Height*Factor)*.5f*S.Scale)/S.Scale;
            float Right=Left+std::round(Width*Factor*S.Scale)/S.Scale;
            float Bottom=Top+std::round(Height*Factor*S.Scale)/S.Scale;
            Rect Dest{Left,Top,Right,Bottom};
            if (!Empty(Dest)) Target->DrawBitmap(Bitmap,Dest,N.Opacity,
                std::abs(Factor*S.Scale-1.f)<.0001f ? D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR :
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,Source);
        }
        break;
    default: break;
    }
}

bool Canvas::Paint(Surface& S, HDC DC, RECT Area) {
    if (!DC || Area.left>=Area.right || Area.top>=Area.bottom || !S.Sync()) return false;
    auto& Host=S.Host;
    auto* Window=Host.Find(S.Id);
    if (!Window) return false;
    EnsureTarget();
    HRESULT Bound=Target->BindDC(DC,&Area);
    if (FAILED(Bound)) { Reset(Host); return false; }
    float Scale=S.Scale;
    Rect Dirty{Area.left/Scale,Area.top/Scale,Area.right/Scale,Area.bottom/Scale};
    Target->BeginDraw();
    Target->SetTransform(D2D1::Matrix3x2F(Scale,0,0,Scale,-float(Area.left),-float(Area.top)));
    auto Background=Window->Look.Colors[0].Background;
    Target->Clear(Background.a>0 ? Background : System(COLOR_WINDOW));
    for (const auto& E : S.Order) {
        if (!(E.Flags&LUI_PRESENTATION_VISIBLE) || E.Id==S.Id) continue;
        auto* N=Host.Find(E.Id);
        if (!N) continue;
        Rect Visible=Intersect(Intersect(N->Box,N->Cut),Dirty);
        if (Empty(Visible)) continue;
        Target->PushAxisAlignedClip(Visible,D2D1_ANTIALIAS_MODE_ALIASED);
        PaintNode(S,*N,E.Id);
        Target->PopAxisAlignedClip();
    }
    HRESULT Result=Target->EndDraw();
    if (Result==D2DERR_RECREATE_TARGET) { Reset(Host); return false; }
    Check(Result);
    return true;
}
}
