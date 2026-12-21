#pragma once
#include "../../runtime/platform/DesktopWindows.h"
#include <memory>

namespace Lui::Gtk {
std::unique_ptr<Desktop::DesktopWindows> GetDesktopInventory(LuiRuntime* Runtime, bool Granted);
}
