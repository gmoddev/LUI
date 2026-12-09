cmake_minimum_required(VERSION 3.24)
project(LUI VERSION 0.0.1 LANGUAGES C CXX)
include(cmake/Dependencies.cmake)
include(cmake/Sources.cmake)
option(LUI_BUILD_GTK4 "Build the Linux GTK4 host and native qualification tests" OFF)
option(LUI_BUILD_RUST_PROOF "Build the independent native ABI v2 Rust qualification fixture" OFF)
option(LUI_BUILD_WINUI_PRESENTER "Build the private WinUI frame presenter (requires generated SDK projection)" OFF)
set(LUI_WINUI_PROJECTION_DIR "" CACHE PATH "Generated C++/WinRT projection for the restored WinUI package")
set(LUI_WINUI_INCLUDE_DIR "" CACHE PATH "Restored WinUI native interop headers")
option(LUI_BUILD_MOBILE_FEASIBILITY "Build the isolated Foundation 8A mobile host" OFF)
if(LUI_BUILD_MOBILE_FEASIBILITY)
    set_property(GLOBAL PROPERTY JOB_POOLS LuiMobileCompile=2)
    set(CMAKE_JOB_POOL_COMPILE LuiMobileCompile)
    set(CMAKE_JOB_POOL_LINK LuiMobileCompile)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_WINDOWS_EXPORT_ALL_SYMBOLS OFF)
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
if(EMSCRIPTEN)
    add_compile_options(-fexceptions)
    # Optimize the shared runtime and Luau together for the qualified browser
    # build. Debug remains available for diagnosis; native profiles are unchanged.
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)
endif()

if(DEFINED LUAU_SOURCE_DIR)
    add_subdirectory("${LUAU_SOURCE_DIR}" "${CMAKE_BINARY_DIR}/luau")
    set(LUI_LUAU_LICENSE "${LUAU_SOURCE_DIR}/LICENSE.txt")
else()
    include(FetchContent)
    FetchContent_Declare(Luau
        GIT_REPOSITORY https://github.com/luau-lang/luau.git
        GIT_TAG ${LuiLuauRevision}
        GIT_SHALLOW FALSE)
    FetchContent_MakeAvailable(Luau)
    set(LUI_LUAU_LICENSE "${luau_SOURCE_DIR}/LICENSE.txt")
endif()
include(cmake/CompilerQualification.cmake)

if(EMSCRIPTEN)
    include(cmake/Browser.cmake)
    return()
endif()

if(LUI_BUILD_MOBILE_FEASIBILITY)
    include(cmake/Mobile.cmake)
    return()
endif()

include(FetchContent)
FetchContent_Declare(Asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG ${LuiAsioRevision}
    GIT_SHALLOW FALSE)
FetchContent_MakeAvailable(Asio)

include(cmake/OpenSsl.cmake)

option(LUI_BUILD_IDENTITY_FOUNDATION "Build Development host-only session/handle foundation and focused tests" OFF)
if(LUI_BUILD_IDENTITY_FOUNDATION)
    enable_testing()
    add_subdirectory(native/security)
endif()

add_library(LuiReflection STATIC runtime/reflection/Schema.cpp)
target_include_directories(LuiReflection PUBLIC runtime/reflection)
add_library(LuiProject STATIC ${LuiProjectSources} runtime/project/Files.cpp runtime/project/HashOpenSsl.cpp runtime/project/Package.cpp)
target_include_directories(LuiProject PUBLIC runtime/project)
target_link_libraries(LuiProject PRIVATE nlohmann_json::nlohmann_json Luau.Compiler PUBLIC LuiOpenSsl LuiReflection)
target_compile_definitions(LuiProject PRIVATE LUI_PROJECT_LUAU_REVISION="${LuiLuauRevision}")

add_library(LuiTls STATIC runtime/network/tls/Provider.cpp)
target_include_directories(LuiTls PRIVATE "${asio_SOURCE_DIR}/asio/include")
target_compile_definitions(LuiTls PUBLIC ASIO_STANDALONE)
target_link_libraries(LuiTls PUBLIC LuiOpenSsl)
if(WIN32)
    target_compile_definitions(LuiTls PRIVATE _WIN32_WINNT=0x0A00)
endif()

add_library(LuiRuntime SHARED ${LuiRuntimeSources} ${LuiDesktopSources})
target_include_directories(LuiRuntime PUBLIC native/abi)
target_include_directories(LuiRuntime PRIVATE "${asio_SOURCE_DIR}/asio/include")
target_compile_definitions(LuiRuntime PRIVATE ASIO_STANDALONE)
target_link_libraries(LuiRuntime PRIVATE Luau.Compiler Luau.VM LuiTls LuiProject nlohmann_json::nlohmann_json)
if(WIN32)
    target_compile_definitions(LuiRuntime PRIVATE _WIN32_WINNT=0x0A00)
    target_link_libraries(LuiRuntime PRIVATE ws2_32 mswsock shell32 user32)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(LuiRuntime PRIVATE Threads::Threads)
