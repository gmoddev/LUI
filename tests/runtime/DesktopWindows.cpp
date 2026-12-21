#include "../../runtime/platform/DesktopWindows.h"
#include <cstdio>
#include <memory>
#include <stdexcept>

namespace {

class Inventory final : public Lui::Desktop::DesktopWindows {
public:
    using DesktopWindows::DesktopWindows;

    void Replace(const char* Title, bool Reused = false) {
        Record Window;
        Window.Identity = "same native identity";
        Window.Title = Title;
        Window.CanActivate = true;
        Window.Display = 2;
        Window.CanMaximize = Window.CanClose = Window.CanArrange = Window.CanMoveDisplay = !Reused;
        Commit("Available", {{42, Window}}, Reused ? std::set<Key>{42} : std::set<Key>{});
    }

    int Actions = 0;
private:
    const char* Perform(Key, const Record&, std::string_view) override {
        ++Actions;
        return "Requested";
    }
    const char* Place(Key Native, const Record&, uint32_t Display, const Region* Area) override {
        if (Native != 42 || Display != 1 || (Area && Area->Left != .5)) return "Unexpected";
        ++Actions;
        return "Requested";
    }
    std::string ReadIcon(Key, const Record&, int Edge) override {
        std::string Pixels(Edge * Edge * 4, '\0');
        Pixels[3] = static_cast<char>(255);
        return Pixels;
    }
};

void Require(bool Condition, const char* Reason) {
    if (!Condition) throw std::runtime_error(Reason);
}

void Check(LuiRuntime* Runtime, const char* Source) {
    if (!Lui_RunScript(Runtime, Source, "DesktopWindowsTest"))
        throw std::runtime_error(Lui_GetLastError(Runtime));
}

}

int main() {
    try {
        auto Runtime = std::unique_ptr<LuiRuntime, decltype(&Lui_Destroy)>(Lui_Create(), Lui_Destroy);
        Require(bool(Runtime), "runtime creation failed");
        LuiCapabilityDeclarationV1 Grants{sizeof(Grants), 1, LUI_CAPABILITY_HOST_SERVICES};
        Require(Lui_DeclareCapabilities(Runtime.get(), &Grants) != 0, "grant failed");
        auto Provider = std::make_unique<Inventory>(Runtime.get(), true);
        Require(Provider->Register(), "registration failed");
        Require(Provider->RegisterIcons(), "optional icon registration failed");
        Require(Provider->RegisterLayout(), "optional placement registration failed");
        Provider->Replace("first title");
        Check(Runtime.get(), R"LUA(
            local Windows = app:GetService("DesktopWindows")
            local function Has(Text, Part) return string.find(Text, Part, 1, true) ~= nil end
            local First = Windows:Read(0)
            assert(Has(First, '"Reset":true') and Has(First, '"Revision":2'))
            assert(Has(First, '"Id":"1"') and Has(First, 'first title'))
            assert(Windows:Request("1", "Activate") == "Requested")
            assert(Windows:Request("1", "Maximize") == "Requested")
            assert(Windows:Request("1", "RestoreDown") == "Unsupported")
            assert(Windows:Request("1", "TileLeft") == "Requested")
            assert(Windows:Request("1", "TileRight") == "Requested")
            assert(Windows:Request("1", "NextDisplay") == "Requested")
            assert(Windows:Request("1", "Close") == "Requested")
            assert(Windows:Request("1", "Terminate") == "Unsupported")
            local Layout = app:GetService("DesktopWindowLayout")
            assert(Has(First, '"Display":2'))
            assert(Layout:Move("1", 1) == "Requested")
            assert(Layout:Tile("1", 1, .5, 0, 1, .5) == "Requested")
            assert(Layout:Move("1", 0) == "InvalidRequest" and Layout:Move("1", 1.5) == "InvalidRequest")
            assert(Layout:Tile("1", 1, -.1, 0, .5, .5) == "InvalidRequest")
            assert(Layout:Tile("1", 1, .5, 0, .5, 1) == "InvalidRequest")
            assert(Layout:Tile("1", 1, .5, 1, 1, 0) == "InvalidRequest")
            local Icon = Windows:Icon("1")
            assert(#Icon == 1024 and string.byte(Icon, 1) == 0 and string.byte(Icon, 4) == 255)
            local Icons = app:GetService("DesktopWindowIcons")
            assert(Icons:Read("1", 16) == Icon)
            assert(#Icons:Read("1", 32) == 4096 and #Icons:Read("1", 48) == 9216)
            assert(Icons:Read("1", -1) == "" and Icons:Read("1", 33) == "" and Icons:Read("1", 4096) == "")
        )LUA");
        Provider->Replace("changed title");
        Check(Runtime.get(), R"LUA(
            local Windows = app:GetService("DesktopWindows")
            local Change = Windows:Read(2)
            assert(string.find(Change, '"Reset":false', 1, true))
            assert(string.find(Change, '"Id":"1"', 1, true))
            assert(string.find(Change, '"Removed":[]', 1, true))
        )LUA");
        Provider->Replace("reused native handle", true);
        Check(Runtime.get(), R"LUA(
            local Windows = app:GetService("DesktopWindows")
            local Change = Windows:Read(3)
            assert(string.find(Change, '"Removed":["1"]', 1, true))
            assert(string.find(Change, '"Id":"2"', 1, true))
            assert(string.find(Windows:Read(2), '"Reset":true', 1, true))
            assert(Windows:Request("1", "Activate") == "Closed")
            assert(Windows:Request("1", "Close") == "Closed")
            assert(Windows:Request("2", "Close") == "Unsupported")
            assert(Windows:Request("2", "Maximize") == "Unsupported")
            assert(Windows:Request("2", "TileLeft") == "Unsupported")
            assert(Windows:Request("2", "NextDisplay") == "Unsupported")
            local Layout = app:GetService("DesktopWindowLayout")
            assert(Layout:Move("1", 1) == "Closed" and Layout:Move("2", 1) == "Unsupported")
            assert(Layout:Tile("2", 2, 0, 0, 1, 1) == "Unsupported")
            assert(Windows:Icon("1") == "")
            assert(app:GetService("DesktopWindowIcons"):Read("1", 32) == "")
            assert(Windows:Request("2", "Activate") == "Requested")
        )LUA");
        Require(Provider->Actions == 9, "stale or unavailable action reached the provider");
        Runtime.reset();
        std::puts("[LUI:DesktopWindowsTest] PASS");
        return 0;
    } catch (const std::exception& Error) {
        std::fprintf(stderr, "[LUI:DesktopWindowsTest] %s\n", Error.what());
        return 1;
    }
}
