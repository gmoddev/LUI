cmake_minimum_required(VERSION 3.24)
project(LuiDecoderValidation LANGUAGES CXX C)

# Use a second VM to check every allocation and stack relocation. Keep its
# expensive diagnostic flags out of the runtime used to measure performance.
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "[Discord:Decoder] Requires the Windows x64 release libraries")
endif()
set(LUAU_SOURCE_DIR "" CACHE PATH "Source of the matching pinned Luau VM")
set(LUI_SOURCE "" CACHE PATH "Matching LUI source tree")
set(LUI_BUILD "" CACHE PATH "Accelerated Release build directory")
if(CMAKE_BINARY_DIR STREQUAL LUI_BUILD)
    message(FATAL_ERROR "[Discord:Decoder] Use a separate build directory")
endif()
set(LUAU_BUILD_CLI OFF CACHE BOOL "")
set(LUAU_BUILD_TESTS OFF CACHE BOOL "")
set(CMAKE_CXX_STANDARD 17)
add_compile_definitions(LUAU_ENABLE_ASSERT HARDSTACKTESTS=1 HARDMEMTESTS=2)
add_subdirectory("${LUAU_SOURCE_DIR}" luau EXCLUDE_FROM_ALL)
add_executable(ReaderChecks Check.cpp "${LUI_SOURCE}/runtime/network/websocket/Json.cpp")
target_include_directories(ReaderChecks PRIVATE "${LUI_SOURCE}/runtime/internal")
target_link_libraries(ReaderChecks PRIVATE Luau.VM Luau.VM.Internals
    "${LUI_BUILD}/Release/LuiWebSocket.lib" "${LUI_BUILD}/Release/LuiHttp.lib"
    "${LUI_BUILD}/_deps/lui-openssl-asm/install/lib/libcrypto.lib"
    ws2_32 bcrypt crypt32 advapi32 user32 gdi32)