endif()
target_compile_definitions(LuiRuntime PRIVATE LUI_BUILD)
target_sources(LuiRuntime PRIVATE runtime/presentation/Frames.cpp)
if(WIN32)
    add_library(LuiWinUIFrames SHARED backends/winui3/FrameBitmap.cpp backends/winui3/FrameGpu.cpp)
    target_link_libraries(LuiWinUIFrames PRIVATE LuiRuntime windowscodecs runtimeobject ole32 d3d12 d3d11 dxgi)
    if(LUI_BUILD_WINUI_PRESENTER)
        if(NOT EXISTS "${LUI_WINUI_PROJECTION_DIR}/winrt/Microsoft.UI.Xaml.Controls.h" OR NOT EXISTS "${LUI_WINUI_INCLUDE_DIR}/microsoft.ui.xaml.media.dxinterop.h")
            message(FATAL_ERROR "Run scripts/Generate-WinUIFrameProjection.ps1 and pass its projection/include paths")
        endif()
        target_sources(LuiWinUIFrames PRIVATE backends/winui3/FrameXaml.cpp)
        target_include_directories(LuiWinUIFrames PRIVATE "${LUI_WINUI_PROJECTION_DIR}" "${LUI_WINUI_INCLUDE_DIR}" "C:/Program Files (x86)/Windows Kits/10/Include/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/cppwinrt")
        target_compile_definitions(LuiWinUIFrames PRIVATE LUI_WINUI_PRESENTER=1
            $<$<CONFIG:Release>:WINRT_NO_SOURCE_LOCATION>)
        # C++/WinRT selects standard <coroutine> in C++20; newer MSVC rejects
        # its C++17 fallback to the deprecated <experimental/coroutine> header.
        set_target_properties(LuiWinUIFrames PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
        target_compile_options(LuiWinUIFrames PRIVATE /bigobj)
    endif()
    add_executable(LuiWinUIFrameBitmapTests tests/winui/FrameBitmap.cpp)
    target_link_libraries(LuiWinUIFrameBitmapTests PRIVATE LuiWinUIFrames LuiRuntime windowscodecs runtimeobject ole32)
    add_executable(LuiWinUIFrameGpuTests tests/winui/FrameGpu.cpp)
    target_link_libraries(LuiWinUIFrameGpuTests PRIVATE LuiWinUIFrames LuiRuntime d3d12 d3d11 dxgi)
    if(LUI_BUILD_WINUI_PRESENTER)
        target_compile_definitions(LuiWinUIFrameGpuTests PRIVATE LUI_WINUI_PRESENTER=1)
    endif()
endif()

add_executable(LuiFrameSurfaceTests tests/presentation/Frames.cpp)
target_link_libraries(LuiFrameSurfaceTests PRIVATE LuiRuntime)
if(WIN32)
    target_link_libraries(LuiFrameSurfaceTests PRIVATE psapi)
    add_dependencies(LuiFrameSurfaceTests LuiWinUIFrames)
endif()
add_custom_command(TARGET LuiRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LuiRuntime>/THIRD-PARTY-LICENSES"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/third_party/licenses/Json.txt"
        "$<TARGET_FILE_DIR:LuiRuntime>/THIRD-PARTY-LICENSES/Json.txt"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/third_party/licenses/OpenSSL.txt"
        "$<TARGET_FILE_DIR:LuiRuntime>/THIRD-PARTY-LICENSES/OpenSSL.txt")
if(UNIX AND NOT APPLE)
    target_link_libraries(LuiRuntime PRIVATE dl)
endif()

add_library(LuiHttp STATIC runtime/network/http/Parser.cpp runtime/network/http/Serializer.cpp)
target_include_directories(LuiHttp PUBLIC runtime/network/http PRIVATE "${asio_SOURCE_DIR}/asio/include")
target_compile_definitions(LuiHttp PRIVATE ASIO_STANDALONE)
if(WIN32)
    target_compile_definitions(LuiHttp PRIVATE _WIN32_WINNT=0x0A00)
    target_link_libraries(LuiHttp PRIVATE ws2_32)
endif()
target_link_libraries(LuiRuntime PRIVATE LuiHttp)

# Bounded RFC6455 framing reuses the existing transport, TLS and owner scheduler.
add_library(LuiWebSocket STATIC runtime/network/websocket/Protocol.cpp)
target_include_directories(LuiWebSocket PUBLIC runtime/network/websocket)
target_link_libraries(LuiWebSocket PUBLIC LuiHttp LuiOpenSsl)
target_link_libraries(LuiRuntime PRIVATE LuiWebSocket)

include(cmake/NativeTests.cmake)
add_dependencies(LuiNativeQualification LuiFrameSurfaceTests LuiOwnerWakeTests LuiWindowLifecycleTests)
if(WIN32)
    add_dependencies(LuiNativeQualification LuiWinUIFrames LuiWinUIFrameBitmapTests
        LuiWinUIFrameGpuTests LuiWinUIText LuiTemporaryTextTests)
endif()
if(LUI_BUILD_GTK4)
    add_subdirectory(backends/gtk4)
endif()
