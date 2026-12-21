#pragma once
#include "Direct2D.h"
#include "LuiOwnerWake.h"
#include "LuiExecution.h"
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Direct {
using Microsoft::WRL::ComPtr;
using Clock = std::chrono::steady_clock;
using Entry = LuiPresentationEntryV1;
using Event = LuiSurfaceEvent;
using Color = D2D1_COLOR_F;
using Rect = D2D1_RECT_F;
constexpr UINT WakeMessage = WM_APP + 0x721;
constexpr UINT CloseMessage = WM_APP + 0x722;
constexpr UINT InvokeMessage = WM_APP + 0x724;

inline void Check(HRESULT Status) {
    if (FAILED(Status)) throw std::runtime_error("Windows graphics operation failed");
}
inline float Dip(double Value) { return float(std::clamp(Value, -1.0e7, 1.0e7)); }
inline Rect Bounds(const Entry& E) { return {Dip(E.X), Dip(E.Y), Dip(E.X+E.Width), Dip(E.Y+E.Height)}; }
inline Rect Clip(const Entry& E) { return {Dip(E.ClipX), Dip(E.ClipY), Dip(E.ClipX+E.ClipWidth), Dip(E.ClipY+E.ClipHeight)}; }
inline Rect Intersect(Rect A, Rect B) {
    return {std::max(A.left, B.left), std::max(A.top, B.top), std::min(A.right, B.right), std::min(A.bottom, B.bottom)};
}
inline bool Empty(Rect R) { return R.right <= R.left || R.bottom <= R.top; }
inline std::wstring Wide(std::string_view Text) {
    if (Text.empty()) return {};
    int Size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text.data(), int(Text.size()), nullptr, 0);
    if (Size <= 0) throw std::invalid_argument("Invalid UTF-8");
    std::wstring Out(Size, L'\0');
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, Text.data(), int(Text.size()), Out.data(), Size);
    return Out;
}
inline std::string Utf8(std::wstring_view Text) {
    if (Text.empty()) return {};
    int Size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text.data(), int(Text.size()), nullptr, 0, nullptr, nullptr);
    if (Size <= 0) throw std::invalid_argument("Invalid UTF-16");
    std::string Out(Size, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, Text.data(), int(Text.size()), Out.data(), Size, nullptr, nullptr);
    return Out;
}

enum class Kind { Window, Box, Scroll, Label, Button, Edit, Picture, CheckBox, Slider, Progress, Layout };
enum class State { Base, Hover, Pressed, Disabled };
struct Palette {
    Color Background{}, Foreground{0,0,0,1}, Border{};
};
struct Style {
    std::array<Palette, 4> Colors{};
    Color Focus{};
    float Radius = 0, Border = 0, Opacity = 1, Size = 14;
    std::wstring Font = L"Segoe UI";
    DWRITE_FONT_WEIGHT Weight = DWRITE_FONT_WEIGHT_NORMAL;
    DWRITE_TEXT_ALIGNMENT Horizontal = DWRITE_TEXT_ALIGNMENT_LEADING;
    DWRITE_PARAGRAPH_ALIGNMENT Vertical = DWRITE_PARAGRAPH_ALIGNMENT_CENTER;
    bool Wrap = false;
    void Parse(std::string_view Text, Kind Type);
};
struct PixelBudget {
    size_t Bytes = 0, Entries = 0;
};
struct Image {
    LuiImageSource* Source = nullptr;
    std::shared_ptr<const std::vector<BYTE>> Encoded;
    std::shared_ptr<PixelBudget> Budget;
    std::vector<BYTE> Decoded;
    unsigned Width = 0, Height = 0;
    ComPtr<ID2D1Bitmap> Bitmap;
    Image() = default;
    Image(const Image&) = delete;
    Image& operator=(const Image&) = delete;
    ~Image() {
        if (Budget) { Budget->Bytes-=size_t(Width)*Height*4; --Budget->Entries; }
        if (Source) Lui_ReleaseImageSourceV1(Source);
    }
    bool Admit(const std::shared_ptr<PixelBudget>& Pool, unsigned W, unsigned H) {
        // A device retry uses the same logical pixels and reservation.
        if (Budget) return W==Width && H==Height;
        const size_t Bytes=size_t(W)*H*4;
        if (Bytes>16*1024*1024 || Pool->Entries>=2048 || Pool->Bytes+Bytes>32*1024*1024) return false;
        Budget=Pool;
        Pool->Bytes+=Bytes;
        ++Pool->Entries;
        Width=W;
        Height=H;
        return true;
    }
};

struct Node {
    Kind Type;
    int Parent = 0, Owner = 0, Rank = -1;
    bool Enabled = true, Visible = true, Eligible = false;
    float Opacity = 1;
    Style Look;
    std::wstring Text, Label, Description, Placeholder;
    ComPtr<IDWriteTextLayout> Layout;
    int Selection = 0, Length = 0, Limit = 65534;
    bool Multiline = false, Secret = false, Checked = false;
    double Minimum = 0, Maximum = 100, Value = 0;
    std::shared_ptr<Image> Picture;
    uint64_t Token = 0, Version = 1;
    std::array<int,4> Region{};
    Rect Box{}, Cut{};
    explicit Node(Kind Type) : Type(Type) {}
    bool Focusable() const {return Type == Kind::Button || Type == Kind::Edit || Type == Kind::CheckBox || Type == Kind::Slider;}
};

