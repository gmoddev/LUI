# ZIP primitives only: reuse the existing OpenSSL provider, no new compressor.
FetchContent_Declare(LuiMiniz
    URL "${LuiMinizUrl}"
    URL_HASH "SHA256=${LuiMinizSha256}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SOURCE_SUBDIR LuiUnused)
FetchContent_MakeAvailable(LuiMiniz)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/lpac/miniz_export.h" "#pragma once\n#define MINIZ_EXPORT\n")
add_library(LuiZip STATIC "${luiminiz_SOURCE_DIR}/miniz.c" "${luiminiz_SOURCE_DIR}/miniz_zip.c"
    "${luiminiz_SOURCE_DIR}/miniz_tinfl.c" "${luiminiz_SOURCE_DIR}/miniz_tdef.c")
target_include_directories(LuiZip PUBLIC "${luiminiz_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/lpac")
target_compile_definitions(LuiZip PUBLIC MINIZ_NO_ZLIB_APIS MINIZ_NO_STDIO MINIZ_NO_TIME)
target_sources(LuiProject PRIVATE runtime/project/Application.cpp)
target_link_libraries(LuiProject PRIVATE LuiZip)
add_executable(LuiApplicationPackageTests tests/project/ApplicationPackage.cpp)
target_link_libraries(LuiApplicationPackageTests PRIVATE LuiProject LuiRuntime LuiZip nlohmann_json::nlohmann_json)
add_test(NAME LuiApplicationPackageTests COMMAND LuiApplicationPackageTests)
set_tests_properties(LuiApplicationPackageTests PROPERTIES TIMEOUT 60)
add_dependencies(LuiNativeQualification LuiApplicationPackageTests)
add_executable(LuiApplicationBenchmark tests/project/ApplicationBenchmark.cpp)
target_link_libraries(LuiApplicationBenchmark PRIVATE LuiProject LuiRuntime nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(LuiApplicationBenchmark PRIVATE psapi)
endif()
add_test(NAME LuiApplicationNativePackageTests COMMAND LuiApplicationPackageTests --native $<TARGET_FILE:LuiSampleExtension>)
set_tests_properties(LuiApplicationNativePackageTests PROPERTIES TIMEOUT 60)
if(LUI_BUILD_GTK4)
    install(FILES "${luiminiz_SOURCE_DIR}/LICENSE" DESTINATION THIRD-PARTY-LICENSES RENAME Miniz.txt COMPONENT GtkHost)
endif()
add_custom_command(TARGET LuiRuntime POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${luiminiz_SOURCE_DIR}/LICENSE"
        "$<TARGET_FILE_DIR:LuiRuntime>/THIRD-PARTY-LICENSES/Miniz.txt")
add_custom_command(TARGET LuiProjectTool POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${luiminiz_SOURCE_DIR}/LICENSE"
        "$<TARGET_FILE_DIR:LuiProjectTool>/THIRD-PARTY-LICENSES/Miniz.txt")
