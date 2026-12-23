# Windows uses a pinned static provider built inside the CMake tree. Linux uses
# its distribution-maintained OpenSSL 3 package and system certificate paths.
add_library(LuiOpenSsl INTERFACE)
if(WIN32)
    if(NOT MSVC OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "[LUI:Tls] Bundled OpenSSL currently requires Windows MSVC x64")
    endif()
    find_program(LuiPerl NAMES perl REQUIRED)
    if(NOT CMAKE_GENERATOR_INSTANCE)
        message(FATAL_ERROR "[LUI:Tls] Bundled OpenSSL requires the Visual Studio CMake generator")
    endif()
    include(ExternalProject)
    # Let the pinned provider dispatch to the CPU's supported implementations.
    # Keep a portable profile for build hosts without a compatible assembler.
    set(LUI_OPENSSL_ASM AUTO CACHE STRING "Windows OpenSSL assembly (AUTO, ON, OFF)")
    set_property(CACHE LUI_OPENSSL_ASM PROPERTY STRINGS AUTO ON OFF)
    if(NOT LUI_OPENSSL_ASM MATCHES "^(AUTO|ON|OFF)$")
        message(FATAL_ERROR "[LUI:Tls] LUI_OPENSSL_ASM must be AUTO, ON or OFF")
    endif()
    set(LuiSslRoot "${CMAKE_BINARY_DIR}/_deps/lui-openssl")
    set(LuiSslAsmFlag no-asm)
    set(LuiSslAsmPath "")
    if(NOT LUI_OPENSSL_ASM STREQUAL "OFF")
        find_program(LuiNasm NAMES nasm)
        if(LuiNasm)
            execute_process(COMMAND "${LuiNasm}" -v OUTPUT_VARIABLE LuiNasmVersion
                RESULT_VARIABLE LuiNasmStatus ERROR_QUIET TIMEOUT 5)
            # Match the VC-WIN64A requirement in OpenSSL's 10-main.conf.
            if(LuiNasmStatus EQUAL 0 AND LuiNasmVersion MATCHES "NASM version ([0-9]+[.][0-9]+)")
                if(CMAKE_MATCH_1 VERSION_GREATER_EQUAL "2.09")
                    get_filename_component(LuiNasmDir "${LuiNasm}" DIRECTORY)
                    file(TO_NATIVE_PATH "${LuiNasmDir}" LuiNasmDir)
                    set(LuiSslAsmPath "set \"PATH=${LuiNasmDir};%PATH%\"\r\n")
                    set(LuiSslAsmFlag enable-asm)
                    string(APPEND LuiSslRoot "-asm")
                endif()
            endif()
        endif()
        if(LUI_OPENSSL_ASM STREQUAL "ON" AND LuiSslAsmFlag STREQUAL "no-asm")
            message(FATAL_ERROR "[LUI:Tls] LUI_OPENSSL_ASM=ON requires NASM 2.09 or newer")
        endif()
    endif()
    message(STATUS "[LUI:Tls] OpenSSL ${LuiOpenSslVersion} ${LuiSslAsmFlag}")
    file(MAKE_DIRECTORY "${LuiSslRoot}/install/include")
    # OpenSSL's static C libraries use /Zl and do not bind a CRT. Consumers use
    # their own configured CRT. This cache is shared by Debug/Release consumers.
    # Keep the logical prefix and source diagnostics independent of the build
    # machine. Override only the install destination when staging development files.
    file(GENERATE OUTPUT "${LuiSslRoot}/Configure.cmd" CONTENT "@echo off\r\ncall \"${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build/vcvars64.bat\" >nul\r\nif errorlevel 1 exit /b 1\r\n${LuiSslAsmPath}\"${LuiPerl}\" Configure VC-WIN64A no-shared no-module ${LuiSslAsmFlag} no-tests no-docs no-comp no-legacy no-filenames --prefix=\"C:/Program Files/Common Files/SSL\" --libdir=lib\r\nexit /b %errorlevel%\r\n")
    file(GENERATE OUTPUT "${LuiSslRoot}/Build.cmd" CONTENT "@echo off\r\ncall \"${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build/vcvars64.bat\" >nul\r\nif errorlevel 1 exit /b 1\r\n${LuiSslAsmPath}nmake /nologo build_libs\r\nexit /b %errorlevel%\r\n")
    file(GENERATE OUTPUT "${LuiSslRoot}/Install.cmd" CONTENT "@echo off\r\ncall \"${CMAKE_GENERATOR_INSTANCE}/VC/Auxiliary/Build/vcvars64.bat\" >nul\r\nif errorlevel 1 exit /b 1\r\n${LuiSslAsmPath}nmake /nologo install_dev \"INSTALLTOP=${LuiSslRoot}/install\"\r\nexit /b %errorlevel%\r\n")
    ExternalProject_Add(LuiOpenSslBuild
        URL https://github.com/openssl/openssl/releases/download/openssl-${LuiOpenSslVersion}/openssl-${LuiOpenSslVersion}.tar.gz
        URL_HASH SHA256=${LuiOpenSslSha256}
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        PREFIX "${LuiSslRoot}"
        BUILD_IN_SOURCE TRUE
        CONFIGURE_COMMAND cmd /c "${LuiSslRoot}/Configure.cmd"
        BUILD_COMMAND cmd /c "${LuiSslRoot}/Build.cmd"
        INSTALL_COMMAND cmd /c "${LuiSslRoot}/Install.cmd"
        BUILD_BYPRODUCTS "${LuiSslRoot}/install/lib/libssl.lib" "${LuiSslRoot}/install/lib/libcrypto.lib"
        LOG_CONFIGURE TRUE LOG_BUILD TRUE LOG_INSTALL TRUE)
    ExternalProject_Add_StepDependencies(LuiOpenSslBuild configure "${LuiSslRoot}/Configure.cmd")
    ExternalProject_Add_StepDependencies(LuiOpenSslBuild build "${LuiSslRoot}/Build.cmd")
    ExternalProject_Add_StepDependencies(LuiOpenSslBuild install "${LuiSslRoot}/Install.cmd")
    target_include_directories(LuiOpenSsl INTERFACE "${LuiSslRoot}/install/include")
    target_link_libraries(LuiOpenSsl INTERFACE
        "${LuiSslRoot}/install/lib/libssl.lib" "${LuiSslRoot}/install/lib/libcrypto.lib"
        ws2_32 crypt32 bcrypt advapi32 user32 gdi32)
    add_dependencies(LuiOpenSsl LuiOpenSslBuild)
else()
    find_package(OpenSSL 3.0 REQUIRED)
    target_link_libraries(LuiOpenSsl INTERFACE OpenSSL::SSL OpenSSL::Crypto)
endif()