struct Surface {
    LuiDirect2D& Host;
    int Id;
    HWND Handle = nullptr;
    float Scale = 1;
    bool Geometry = true, Resize = true, Retired = false, CloseQueued = false, ShowPending = false;
    bool ActivateOnShow = true, RetryPaint = false;
    std::vector<Entry> Order;
    ComPtr<IUnknown> Accessibility;
    int Hovered = 0, Focused = 0, Capture = 0;
    std::vector<int> HoverPath;
    uint64_t HoverGeneration = 0;
    unsigned Buttons = 0;
    bool Tracking = false, Keyboard = false, Space = false;
    HWND Edit = nullptr;
    int Editing = 0;
    HBRUSH EditBackground = nullptr;
    HFONT EditFont = nullptr;
    std::wstring EditFamily;
    int EditHeight = 0, EditWeight = 0;
    COLORREF EditColor = 0;
    bool Applying = false, Composing = false;
    Surface(LuiDirect2D& Host, int Id) : Host(Host), Id(Id) {}
    ~Surface();
    void Invalidate(Node* Target = nullptr);
    bool Sync();
    LRESULT Message(UINT Message, WPARAM W, LPARAM L);
    void Mouse(UINT Msg, WPARAM W, LPARAM L);
    void Hover(int Target);
    void Cancel();
    void Focus(int Target, bool ByKeyboard);
    bool Key(UINT Msg, WPARAM W, LPARAM L);
    void Tab(bool Reverse);
    void StartEdit(int Target);
    void PlaceEdit();
    void ApplyEdit(bool RefreshStyle = false);
    void ReadEdit();
    void EndEdit();
    void Retire();
    LRESULT AccessibilityObject(WPARAM W, LPARAM L);
    void NotifyFocus(int Target);
    void StopAccessibility();
    static LRESULT CALLBACK EditProc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
};

struct Canvas {
    std::shared_ptr<PixelBudget> Pixels=std::make_shared<PixelBudget>();
    ComPtr<ID2D1Factory> Factory;
    ComPtr<IDWriteFactory> Write;
    ComPtr<IWICImagingFactory> Wic;
    ComPtr<ID2D1DCRenderTarget> Target;
    ComPtr<ID2D1SolidColorBrush> Brush;
    Canvas();
    void EnsureTarget();
    void Reset(LuiDirect2D&);
    bool Decode(Image&);
    ID2D1Bitmap* Upload(Image&);
    ID2D1Brush* Ink(Color, float Alpha = 1);
    void Label(Node&, Rect, Color);
    void PaintNode(Surface&, Node&, int Id);
    bool Paint(Surface&, HDC, RECT);
};
}

struct LuiDirect2D {
    LuiRuntime* Runtime;
    LuiDirect2DServices Services{};
    HWND WakeWindow = nullptr;
    Direct::Canvas Graphics;
    std::unordered_map<int, std::unique_ptr<Direct::Node>> Nodes;
    std::unordered_map<int, std::shared_ptr<Direct::Surface>> Windows;
    std::unordered_map<uint64_t, std::weak_ptr<Direct::Image>> Images;
    struct Asset {
        std::shared_ptr<const std::vector<BYTE>> Encoded;
        std::weak_ptr<Direct::Image> Active;
    };
    std::unordered_map<std::string, Asset> Assets;
    size_t NewImages = 0;
    std::unordered_map<uint64_t, int> Pending;
    uint64_t AssetBytes = 0;
    bool Running = false, Failed = false, Wake = false, Started = false;
    ULONGLONG LastInput = 0, LastTheme = 0;
    int Theme = -1;
    explicit LuiDirect2D(LuiRuntime* Runtime) : Runtime(Runtime) {}
    ~LuiDirect2D();
    void Initialize();
    int Run();
    void UpdateTheme();
    Direct::Node* Find(int Id) {
        auto It = Nodes.find(Id);
        return It != Nodes.end() ? It->second.get() : nullptr;
    }
    std::shared_ptr<Direct::Surface> Window(int Id) {
        auto It = Windows.find(Id);
        return It != Windows.end() ? It->second : nullptr;
    }
    int Notify(Direct::Surface& Window, LuiSurfaceEvent Event, const char* Value = "");
    void Invalidate(Direct::Node& N, bool Geometry = false);
    int Create(int Id, std::string_view Name);
    int Property(int Id, std::string_view Name, const char* Value);
    int Arrange(int Id, double X, double Y, double Width, double Height, bool ResizeWindow);
    int Present(int Id, int Flags, double X, double Y, double Width, double Height, int Rank, bool Input);
    int Destroy(int Id);
    int Image(int Id, uint64_t Token, std::shared_ptr<Direct::Image> Asset);
    void CancelImage(uint64_t Token);
    void Signal() { Wake = true; LastInput = GetTickCount64(); }
};
