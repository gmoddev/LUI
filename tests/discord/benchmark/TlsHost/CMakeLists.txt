cmake_minimum_required(VERSION 3.24)
project(LuiTlsBenchmarkHost LANGUAGES CXX)

# Standalone loopback fixture. Reuse the release DLL as-is. Never add this
# target to the product or change the system trust store to run a benchmark.
if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "[Discord:Benchmark] Requires the Windows x64 release build")
endif()
set(LUI_SOURCE "" CACHE PATH "Matching LUI source tree")
set(LUI_BUILD "" CACHE PATH "Existing LUI build directory")
set(JSON_SOURCE "" CACHE PATH "Pinned nlohmann/json source directory")
set(Headless "${LUI_SOURCE}/tools/headless")
set(Release "${LUI_BUILD}/Release")
foreach(File "${Release}/LuiRuntime.dll" "${Release}/LuiRuntime.lib" "${JSON_SOURCE}/include/nlohmann/json.hpp")
    if(NOT EXISTS "${File}")
        message(FATAL_ERROR "[Discord:Benchmark] Missing ${File}")
    endif()
endforeach()
if(CMAKE_BINARY_DIR STREQUAL LUI_BUILD)
    message(FATAL_ERROR "[Discord:Benchmark] Use a separate build directory")
endif()

# Generate an isolated copy of the CLI with one extra call before network
# admission. Timing, project policy, wake handling and pumping are unchanged.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${Headless}/Main.cpp")
file(READ "${Headless}/Main.cpp" Main)
# An include directory containing Stdio.h shadows the CRT's <stdio.h> on
# case-insensitive filesystems. Change only the generated CLI's local includes.
foreach(Header Stdio ProcessHost Environment StandardProviders)
    string(REPLACE "\"${Header}.h\"" "\"${Headless}/${Header}.h\"" Main "${Main}")
endforeach()
set(Bind "    Lui_SetBackendName(Value.Runtime, \"headless\");")
string(FIND "${Main}" "${Bind}" At)
if(At EQUAL -1)
    message(FATAL_ERROR "[Discord:Benchmark] Check headless startup sequence")
endif()
string(REPLACE "${Bind}" "${Bind}\n    BindTestCertificate(Value.Runtime, Manifest.at(\"NetworkPolicy\").at(\"ClientLoopbackOnly\").get<bool>());" Main "${Main}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/Main.cpp" "#include \"Trust.h\"\n${Main}")

add_executable(LuiTlsBenchmarkHost "${CMAKE_CURRENT_BINARY_DIR}/Main.cpp" "${Headless}/Stdio.cpp"
    "${Headless}/StandardProviders.cpp" "${Headless}/Environment.cpp" "${Headless}/ProcessHost.cpp"
    "${Headless}/ProcessLinux.cpp" "${Headless}/ProcessWindows.cpp")
target_compile_features(LuiTlsBenchmarkHost PRIVATE cxx_std_17)
target_include_directories(LuiTlsBenchmarkHost PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${LUI_SOURCE}/native/abi" "${JSON_SOURCE}/include")
target_link_libraries(LuiTlsBenchmarkHost PRIVATE "${Release}/LuiRuntime.lib" shell32)
add_custom_command(TARGET LuiTlsBenchmarkHost POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
    "${Release}/LuiRuntime.dll" "$<TARGET_FILE_DIR:LuiTlsBenchmarkHost>/LuiRuntime.dll" VERBATIM)
