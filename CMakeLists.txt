cmake_minimum_required(VERSION 3.15...4.0)

foreach(_cah_pol CMP0069 CMP0077 CMP0091 CMP0092 CMP0126 CMP0135 CMP0141)
    if(POLICY ${_cah_pol})
        cmake_policy(SET ${_cah_pol} NEW)
    endif()
endforeach()
unset(_cah_pol)

string(COMPARE EQUAL "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_SOURCE_DIR}" C_ABSTRACT_HTTP_IS_TOP_LEVEL)

if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Darwin")
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows" OR CMAKE_SYSTEM_NAME STREQUAL "DOS")
        set(CMAKE_OSX_ARCHITECTURES "")
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
        set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
    endif()
    if(C_ABSTRACT_HTTP_IS_TOP_LEVEL
       AND (NOT CMAKE_SYSTEM_NAME OR CMAKE_SYSTEM_NAME STREQUAL "Darwin")
       AND NOT CMAKE_TOOLCHAIN_FILE)
        if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
            set(CMAKE_OSX_DEPLOYMENT_TARGET "10.10" CACHE STRING "Minimum OS X deployment version")
        endif()
        if(NOT CMAKE_OSX_SYSROOT)
            execute_process(
                COMMAND xcrun --show-sdk-path
                OUTPUT_VARIABLE _cah_macos_sdk
                OUTPUT_STRIP_TRAILING_WHITESPACE
                ERROR_QUIET
            )
            if(_cah_macos_sdk AND EXISTS "${_cah_macos_sdk}")
                set(CMAKE_OSX_SYSROOT "${_cah_macos_sdk}" CACHE PATH "macOS SDK sysroot")
            endif()
            unset(_cah_macos_sdk)
        endif()
    endif()
endif()

project(c-abstract-http LANGUAGES C)

if(DEFINED PROJECT_IS_TOP_LEVEL)
    set(C_ABSTRACT_HTTP_IS_TOP_LEVEL "${PROJECT_IS_TOP_LEVEL}")
endif()

if(MSVC AND CMAKE_HOST_UNIX)
    set(CMAKE_INCLUDE_SYSTEM_FLAG_C "-I")
    if(C_ABSTRACT_HTTP_IS_TOP_LEVEL)
        foreach(_cah_lf
            CMAKE_EXE_LINKER_FLAGS
            CMAKE_SHARED_LINKER_FLAGS
            CMAKE_MODULE_LINKER_FLAGS)
            if(NOT "${${_cah_lf}}" MATCHES "/MANIFEST")
                string(APPEND ${_cah_lf} " /MANIFEST:NO")
            endif()
        endforeach()
        unset(_cah_lf)
    endif()
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "DOS" AND NOT DEFINED CMAKE_INSTALL_LIBDIR)
    set(CMAKE_INSTALL_LIBDIR "lib" CACHE PATH "Object code libraries")
endif()

include(GNUInstallDirs)
include(FetchContent)

# ------------------------------------------------------------------------------
# Toolchain & Platform Classification
# ------------------------------------------------------------------------------
set(_CAH_IS_DOS FALSE)
if(CMAKE_SYSTEM_NAME STREQUAL "DOS")
    set(_CAH_IS_DOS TRUE)
endif()

set(_CAH_IS_WATCOM FALSE)
if(WATCOM OR CMAKE_C_COMPILER_ID MATCHES "Watcom")
    set(_CAH_IS_WATCOM TRUE)
endif()

set(_CAH_DOS_16BIT FALSE)
if(_CAH_IS_DOS AND _CAH_IS_WATCOM)
    get_filename_component(_cah_ow_cc "${CMAKE_C_COMPILER}" NAME)
    if(_cah_ow_cc MATCHES "^wcl(\\.exe)?$"
       OR CMAKE_SYSTEM_PROCESSOR STREQUAL "I86"
       OR (DEFINED CMAKE_SIZEOF_VOID_P AND CMAKE_SIZEOF_VOID_P EQUAL 2)
       OR (NOT CMAKE_C_COMPILER MATCHES "wcl386" AND NOT CMAKE_SYSTEM_PROCESSOR STREQUAL "I386"))
        set(_CAH_DOS_16BIT TRUE)
    endif()
    unset(_cah_ow_cc)
endif()

set(_CAH_IS_MSVC_FRONTEND FALSE)
set(_CAH_IS_GNU_FRONTEND FALSE)
if(MSVC AND NOT CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    set(_CAH_IS_MSVC_FRONTEND TRUE)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|AppleClang" OR CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    set(_CAH_IS_GNU_FRONTEND TRUE)
endif()

set(_CAH_IS_APPLE_GNU FALSE)
if(APPLE AND CMAKE_C_COMPILER_ID STREQUAL "GNU")
    set(_CAH_IS_APPLE_GNU TRUE)
endif()

# Strip CLI coverage flags from directory scope when top-level so FetchContent
# subprojects do not inherit gcov instrumentation; re-applied via target_* below.
set(_CAH_CLI_HAD_COVERAGE FALSE)
if(C_ABSTRACT_HTTP_IS_TOP_LEVEL
   AND "${CMAKE_C_FLAGS};${CMAKE_C_FLAGS_DEBUG};${CMAKE_EXE_LINKER_FLAGS};${CMAKE_SHARED_LINKER_FLAGS}"
       MATCHES "(--coverage|-fprofile-arcs|-ftest-coverage)")
    set(_CAH_CLI_HAD_COVERAGE TRUE)
    foreach(_cov_var
        CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE
        CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_C_FLAGS_MINSIZEREL
        CMAKE_EXE_LINKER_FLAGS CMAKE_EXE_LINKER_FLAGS_DEBUG
        CMAKE_SHARED_LINKER_FLAGS CMAKE_SHARED_LINKER_FLAGS_DEBUG)
        if(DEFINED ${_cov_var})
            string(REGEX REPLACE "(--coverage|-fprofile-arcs|-ftest-coverage)" "" ${_cov_var} "${${_cov_var}}")
        endif()
    endforeach()
    unset(_cov_var)
endif()

if(C_ABSTRACT_HTTP_IS_TOP_LEVEL AND _CAH_IS_DOS AND _CAH_IS_WATCOM)
    if(_CAH_DOS_16BIT)
        string(REGEX REPLACE "(^| )-m[smch]( |$)" "\\1-ml\\2" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
        if(NOT CMAKE_C_FLAGS MATCHES "(^| )-m[lh]( |$)")
            string(APPEND CMAKE_C_FLAGS " -ml")
        endif()
    endif()
    string(REPLACE "-d2" "-os -d0" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")
    string(REPLACE "debug all" "" CMAKE_EXE_LINKER_FLAGS_DEBUG "${CMAKE_EXE_LINKER_FLAGS_DEBUG}")
endif()

# ------------------------------------------------------------------------------
# Build Options & Configuration
# ------------------------------------------------------------------------------
option(C_ABSTRACT_HTTP_BUILD_TESTING "Build tests" ${C_ABSTRACT_HTTP_IS_TOP_LEVEL})
option(BUILD_TESTING_${PROJECT_NAME} "Build tests" ${C_ABSTRACT_HTTP_BUILD_TESTING})
if(NOT C_ABSTRACT_HTTP_BUILD_TESTING)
    set(BUILD_TESTING_${PROJECT_NAME} OFF)
endif()
if(BUILD_TESTING_${PROJECT_NAME})
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.valgrind.supp" AND NOT MEMORYCHECK_SUPPRESSIONS_FILE)
        set(MEMORYCHECK_SUPPRESSIONS_FILE "${CMAKE_CURRENT_SOURCE_DIR}/.valgrind.supp" CACHE FILEPATH "Valgrind suppressions file")
    endif()
    include(CTest)
endif()
set(_CAH_SAVED_BUILD_TESTING "${BUILD_TESTING}")

option(BUILD_SHARED_LIBS "Build Shared Library" OFF)
option(C_ABSTRACT_HTTP_HEADER_ONLY "Use header-only STB-style library" OFF)
option(C_ABSTRACT_HTTP_INSTALL "Generate install rules for c-abstract-http" ${C_ABSTRACT_HTTP_IS_TOP_LEVEL})
option(C_ABSTRACT_HTTP_LTO "Enable Link-Time Optimization (LTO)" OFF)

set(C_ABSTRACT_HTTP_CRT_LINKAGE "Shared" CACHE STRING "MSVC CRT Linkage: Static or Shared")
set_property(CACHE C_ABSTRACT_HTTP_CRT_LINKAGE PROPERTY STRINGS "Shared" "Static")

set(C_ABSTRACT_HTTP_CHARSET "Unicode" CACHE STRING "Charset to use: Unicode, ANSI, or MBCS")
set_property(CACHE C_ABSTRACT_HTTP_CHARSET PROPERTY STRINGS "Unicode" "ANSI" "MBCS")

set(C_ABSTRACT_HTTP_THREADING "Multi-threaded" CACHE STRING "Threading: Multi-threaded or Single-threaded")
set_property(CACHE C_ABSTRACT_HTTP_THREADING PROPERTY STRINGS "Multi-threaded" "Single-threaded")

set(C_ABSTRACT_HTTP_MSVC_RTC "" CACHE STRING "MSVC Runtime Checks: RTC1, RTCs, RTCu, OFF, or empty")
set_property(CACHE C_ABSTRACT_HTTP_MSVC_RTC PROPERTY STRINGS "" "RTC1" "RTCs" "RTCu" "OFF")

foreach(_cah_backend
    PICOQUIC MSH3 XQUIC LSQUIC NGHTTP3
    LIBSOUP3 LIBUV LIBEVENT LIBFETCH RAW_SOCKETS WININET)
    option(C_ABSTRACT_HTTP_USE_${_cah_backend} "Enable ${_cah_backend} transport backend" OFF)
endforeach()
unset(_cah_backend)

foreach(_cah_crypto
    MBEDTLS OPENSSL LIBRESSL BORINGSSL WOLFSSL S2N
    BEARSSL SCHANNEL GNUTLS BOTAN COMMONCRYPTO WINCRYPT)
    option(C_ABSTRACT_HTTP_USE_${_cah_crypto} "Enable ${_cah_crypto} cryptography integration" OFF)
endforeach()
unset(_cah_crypto)

option(C_ABSTRACT_HTTP_DOS_WATT32 "Enable Watt-32 BSD socket TCP/IP stack on MS-DOS / FreeDOS" OFF)
set(WATT32_INCLUDE_DIR "" CACHE PATH "Optional Watt-32 include directory")
set(WATT32_LIBRARY "" CACHE FILEPATH "Optional Watt-32 library path")

option(C_ABSTRACT_HTTP_MULTIPLATFORM_INTEGRATION "Enable c-multiplatform integration" ON)
option(C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS "Enable WebSocket support" ON)
option(C_ABSTRACT_HTTP_ENABLE_SSE "Enable Server-Sent Events support" ON)
option(C_ABSTRACT_HTTP_APPLE_USE_NSURLSESSION "Default Apple transport to modern NSURLSession C-bridge" OFF)
option(C_ABSTRACT_HTTP_USE_ASAN "Enable AddressSanitizer" OFF)
option(C_ABSTRACT_HTTP_USE_TSAN "Enable ThreadSanitizer" OFF)
option(C_ABSTRACT_HTTP_ENABLE_COVERAGE "Enable code coverage (gcov)" OFF)
option(C_ABSTRACT_HTTP_ENABLE_FUZZING "Enable fuzzing targets" OFF)
option(TRY_SYS_LIB "Fallback to system packages if vcpkg is not available" ON)

set(C_ABSTRACT_HTTP_WS_MAX_FRAME_SIZE 1048576 CACHE STRING "Max WS frame size")
set(C_ABSTRACT_HTTP_SSE_MAX_LINE_SIZE 32768 CACHE STRING "Max SSE line size")

# Acknowledge optional CI / superproject pass-through variables without mutating user cache
set(_cah_cli_passthrough
    "${CDD_CHARSET}${CDD_CRT_LINKAGE}${CDD_DEPS}${CDD_LTO}${CDD_MSVC_RTC}${CDD_THREADING}"
    "${C_ABSTRACT_HTTP_STATIC_CRT}${C_ABSTRACT_HTTP_SHARED_CRT}"
    "${C_ABSTRACT_HTTP_TESTING}${c_abstract_http_TESTING}"
)
foreach(_cah_fc_var
    FETCHCONTENT_SOURCE_DIR_AUTO-WIN-MSVC
    FETCHCONTENT_SOURCE_DIR_AUTO_WIN_MSVC
    FETCHCONTENT_SOURCE_DIR_C-ABSTRACT-HTTP
    FETCHCONTENT_SOURCE_DIR_C_ABSTRACT_HTTP
    FETCHCONTENT_SOURCE_DIR_C-ORM
    FETCHCONTENT_SOURCE_DIR_C_ORM
    FETCHCONTENT_SOURCE_DIR_C-STR-SPAN
    FETCHCONTENT_SOURCE_DIR_C_STR_SPAN
    FETCHCONTENT_SOURCE_DIR_CDD-C
    FETCHCONTENT_SOURCE_DIR_CDD_C
    FETCHCONTENT_SOURCE_DIR_CFS
    FETCHCONTENT_SOURCE_DIR_C_FS
    FETCHCONTENT_SOURCE_DIR_PARSON)
    if(DEFINED ${_cah_fc_var})
        string(APPEND _cah_cli_passthrough "${${_cah_fc_var}}")
    endif()
endforeach()
unset(_cah_fc_var)
unset(_cah_cli_passthrough)

set(_CAH_EFF_CHARSET "${C_ABSTRACT_HTTP_CHARSET}")
if(DEFINED CDD_CHARSET AND NOT "${CDD_CHARSET}" STREQUAL "")
    set(_CAH_EFF_CHARSET "${CDD_CHARSET}")
endif()

set(_CAH_EFF_THREADING "${C_ABSTRACT_HTTP_THREADING}")
if(DEFINED CDD_THREADING AND NOT "${CDD_THREADING}" STREQUAL "")
    set(_CAH_EFF_THREADING "${CDD_THREADING}")
endif()

set(_CAH_EFF_RTC "${C_ABSTRACT_HTTP_MSVC_RTC}")
if(DEFINED CDD_MSVC_RTC AND NOT "${CDD_MSVC_RTC}" STREQUAL "")
    set(_CAH_EFF_RTC "${CDD_MSVC_RTC}")
endif()

if(_CAH_EFF_THREADING STREQUAL "Single-threaded" OR _CAH_EFF_THREADING STREQUAL "OFF" OR NOT _CAH_EFF_THREADING)
    set(_CAH_IS_SINGLE_THREADED TRUE)
else()
    set(_CAH_IS_SINGLE_THREADED FALSE)
endif()

set(_CAH_MSVC_RUNTIME_LIBRARY "")
set(_CAH_MSVC_DEBUG_FORMAT "")
set(_CAH_DEP_CRT_LINKAGE "Shared")
if(MSVC)
    set(_cah_crt_override "")
    if(DEFINED CDD_CRT_LINKAGE AND NOT "${CDD_CRT_LINKAGE}" STREQUAL "")
        set(_cah_crt_override "${CDD_CRT_LINKAGE}")
    elseif(DEFINED C_ABSTRACT_HTTP_STATIC_CRT AND C_ABSTRACT_HTTP_STATIC_CRT)
        set(_cah_crt_override "Static")
    elseif(DEFINED C_ABSTRACT_HTTP_SHARED_CRT AND NOT C_ABSTRACT_HTTP_SHARED_CRT)
        set(_cah_crt_override "Static")
    elseif(NOT "${C_ABSTRACT_HTTP_CRT_LINKAGE}" STREQUAL "Shared")
        set(_cah_crt_override "${C_ABSTRACT_HTTP_CRT_LINKAGE}")
    endif()

    string(TOUPPER "${_cah_crt_override}" _cah_crt_upper)
    if(_cah_crt_upper STREQUAL "STATIC" OR _cah_crt_upper STREQUAL "MT")
        set(_CAH_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
        set(_CAH_DEP_CRT_LINKAGE "Static")
    elseif(_cah_crt_upper STREQUAL "SHARED" OR _cah_crt_upper STREQUAL "DYNAMIC" OR _cah_crt_upper STREQUAL "MD")
        set(_CAH_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    elseif(DEFINED CMAKE_MSVC_RUNTIME_LIBRARY AND NOT "${CMAKE_MSVC_RUNTIME_LIBRARY}" STREQUAL "")
        set(_CAH_MSVC_RUNTIME_LIBRARY "${CMAKE_MSVC_RUNTIME_LIBRARY}")
        if(NOT CMAKE_MSVC_RUNTIME_LIBRARY MATCHES "DLL")
            set(_CAH_DEP_CRT_LINKAGE "Static")
        endif()
    else()
        set(_CAH_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    endif()
    unset(_cah_crt_override)
    unset(_cah_crt_upper)

    if(DEFINED CMAKE_MSVC_DEBUG_INFORMATION_FORMAT AND NOT "${CMAKE_MSVC_DEBUG_INFORMATION_FORMAT}" STREQUAL "")
        set(_CAH_MSVC_DEBUG_FORMAT "${CMAKE_MSVC_DEBUG_INFORMATION_FORMAT}")
    endif()
endif()

if(MSVC AND BUILD_SHARED_LIBS AND (_CAH_DEP_CRT_LINKAGE STREQUAL "Static" OR _CAH_MSVC_RUNTIME_LIBRARY MATCHES "^MultiThreaded(Debug)?$"))
    message(WARNING "Testing a Shared Library (DLL) with Static CRT (/MT, /MTd) is unsupported due to cross-boundary heap corruption. Disabling tests.")
    set(BUILD_TESTING_${PROJECT_NAME} OFF)
endif()

set(_CAH_RTC_FLAG "")
if(_CAH_IS_MSVC_FRONTEND AND NOT "${_CAH_EFF_RTC}" STREQUAL "" AND NOT "${_CAH_EFF_RTC}" STREQUAL "OFF")
    string(REGEX REPLACE "^/" "" _cah_rtc_clean "${_CAH_EFF_RTC}")
    if(_cah_rtc_clean MATCHES "^[1su]+$")
        set(_cah_rtc_clean "RTC${_cah_rtc_clean}")
    endif()
    set(_CAH_RTC_FLAG "/${_cah_rtc_clean}")
    unset(_cah_rtc_clean)

    if(C_ABSTRACT_HTTP_IS_TOP_LEVEL)
        foreach(_cfg_flag
            CMAKE_C_FLAGS CMAKE_C_FLAGS_DEBUG CMAKE_C_FLAGS_RELEASE
            CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_C_FLAGS_MINSIZEREL)
            if(DEFINED ${_cfg_flag})
                string(REGEX REPLACE "([/-]O(1|2|x|b1|b2)|[/-]GL|[/-]RTC[1suc]+)" "" ${_cfg_flag} "${${_cfg_flag}}")
            endif()
        endforeach()
        unset(_cfg_flag)
    endif()
endif()

set(_CAH_IPO_SUPPORTED FALSE)
set(_CAH_USE_LLD FALSE)
if((C_ABSTRACT_HTTP_LTO OR CMAKE_INTERPROCEDURAL_OPTIMIZATION OR CDD_LTO)
   AND "${_CAH_RTC_FLAG}" STREQUAL ""
   AND NOT C_ABSTRACT_HTTP_HEADER_ONLY
   AND NOT _CAH_IS_APPLE_GNU
   AND NOT _CAH_IS_WATCOM
   AND NOT _CAH_IS_DOS
   AND NOT EMSCRIPTEN)
    if(CMAKE_C_COMPILER_ID MATCHES "Clang" AND NOT APPLE AND NOT MSVC AND NOT WIN32)
        find_program(_CAH_LLD_LINKER NAMES ld.lld lld)
        if(_CAH_LLD_LINKER)
            set(_CAH_USE_LLD TRUE)
        endif()
    endif()
    include(CheckIPOSupported)
    if(_CAH_USE_LLD)
        set(_cah_saved_exe_lf "${CMAKE_EXE_LINKER_FLAGS}")
        set(_cah_saved_sh_lf "${CMAKE_SHARED_LINKER_FLAGS}")
        string(APPEND CMAKE_EXE_LINKER_FLAGS " -fuse-ld=lld")
        string(APPEND CMAKE_SHARED_LINKER_FLAGS " -fuse-ld=lld")
    endif()
    if(MSVC AND CMAKE_HOST_UNIX)
        set(_cah_saved_env_ldflags "$ENV{LDFLAGS}")
        set(ENV{LDFLAGS} "$ENV{LDFLAGS} /MANIFEST:NO")
    endif()
    check_ipo_supported(RESULT _CAH_IPO_SUPPORTED OUTPUT _cah_ipo_err LANGUAGES C)
    if(MSVC AND CMAKE_HOST_UNIX)
        set(ENV{LDFLAGS} "${_cah_saved_env_ldflags}")
        unset(_cah_saved_env_ldflags)
    endif()
    if(_CAH_USE_LLD)
        set(CMAKE_EXE_LINKER_FLAGS "${_cah_saved_exe_lf}")
        set(CMAKE_SHARED_LINKER_FLAGS "${_cah_saved_sh_lf}")
        unset(_cah_saved_exe_lf)
        unset(_cah_saved_sh_lf)
    endif()
    if(NOT _CAH_IPO_SUPPORTED)
        message(WARNING "IPO/LTO requested for c-abstract-http, but not supported: ${_cah_ipo_err}")
    endif()
    unset(_cah_ipo_err)
endif()

set(C_ABSTRACT_HTTP_COVERAGE_ACTIVE FALSE)
if((C_ABSTRACT_HTTP_ENABLE_COVERAGE OR _CAH_CLI_HAD_COVERAGE) AND _CAH_IS_GNU_FRONTEND)
    set(C_ABSTRACT_HTTP_COVERAGE_ACTIVE TRUE)
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/ws_config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/ws_config.h"
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/sse_config.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/sse_config.h"
)

# ------------------------------------------------------------------------------
# Target-Scoped Compiler / Coverage Flag Targets & Target Helper
# ------------------------------------------------------------------------------
add_library(cah_build_flags INTERFACE)

if(_CAH_IS_MSVC_FRONTEND)
    target_compile_options(cah_build_flags INTERFACE
        "/W4"
        "/WX"
        "$<$<VERSION_GREATER_EQUAL:$<C_COMPILER_VERSION>,17.0>:/sdl>"
        "$<$<VERSION_GREATER_EQUAL:$<C_COMPILER_VERSION>,19.10>:/permissive->"
    )
    if(NOT "${_CAH_RTC_FLAG}" STREQUAL "")
        target_compile_options(cah_build_flags INTERFACE "/Od" "${_CAH_RTC_FLAG}")
    endif()
elseif(_CAH_IS_WATCOM)
    target_compile_options(cah_build_flags INTERFACE "-wx" "-we")
    if(_CAH_DOS_16BIT)
        target_compile_options(cah_build_flags INTERFACE "-os" "-d0")
    endif()
elseif(_CAH_IS_GNU_FRONTEND)
    if(NOT "c_std_90" IN_LIST CMAKE_C_COMPILE_FEATURES)
        target_compile_options(cah_build_flags INTERFACE "$<$<COMPILE_LANGUAGE:C>:-ansi>")
    endif()
    target_compile_options(cah_build_flags INTERFACE
        "-Wall" "-Wextra" "-Werror"
        "-Wconversion" "-Wsign-conversion" "-Wshadow" "-Wcast-align"
        "-Wpointer-arith" "-Wvla" "-Wformat=2" "-Wformat-security"
        "-Wdouble-promotion" "-Winit-self"
        "$<$<COMPILE_LANGUAGE:C>:-Wstrict-prototypes;-Wold-style-definition;-Wdeclaration-after-statement;-Wnested-externs>"
    )
    if(NOT _CAH_IS_APPLE_GNU)
        target_compile_options(cah_build_flags INTERFACE "-pedantic" "-Wundef")
    endif()
    if(APPLE)
        target_compile_definitions(cah_build_flags INTERFACE _DARWIN_C_SOURCE)
    elseif(NOT WIN32 AND NOT _CAH_IS_DOS)
        target_compile_definitions(cah_build_flags INTERFACE _DEFAULT_SOURCE _BSD_SOURCE _POSIX_C_SOURCE=200809L)
    endif()
endif()

if(WIN32 OR CYGWIN)
    string(TOUPPER "${_CAH_EFF_CHARSET}" _cah_charset_upper)
    if(_cah_charset_upper STREQUAL "UNICODE")
        target_compile_definitions(cah_build_flags INTERFACE UNICODE _UNICODE)
    elseif(_cah_charset_upper STREQUAL "ANSI" OR _cah_charset_upper STREQUAL "MBCS")
        target_compile_definitions(cah_build_flags INTERFACE _MBCS)
    endif()
    unset(_cah_charset_upper)
endif()

add_library(cah_lib_flags INTERFACE)
target_link_libraries(cah_lib_flags INTERFACE cah_build_flags)

if(NOT C_ABSTRACT_HTTP_HEADER_ONLY AND _CAH_IS_GNU_FRONTEND)
    include(CheckCCompilerFlag)
    include(CMakePushCheckState)
    target_compile_options(cah_lib_flags INTERFACE
        "-Wcast-qual" "-Wswitch-default" "-Wwrite-strings"
        "$<$<COMPILE_LANGUAGE:C>:-Wbad-function-cast;-Wmissing-prototypes;-Wmissing-declarations>"
    )
    cmake_push_check_state()
    set(CMAKE_REQUIRED_FLAGS "-Werror")
    foreach(_cah_flag
        "-Wnull-dereference"
        "-Wshorten-64-to-32"
        "-Wdocumentation"
        "-Wdocumentation-unknown-command"
        "-Wimplicit-int-enum-cast"
        "-Wassign-enum"
        "-Wcomma"
        "-Wcovered-switch-default"
        "-Wunreachable-code"
        "-Wlogical-op"
        "-Wduplicated-cond"
        "-Wduplicated-branches"
        "-Wjump-misses-init"
    )
        string(MAKE_C_IDENTIFIER "CAH_HAS_${_cah_flag}" _cah_flag_var)
        check_c_compiler_flag("${_cah_flag}" ${_cah_flag_var})
        if(${_cah_flag_var})
            target_compile_options(cah_lib_flags INTERFACE "$<$<COMPILE_LANGUAGE:C>:${_cah_flag}>")
        endif()
    endforeach()
    cmake_pop_check_state()
    unset(_cah_flag)
    unset(_cah_flag_var)

    target_compile_definitions(cah_lib_flags INTERFACE
        "$<$<COMPILE_LANGUAGE:C>:inline=__inline__;_Bool=int;__forceinline=__inline__>"
    )
endif()

if(C_ABSTRACT_HTTP_COVERAGE_ACTIVE)
    add_library(cah_coverage_flags INTERFACE)
    target_compile_options(cah_coverage_flags INTERFACE "--coverage")
    target_link_options(cah_coverage_flags INTERFACE "--coverage")
endif()

function(cah_configure_target target_name)
    cmake_parse_arguments(_ARG "IS_LIBRARY;USE_COVERAGE" "" "" ${ARGN})
    if(NOT TARGET "${target_name}")
        return()
    endif()
    get_target_property(_tgt_type "${target_name}" TYPE)
    if(_tgt_type STREQUAL "INTERFACE_LIBRARY")
        return()
    endif()

    if(_ARG_IS_LIBRARY)
        target_link_libraries("${target_name}" PRIVATE "$<BUILD_INTERFACE:cah_lib_flags>")
    else()
        target_link_libraries("${target_name}" PRIVATE "$<BUILD_INTERFACE:cah_build_flags>")
    endif()

    if(_ARG_USE_COVERAGE AND TARGET cah_coverage_flags)
        target_link_libraries("${target_name}" PRIVATE "$<BUILD_INTERFACE:cah_coverage_flags>")
    endif()

    set_property(TARGET "${target_name}" PROPERTY LINKER_LANGUAGE C)
    set_property(TARGET "${target_name}" PROPERTY C_STANDARD 90)
    if(NOT _CAH_IS_WATCOM)
        if(_CAH_IS_APPLE_GNU)
            set_property(TARGET "${target_name}" PROPERTY C_EXTENSIONS ON)
        else()
            set_property(TARGET "${target_name}" PROPERTY C_EXTENSIONS OFF)
        endif()
        if((NOT DEFINED MSVC_VERSION OR MSVC_VERSION GREATER 1900)
           AND "c_std_90" IN_LIST CMAKE_C_COMPILE_FEATURES)
            set_property(TARGET "${target_name}" PROPERTY C_STANDARD_REQUIRED ON)
        endif()
    endif()

    if(_tgt_type MATCHES "^(STATIC_LIBRARY|SHARED_LIBRARY|OBJECT_LIBRARY)$")
        if(NOT WIN32 AND NOT CYGWIN AND NOT MINGW AND NOT _CAH_IS_WATCOM AND NOT _CAH_IS_DOS)
            set_property(TARGET "${target_name}" PROPERTY POSITION_INDEPENDENT_CODE ON)
        endif()
    endif()

    if(MSVC)
        if(NOT "${_CAH_MSVC_RUNTIME_LIBRARY}" STREQUAL "")
            set_property(TARGET "${target_name}" PROPERTY MSVC_RUNTIME_LIBRARY "${_CAH_MSVC_RUNTIME_LIBRARY}")
        endif()
        if(POLICY CMP0141 AND NOT "${_CAH_MSVC_DEBUG_FORMAT}" STREQUAL "")
            set_property(TARGET "${target_name}" PROPERTY MSVC_DEBUG_INFORMATION_FORMAT "${_CAH_MSVC_DEBUG_FORMAT}")
        endif()
    endif()

    set_property(TARGET "${target_name}" PROPERTY INTERPROCEDURAL_OPTIMIZATION ${_CAH_IPO_SUPPORTED})
    if(_CAH_IPO_SUPPORTED AND _CAH_USE_LLD AND _tgt_type MATCHES "^(EXECUTABLE|SHARED_LIBRARY|MODULE_LIBRARY)$")
        target_link_options("${target_name}" PRIVATE "-fuse-ld=lld")
    endif()

    if(_CAH_IS_DOS AND _CAH_IS_WATCOM AND _tgt_type STREQUAL "EXECUTABLE")
        target_link_options("${target_name}" PRIVATE "SHELL:option eliminate")
    endif()

    if(C_ABSTRACT_HTTP_IS_TOP_LEVEL)
        set_target_properties("${target_name}" PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/bin"
            LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib"
            ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/lib"
        )
    endif()
endfunction()

# ------------------------------------------------------------------------------
# Dependency Resolution Helpers
# ------------------------------------------------------------------------------
if(DEFINED FETCHCONTENT_SOURCE_DIR_C_FS AND NOT "${FETCHCONTENT_SOURCE_DIR_C_FS}" STREQUAL ""
   AND (NOT DEFINED FETCHCONTENT_SOURCE_DIR_CFS OR "${FETCHCONTENT_SOURCE_DIR_CFS}" STREQUAL ""))
    set(FETCHCONTENT_SOURCE_DIR_CFS "${FETCHCONTENT_SOURCE_DIR_C_FS}" CACHE PATH "Local cfs source directory" FORCE)
endif()

function(cah_use_local_fetchcontent_if_exists dep_name marker_file)
    if(ARGC GREATER 2)
        set(_dir_name "${ARGV2}")
    else()
        set(_dir_name "${dep_name}")
    endif()
    string(TOUPPER "${dep_name}" _dep_upper)
    set(_var_name "FETCHCONTENT_SOURCE_DIR_${_dep_upper}")
    if(CYGWIN AND DEFINED ${_var_name} AND NOT "${${_var_name}}" STREQUAL "")
        file(TO_CMAKE_PATH "${${_var_name}}" _val)
        if(_val MATCHES "^([a-zA-Z]):/(.*)")
            string(TOLOWER "${CMAKE_MATCH_1}" _drive_letter)
            set(${_var_name} "/cygdrive/${_drive_letter}/${CMAKE_MATCH_2}" CACHE PATH "Local ${dep_name} source directory" FORCE)
        endif()
    endif()
    if(DEFINED ${_var_name} AND NOT "${${_var_name}}" STREQUAL "")
        if(NOT EXISTS "${${_var_name}}/${marker_file}")
            unset(${_var_name} CACHE)
            unset(${_var_name})
        else()
            get_filename_component(_cah_norm_dir "${${_var_name}}" ABSOLUTE)
            if(NOT "${_cah_norm_dir}" STREQUAL "${${_var_name}}")
                set(${_var_name} "${_cah_norm_dir}" CACHE PATH "Local ${dep_name} source directory" FORCE)
            endif()
        endif()
    endif()
    if(NOT DEFINED ${_var_name} OR "${${_var_name}}" STREQUAL "")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../${_dir_name}/${marker_file}")
            get_filename_component(_cah_local_dir "${CMAKE_CURRENT_SOURCE_DIR}/../${_dir_name}" ABSOLUTE)
            set(${_var_name} "${_cah_local_dir}" CACHE PATH "Local ${dep_name} source directory" FORCE)
        elseif(EXISTS "/${_dir_name}/${marker_file}")
            set(${_var_name} "/${_dir_name}" CACHE PATH "Local ${dep_name} source directory" FORCE)
        endif()
    endif()
    if(CYGWIN AND DEFINED CACHE{${_var_name}})
        file(TO_CMAKE_PATH "$CACHE{${_var_name}}" _val)
        if(_val MATCHES "^([a-zA-Z]):/(.*)")
            string(TOLOWER "${CMAKE_MATCH_1}" _drive_letter)
            set(${_var_name} "/cygdrive/${_drive_letter}/${CMAKE_MATCH_2}" CACHE PATH "Local ${dep_name} source directory" FORCE)
        endif()
    endif()
endfunction()

cah_use_local_fetchcontent_if_exists(c89stringutils CMakeLists.txt)
cah_use_local_fetchcontent_if_exists(cfs CMakeLists.txt c-fs)
cah_use_local_fetchcontent_if_exists(greatest greatest.h)

function(c_abstract_http_suppress_target_warnings tgt)
    if(NOT TARGET "${tgt}")
        return()
    endif()
    get_target_property(_tgt_type "${tgt}" TYPE)
    get_target_property(_tgt_imported "${tgt}" IMPORTED)
    get_target_property(_tgt_aliased "${tgt}" ALIASED_TARGET)
    if(_tgt_type STREQUAL "INTERFACE_LIBRARY" OR _tgt_imported OR _tgt_aliased)
        return()
    endif()
    if(_CAH_IS_MSVC_FRONTEND)
        get_target_property(_pkg_opts "${tgt}" COMPILE_OPTIONS)
        if(_pkg_opts)
            string(REGEX REPLACE "[-/]W([0-4]|X)" "" _pkg_opts "${_pkg_opts}")
            string(REGEX REPLACE "\\$<[^>]+:>" "" _pkg_opts "${_pkg_opts}")
            set_target_properties("${tgt}" PROPERTIES COMPILE_OPTIONS "${_pkg_opts}")
        endif()
        target_compile_options("${tgt}" PRIVATE /W0)
    elseif(_CAH_IS_WATCOM)
        target_compile_options("${tgt}" PRIVATE -w0)
    else()
        target_compile_options("${tgt}" PRIVATE -w)
    endif()
endfunction()

function(c_abstract_http_mark_system_includes tgt)
    if(NOT TARGET "${tgt}")
        return()
    endif()
    get_target_property(_tgt_aliased "${tgt}" ALIASED_TARGET)
    if(_tgt_aliased)
        set(tgt "${_tgt_aliased}")
    endif()
    get_target_property(_sys_inc "${tgt}" INTERFACE_INCLUDE_DIRECTORIES)
    if(_sys_inc)
        set_target_properties("${tgt}" PROPERTIES INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${_sys_inc}")
    endif()
endfunction()

function(c_abstract_http_resolve_dependency PkgName FetchRepo FetchTag)
    set(_vcpkg_applicable TRUE)
    if(MINGW OR CYGWIN OR (MSVC AND MSVC_VERSION LESS 1500))
        set(_vcpkg_applicable FALSE)
    endif()

    set(_resolved FALSE)
    string(TOUPPER "${PkgName}" _pkg_upper)
    if(TARGET "${PkgName}" OR TARGET "${PkgName}::${PkgName}" OR ${PkgName}_FOUND OR ${_pkg_upper}_FOUND)
        message(STATUS "${PkgName} already provided by parent")
        set(_resolved TRUE)
    endif()

    if(NOT _resolved
       AND _vcpkg_applicable
       AND NOT "${PkgName}" MATCHES "^(c89stringutils|cfs)$"
       AND DEFINED CMAKE_TOOLCHAIN_FILE
       AND CMAKE_TOOLCHAIN_FILE MATCHES "vcpkg[.]cmake")
        find_package(${PkgName} CONFIG QUIET)
        if(${PkgName}_FOUND)
            message(STATUS "Found ${PkgName} via vcpkg")
            set(_resolved TRUE)
        endif()
    endif()

    if(NOT _resolved
       AND (TRY_SYS_LIB OR "${PkgName}" STREQUAL "CURL")
       AND NOT "${PkgName}" MATCHES "^(c89stringutils|cfs)$")
        find_package(${PkgName} QUIET)
        if(${PkgName}_FOUND OR ${_pkg_upper}_FOUND)
            message(STATUS "Found ${PkgName} via system packages")
            set(_resolved TRUE)
        endif()
    endif()

    if(NOT _resolved AND NOT "${FetchRepo}" STREQUAL "")
        message(STATUS "Fetching ${PkgName} via FetchContent")
        set(BUILD_TESTING OFF)
        set(CMAKE_C_EXTENSIONS ON)
        if(NOT DEFINED CMAKE_POLICY_VERSION_MINIMUM)
            set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
        endif()
        if(MSVC AND NOT "${_CAH_MSVC_RUNTIME_LIBRARY}" STREQUAL "")
            set(CMAKE_MSVC_RUNTIME_LIBRARY "${_CAH_MSVC_RUNTIME_LIBRARY}")
        endif()

        FetchContent_Declare(${PkgName}
            GIT_REPOSITORY ${FetchRepo}
            GIT_TAG ${FetchTag}
        )
        FetchContent_MakeAvailable(${PkgName})
        if(DEFINED CACHE{BUILD_TESTING} AND NOT "${_CAH_SAVED_BUILD_TESTING}" STREQUAL "")
            set(BUILD_TESTING "${_CAH_SAVED_BUILD_TESTING}" CACHE BOOL "Build the testing tree." FORCE)
        endif()

        if(NOT "${PkgName}" STREQUAL "cfs")
            c_abstract_http_suppress_target_warnings(${PkgName})
        endif()
        if("${PkgName}" STREQUAL "CURL" AND TARGET libcurl)
            set_target_properties(libcurl PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)
            c_abstract_http_suppress_target_warnings(libcurl)
            if(NOT MSVC AND NOT _CAH_IS_WATCOM)
                target_compile_definitions(libcurl PRIVATE "inline=__inline__")
            endif()
        endif()
        if(TARGET ${PkgName}_compiler_flags)
            set_target_properties(${PkgName}_compiler_flags PROPERTIES INTERFACE_COMPILE_OPTIONS "")
        endif()
        set(_resolved TRUE)
    endif()

    if(NOT _resolved)
        message(FATAL_ERROR "Failed to resolve dependency '${PkgName}'. Install it via system packages / vcpkg or check network access.")
    endif()
endfunction()

function(c_abstract_http_resolve_core_dependencies)
    set(BUILD_TESTING OFF)
    if(MSVC)
        if(NOT "${_CAH_MSVC_RUNTIME_LIBRARY}" STREQUAL "")
            set(CMAKE_MSVC_RUNTIME_LIBRARY "${_CAH_MSVC_RUNTIME_LIBRARY}")
        endif()
        string(REGEX REPLACE "^/" "" _cah_dep_rtc "${_CAH_RTC_FLAG}")
        set(C89STRINGUTILS_CRT_LINKAGE "${_CAH_DEP_CRT_LINKAGE}" CACHE STRING "" FORCE)
        set(C89STRINGUTILS_MSVC_RTC "${_cah_dep_rtc}" CACHE STRING "" FORCE)
        set(CFS_CRT_LINKAGE "${_CAH_DEP_CRT_LINKAGE}" CACHE STRING "" FORCE)
        set(CFS_MSVC_RTC "${_cah_dep_rtc}" CACHE STRING "" FORCE)
        unset(_cah_dep_rtc)
    endif()

    if(_CAH_DOS_16BIT AND NOT CMAKE_C_FLAGS MATCHES "(^| )-m[smlchf]( |$)")
        string(APPEND CMAKE_C_FLAGS " -ml")
    endif()

    set(C89STRINGUTILS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(C89STRINGUTILS_INSTALL OFF CACHE BOOL "" FORCE)

    set(CFS_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(CFS_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(CFS_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(CFS_INSTALL OFF CACHE BOOL "" FORCE)
    set(CFS_CHARSET "${_CAH_EFF_CHARSET}" CACHE STRING "" FORCE)
    if(_CAH_IS_SINGLE_THREADED OR _CAH_IS_DOS)
        set(CFS_THREADING "Single-threaded" CACHE STRING "" FORCE)
    else()
        set(CFS_THREADING "Multi-threaded" CACHE STRING "" FORCE)
    endif()

    if(NOT _CAH_IS_DOS)
        set(BUILD_SHARED_LIBS OFF)
        set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    endif()

    c_abstract_http_resolve_dependency(c89stringutils https://github.com/offscale/c89stringutils.git master)
    c_abstract_http_resolve_dependency(cfs https://github.com/SamuelMarks/c-fs.git master)

    foreach(_core_dep c89stringutils cfs)
        if(TARGET ${_core_dep})
            if(APPLE)
                get_target_property(_dep_imported ${_core_dep} IMPORTED)
                if(NOT _dep_imported)
                    target_compile_definitions(${_core_dep} PRIVATE _DARWIN_C_SOURCE)
                    if(_CAH_IS_APPLE_GNU)
                        set_property(TARGET ${_core_dep} PROPERTY C_EXTENSIONS ON)
                    endif()
                endif()
                unset(_dep_imported)
            endif()
            if(_CAH_DOS_16BIT)
                get_target_property(_dep_type ${_core_dep} TYPE)
                if(NOT _dep_type STREQUAL "INTERFACE_LIBRARY")
                    target_compile_options(${_core_dep} PRIVATE -ml)
                endif()
                unset(_dep_type)
            endif()
        endif()
    endforeach()
    unset(_core_dep)

    if(TARGET c89stringutils)
        set(_c89_tgt c89stringutils)
    elseif(TARGET c89stringutils::c89stringutils)
        set(_c89_tgt c89stringutils::c89stringutils)
    else()
        set(_c89_tgt "")
    endif()

    if(TARGET cfs)
        set(_cfs_tgt cfs)
    elseif(TARGET cfs::cfs)
        set(_cfs_tgt cfs::cfs)
    else()
        set(_cfs_tgt "")
    endif()

    if(NOT "${_c89_tgt}" STREQUAL "")
        c_abstract_http_mark_system_includes(${_c89_tgt})
    endif()
    if(NOT "${_cfs_tgt}" STREQUAL "")
        c_abstract_http_mark_system_includes(${_cfs_tgt})
    endif()
    set(_CAH_C89SU_TARGET "${_c89_tgt}" PARENT_SCOPE)
    set(_CAH_CFS_TARGET "${_cfs_tgt}" PARENT_SCOPE)
endfunction()

c_abstract_http_resolve_core_dependencies()

function(cah_require_pkgconfig prefix mod_spec out_target)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(${prefix} REQUIRED IMPORTED_TARGET ${mod_spec})
    set(${out_target} "PkgConfig::${prefix}" PARENT_SCOPE)
endfunction()

function(c_abstract_http_resolve_curl)
    set(BUILD_CURL_EXE OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF)
    if(NOT "${_CAH_ACTIVE_CRYPTO_CURL_VAR}" STREQUAL "")
        set(${_CAH_ACTIVE_CRYPTO_CURL_VAR} ON CACHE BOOL "" FORCE)
    else()
        find_package(OpenSSL QUIET)
        if(NOT OPENSSL_FOUND)
            set(CURL_ENABLE_SSL OFF CACHE BOOL "" FORCE)
            set(CURL_USE_OPENSSL OFF CACHE BOOL "" FORCE)
            foreach(_ossl_var OPENSSL_CRYPTO_LIBRARY OPENSSL_SSL_LIBRARY OPENSSL_INCLUDE_DIR)
                set(${_ossl_var} "" CACHE INTERNAL "" FORCE)
            endforeach()
        endif()
    endif()
    c_abstract_http_resolve_dependency(CURL https://github.com/curl/curl.git curl-8_0_1)
endfunction()

# ------------------------------------------------------------------------------
# Collect Core, Cryptography & Transport Target Specification Once (DRY)
# ------------------------------------------------------------------------------
set(_CAH_CORE_SOURCES
    src/http_types.c
    src/http_cookie.c
    src/http_auth.c
    src/http_oauth2_flow.c
    src/http_client.c
    src/http_client_multi.c
    src/http_fs.c
    $<$<BOOL:${C_ABSTRACT_HTTP_MULTIPLATFORM_INTEGRATION}>:src/cmp_integration.c>
    src/event_loop.c
    src/thread_pool.c
    src/c_abstract_http_tls.c
    src/coroutine.c
    src/actor.c
    src/process.c
    src/transport.c
    src/crypto_utils.c
    src/crypto_tls_providers.c
    src/crypto_tls_os.c
    src/crypto_x509_h3.c
    src/http_raw.c
    src/http_raw_wire.c
    src/http_raw_send.c
    src/http_raw_multi.c
    $<$<BOOL:${C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS}>:src/http_ws_parser.c;src/http_ws_upgrade.c;src/http_ws.c>
    $<$<BOOL:${C_ABSTRACT_HTTP_ENABLE_SSE}>:src/http_sse.c>
)
set(_CAH_BACKEND_SOURCES "")
set(_CAH_PUB_DEFS
    $<$<BOOL:${_CAH_IS_SINGLE_THREADED}>:C_ABSTRACT_HTTP_SINGLE_THREADED=1>
    $<$<NOT:$<BOOL:${C_ABSTRACT_HTTP_MULTIPLATFORM_INTEGRATION}>>:C_ABSTRACT_HTTP_NO_MULTIPLATFORM_INTEGRATION=1>
    $<$<BOOL:${C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS}>:C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS>
    $<$<BOOL:${C_ABSTRACT_HTTP_ENABLE_SSE}>:C_ABSTRACT_HTTP_ENABLE_SSE>
)
set(_CAH_PRIV_DEFS "")
set(_CAH_PRIV_INCLUDES
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
)
set(_CAH_PUB_COMPILE_OPTS "")
set(_CAH_PUB_LINK_OPTS "")
set(_CAH_DEP_LIBS "")
set(_CAH_CRYPTO_LIBS "")
set(_CAH_ACTIVE_CRYPTO_CURL_VAR "")

if(NOT "${_CAH_C89SU_TARGET}" STREQUAL "")
    list(APPEND _CAH_DEP_LIBS "${_CAH_C89SU_TARGET}")
endif()
if(NOT "${_CAH_CFS_TARGET}" STREQUAL "")
    list(APPEND _CAH_DEP_LIBS "${_CAH_CFS_TARGET}")
endif()

if(NOT _CAH_IS_SINGLE_THREADED AND NOT _CAH_IS_DOS AND NOT WIN32 AND NOT EMSCRIPTEN)
    find_package(Threads REQUIRED)
    list(APPEND _CAH_DEP_LIBS Threads::Threads)
endif()

if(_CAH_DOS_16BIT)
    list(APPEND _CAH_PUB_COMPILE_OPTS -ml)
    list(APPEND _CAH_PUB_LINK_OPTS -ml)
endif()

if(C_ABSTRACT_HTTP_USE_ASAN AND _CAH_IS_GNU_FRONTEND)
    list(APPEND _CAH_PUB_COMPILE_OPTS -fsanitize=address -fno-omit-frame-pointer)
    list(APPEND _CAH_PUB_LINK_OPTS -fsanitize=address)
endif()

if(C_ABSTRACT_HTTP_USE_TSAN AND _CAH_IS_GNU_FRONTEND)
    list(APPEND _CAH_PUB_COMPILE_OPTS -fsanitize=thread)
    list(APPEND _CAH_PUB_LINK_OPTS -fsanitize=thread)
endif()

# Cryptography Linkage & libcurl SSL Backend Mapping (Table-Driven)
# Entries: OPT_SUFFIX|PKG_NAME|REPO|TAG|CURL_VAR|TARGETS
set(_CAH_CRYPTO_SPECS
    "MBEDTLS|mbedtls|https://github.com/Mbed-TLS/mbedtls.git|v3.4.0|CURL_USE_MBEDTLS|mbedtls,mbedcrypto,mbedx509"
    "OPENSSL|OpenSSL|||CURL_USE_OPENSSL|OpenSSL::SSL,OpenSSL::Crypto"
    "LIBRESSL|LibreSSL|https://github.com/libressl/portable.git|v3.8.0|CURL_USE_OPENSSL|LibreSSL::TLS,LibreSSL::Crypto"
    "BORINGSSL|BoringSSL|https://github.com/google/boringssl.git|master|CURL_USE_OPENSSL|crypto,ssl"
    "WOLFSSL|wolfssl|https://github.com/wolfSSL/wolfssl.git|v5.6.6-stable|CURL_USE_WOLFSSL|wolfssl"
    "S2N|s2n|https://github.com/aws/s2n-tls.git|main||s2n::s2n"
)
set(_cah_crypto_matched FALSE)
foreach(_spec IN LISTS _CAH_CRYPTO_SPECS)
    string(REPLACE "|" ";" _parts "${_spec}")
    list(GET _parts 0 _opt)
    if(C_ABSTRACT_HTTP_USE_${_opt})
        list(GET _parts 1 _pkg)
        list(GET _parts 2 _repo)
        list(GET _parts 3 _tag)
        list(GET _parts 4 _curl_var)
        list(GET _parts 5 _libs_csv)
        if("${_opt}" STREQUAL "WOLFSSL")
            set(WOLFSSL_EXAMPLES OFF CACHE BOOL "" FORCE)
            set(WOLFSSL_CRYPT_TESTS OFF CACHE BOOL "" FORCE)
        endif()
        c_abstract_http_resolve_dependency("${_pkg}" "${_repo}" "${_tag}")
        string(REPLACE "," ";" _libs "${_libs_csv}")
        list(APPEND _CAH_CRYPTO_LIBS ${_libs})
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_${_opt})
        set(_CAH_ACTIVE_CRYPTO_CURL_VAR "${_curl_var}")
        set(_cah_crypto_matched TRUE)
        break()
    endif()
endforeach()
unset(_CAH_CRYPTO_SPECS)
unset(_spec)
unset(_parts)

if(NOT _cah_crypto_matched)
    if(C_ABSTRACT_HTTP_USE_BEARSSL)
        find_package(bearssl QUIET)
        if(TARGET bearssl::bearssl)
            list(APPEND _CAH_CRYPTO_LIBS bearssl::bearssl)
        elseif(TARGET bearssl)
            list(APPEND _CAH_CRYPTO_LIBS bearssl)
        else()
            find_library(_CAH_BEARSSL_LIB NAMES bearssl REQUIRED)
            find_path(_CAH_BEARSSL_INC NAMES bearssl.h REQUIRED)
            list(APPEND _CAH_PRIV_INCLUDES "${_CAH_BEARSSL_INC}")
            list(APPEND _CAH_CRYPTO_LIBS "${_CAH_BEARSSL_LIB}")
        endif()
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_BEARSSL)
        set(_CAH_ACTIVE_CRYPTO_CURL_VAR "CURL_USE_BEARSSL")
    elseif(C_ABSTRACT_HTTP_USE_SCHANNEL AND WIN32)
        list(APPEND _CAH_CRYPTO_LIBS secur32 crypt32 bcrypt)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_SCHANNEL)
        set(_CAH_ACTIVE_CRYPTO_CURL_VAR "CURL_USE_SCHANNEL")
    elseif(C_ABSTRACT_HTTP_USE_GNUTLS)
        cah_require_pkgconfig(GNUTLS gnutls _cah_gnutls_tgt)
        list(APPEND _CAH_CRYPTO_LIBS "${_cah_gnutls_tgt}")
        unset(_cah_gnutls_tgt)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_GNUTLS)
        set(_CAH_ACTIVE_CRYPTO_CURL_VAR "CURL_USE_GNUTLS")
    elseif(C_ABSTRACT_HTTP_USE_BOTAN)
        cah_require_pkgconfig(BOTAN botan-3 _cah_botan_tgt)
        list(APPEND _CAH_CRYPTO_LIBS "${_cah_botan_tgt}")
        unset(_cah_botan_tgt)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_BOTAN)
    elseif(C_ABSTRACT_HTTP_USE_COMMONCRYPTO AND APPLE)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_COMMONCRYPTO)
        set(_CAH_ACTIVE_CRYPTO_CURL_VAR "CURL_USE_SECTRANSP")
    elseif(C_ABSTRACT_HTTP_USE_WINCRYPT AND WIN32)
        list(APPEND _CAH_CRYPTO_LIBS crypt32 bcrypt)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_WINCRYPT)
    endif()
endif()
unset(_cah_crypto_matched)

# Unified Platform & Transport Backend Selection
if(EMSCRIPTEN)
    list(APPEND _CAH_BACKEND_SOURCES src/http_wasm.c)
    list(APPEND _CAH_PUB_LINK_OPTS "SHELL:-s FETCH=1")
elseif(C_ABSTRACT_HTTP_USE_LIBUV)
    list(APPEND _CAH_BACKEND_SOURCES src/http_libuv.c src/http_libuv_codec.c src/http_libuv_multi.c)
    c_abstract_http_resolve_dependency(libuv https://github.com/libuv/libuv.git v1.48.0)
    list(APPEND _CAH_DEP_LIBS uv_a $<$<BOOL:${WIN32}>:psapi;userenv;iphlpapi;ws2_32>)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_LIBUV)
elseif(C_ABSTRACT_HTTP_USE_LIBEVENT)
    list(APPEND _CAH_BACKEND_SOURCES src/http_libevent.c src/http_libevent_multi.c)
    if(C_ABSTRACT_HTTP_USE_OPENSSL OR C_ABSTRACT_HTTP_USE_LIBRESSL OR C_ABSTRACT_HTTP_USE_BORINGSSL)
        set(EVENT__DISABLE_OPENSSL OFF CACHE BOOL "" FORCE)
    else()
        set(EVENT__DISABLE_OPENSSL ON CACHE BOOL "" FORCE)
    endif()
    foreach(_ev_opt TESTS SAMPLES BENCHMARK)
        set(EVENT__DISABLE_${_ev_opt} ON CACHE BOOL "" FORCE)
    endforeach()
    unset(_ev_opt)
    c_abstract_http_resolve_dependency(libevent https://github.com/libevent/libevent.git release-2.1.12-stable)
    if(MSVC AND MSVC_VERSION LESS 1600)
        if(TARGET event)
            get_target_property(_ev_imported event IMPORTED)
            if(NOT _ev_imported)
                target_compile_definitions(event PRIVATE UINT32_MAX=0xffffffff)
            endif()
            unset(_ev_imported)
        endif()
        list(APPEND _CAH_PRIV_DEFS UINT32_MAX=0xffffffff)
    endif()
    list(APPEND _CAH_DEP_LIBS event)
    if(C_ABSTRACT_HTTP_USE_OPENSSL OR C_ABSTRACT_HTTP_USE_LIBRESSL OR C_ABSTRACT_HTTP_USE_BORINGSSL)
        if(TARGET event_openssl)
            list(APPEND _CAH_DEP_LIBS event_openssl)
        elseif(TARGET libevent::openssl)
            list(APPEND _CAH_DEP_LIBS libevent::openssl)
        endif()
    endif()
    list(APPEND _CAH_DEP_LIBS $<$<BOOL:${WIN32}>:ws2_32;advapi32;iphlpapi>)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_LIBEVENT)
elseif(C_ABSTRACT_HTTP_USE_PICOQUIC)
    list(APPEND _CAH_BACKEND_SOURCES src/http_picoquic.c)
    c_abstract_http_resolve_dependency(mbedtls https://github.com/Mbed-TLS/mbedtls.git v3.4.0)
    set(WITH_MBEDTLS ON CACHE BOOL "" FORCE)
    set(PICOQUIC_FETCH_PTLS ON CACHE BOOL "" FORCE)
    c_abstract_http_resolve_dependency(picoquic https://github.com/private-octopus/picoquic.git master)
    FetchContent_GetProperties(picoquic)
    if(picoquic_SOURCE_DIR)
        list(APPEND _CAH_PRIV_INCLUDES
            "$<BUILD_INTERFACE:${picoquic_SOURCE_DIR}/picoquic>"
            "$<BUILD_INTERFACE:${picoquic_SOURCE_DIR}/picoquic-mbedtls>"
        )
    endif()
    list(APPEND _CAH_DEP_LIBS picoquic mbedtls mbedcrypto mbedx509)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_PICOQUIC C_ABSTRACT_HTTP_HAVE_REAL_PICOQUIC)
elseif(C_ABSTRACT_HTTP_USE_MSH3 OR C_ABSTRACT_HTTP_USE_XQUIC OR C_ABSTRACT_HTTP_USE_LSQUIC)
    foreach(_quic_spec
        "MSH3|msh3|https://github.com/nibanks/msh3.git|main"
        "XQUIC|xquic|https://github.com/alibaba/xquic.git|master"
        "LSQUIC|lsquic|https://github.com/litespeedtech/lsquic.git|master")
        string(REPLACE "|" ";" _qparts "${_quic_spec}")
        list(GET _qparts 0 _qopt)
        if(C_ABSTRACT_HTTP_USE_${_qopt})
            list(GET _qparts 1 _qpkg)
            list(GET _qparts 2 _qrepo)
            list(GET _qparts 3 _qtag)
            list(APPEND _CAH_BACKEND_SOURCES "src/http_${_qpkg}.c")
            if("${_qopt}" STREQUAL "LSQUIC")
                list(APPEND _CAH_BACKEND_SOURCES "src/http_lsquic_h3.c")
            endif()
            c_abstract_http_resolve_dependency("${_qpkg}" "${_qrepo}" "${_qtag}")
            list(APPEND _CAH_DEP_LIBS "${_qpkg}")
            list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_${_qopt} C_ABSTRACT_HTTP_HAVE_REAL_${_qopt})
            break()
        endif()
    endforeach()
    unset(_quic_spec)
    unset(_qparts)
elseif(C_ABSTRACT_HTTP_USE_NGHTTP3)
    list(APPEND _CAH_BACKEND_SOURCES src/http_nghttp3.c src/http_nghttp3_udp.c src/http_nghttp3_multi.c)
    c_abstract_http_resolve_dependency(ngtcp2 https://github.com/ngtcp2/ngtcp2.git main)
    c_abstract_http_resolve_dependency(nghttp3 https://github.com/ngtcp2/nghttp3.git main)
    list(APPEND _CAH_DEP_LIBS nghttp3 ngtcp2)
    foreach(_ngc_lib ngtcp2_crypto_quictls ngtcp2_crypto_ossl ngtcp2_crypto_gnutls ngtcp2_crypto_picotls)
        if(TARGET ${_ngc_lib})
            list(APPEND _CAH_DEP_LIBS ${_ngc_lib})
            break()
        else()
            find_library(_CAH_NGC_${_ngc_lib} NAMES ${_ngc_lib})
            if(_CAH_NGC_${_ngc_lib})
                list(APPEND _CAH_DEP_LIBS "${_CAH_NGC_${_ngc_lib}}")
                break()
            endif()
        endif()
    endforeach()
    unset(_ngc_lib)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_NGHTTP3 C_ABSTRACT_HTTP_HAVE_REAL_NGHTTP3)
elseif(C_ABSTRACT_HTTP_USE_LIBSOUP3)
    list(APPEND _CAH_BACKEND_SOURCES src/http_libsoup3.c)
    cah_require_pkgconfig(LIBSOUP3 libsoup-3.0 _cah_soup_tgt)
    list(APPEND _CAH_DEP_LIBS "${_cah_soup_tgt}")
    unset(_cah_soup_tgt)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_LIBSOUP3 C_ABSTRACT_HTTP_HAVE_REAL_LIBSOUP3)
elseif(C_ABSTRACT_HTTP_USE_LIBFETCH)
    list(APPEND _CAH_BACKEND_SOURCES src/http_fetch.c)
    list(APPEND _CAH_DEP_LIBS fetch)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_LIBFETCH C_ABSTRACT_HTTP_HAVE_REAL_FETCH)
elseif(C_ABSTRACT_HTTP_USE_RAW_SOCKETS)
    list(APPEND _CAH_DEP_LIBS $<$<BOOL:${WIN32}>:ws2_32>)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_RAW_SOCKETS)
elseif(WIN32 AND NOT MINGW_TEST_CURL)
    if((MSVC AND MSVC_VERSION LESS 1600) OR C_ABSTRACT_HTTP_USE_WININET)
        list(APPEND _CAH_BACKEND_SOURCES src/win_http_common.c src/http_wininet.c)
        list(APPEND _CAH_DEP_LIBS wininet ws2_32 crypt32 advapi32 shlwapi)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_WININET)
    else()
        list(APPEND _CAH_BACKEND_SOURCES src/win_http_common.c src/http_winhttp.c)
        list(APPEND _CAH_DEP_LIBS winhttp wininet ws2_32 crypt32 advapi32 shlwapi bcrypt)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_WINHTTP)
    endif()
elseif(APPLE AND CMAKE_C_COMPILER_ID MATCHES "Clang|AppleClang")
    list(APPEND _CAH_BACKEND_SOURCES src/http_apple.c src/http_apple_urlsession.c src/http_apple_cfstream.c)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_APPLE)
    if(C_ABSTRACT_HTTP_APPLE_USE_NSURLSESSION)
        list(APPEND _CAH_PRIV_DEFS C_ABSTRACT_HTTP_APPLE_USE_NSURLSESSION=1)
    endif()
    find_library(FOUNDATION_FRAMEWORK Foundation REQUIRED)
    find_library(CFNETWORK_FRAMEWORK CFNetwork REQUIRED)
    list(APPEND _CAH_DEP_LIBS "${FOUNDATION_FRAMEWORK}" "${CFNETWORK_FRAMEWORK}" objc)
    if(C_ABSTRACT_HTTP_COVERAGE_ACTIVE AND NOT C_ABSTRACT_HTTP_HEADER_ONLY)
        find_package(CURL QUIET)
        if(CURL_FOUND)
            list(APPEND _CAH_BACKEND_SOURCES src/http_curl.c)
            list(APPEND _CAH_DEP_LIBS CURL::libcurl)
            list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_HAVE_CURL)
        endif()
    endif()
elseif(_CAH_IS_DOS)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_USE_RAW_SOCKETS)
    if(C_ABSTRACT_HTTP_DOS_WATT32)
        list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_DOS_WATT32=1)
        if(WATT32_INCLUDE_DIR)
            list(APPEND _CAH_PRIV_INCLUDES "${WATT32_INCLUDE_DIR}")
        endif()
        if(WATT32_LIBRARY)
            list(APPEND _CAH_DEP_LIBS "${WATT32_LIBRARY}")
        else()
            list(APPEND _CAH_DEP_LIBS wattcpwf)
        endif()
    endif()
else()
    list(APPEND _CAH_BACKEND_SOURCES src/http_curl.c)
    c_abstract_http_resolve_curl()
    list(APPEND _CAH_DEP_LIBS CURL::libcurl)
    list(APPEND _CAH_PUB_DEFS C_ABSTRACT_HTTP_HAVE_CURL)
endif()

list(APPEND _CAH_DEP_LIBS ${_CAH_CRYPTO_LIBS})

if(WIN32)
    list(APPEND _CAH_DEP_LIBS ws2_32 secur32 crypt32)
elseif(APPLE)
    find_library(SECURITY_FRAMEWORK Security REQUIRED)
    find_library(COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    list(APPEND _CAH_DEP_LIBS "${SECURITY_FRAMEWORK}" "${COREFOUNDATION_FRAMEWORK}")
endif()

# ------------------------------------------------------------------------------
# Unified Library Target Population (INTERFACE / STATIC / SHARED / INSTRUMENTED)
# ------------------------------------------------------------------------------
function(cah_populate_library target_name)
    cmake_parse_arguments(_ARG "INSTRUMENTED;USE_COVERAGE" "" "" ${ARGN})
    get_target_property(_tgt_type "${target_name}" TYPE)

    if(_tgt_type STREQUAL "INTERFACE_LIBRARY")
        set(_pub INTERFACE)
        set(_priv INTERFACE)
        set(_link_scope INTERFACE)
    else()
        set(_pub PUBLIC)
        set(_priv PRIVATE)
        if(_ARG_INSTRUMENTED)
            set(_link_scope PUBLIC)
        else()
            set(_link_scope PRIVATE)
        endif()

        if(_ARG_USE_COVERAGE)
            cah_configure_target("${target_name}" IS_LIBRARY USE_COVERAGE)
        else()
            cah_configure_target("${target_name}" IS_LIBRARY)
        endif()

        target_sources("${target_name}" PRIVATE ${_CAH_CORE_SOURCES} ${_CAH_BACKEND_SOURCES})
    endif()

    target_include_directories("${target_name}" ${_pub}
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
    )
    target_include_directories("${target_name}" ${_priv} ${_CAH_PRIV_INCLUDES})

    if(_CAH_PUB_DEFS)
        target_compile_definitions("${target_name}" ${_pub} ${_CAH_PUB_DEFS})
    endif()
    if(_CAH_PRIV_DEFS)
        target_compile_definitions("${target_name}" ${_priv} ${_CAH_PRIV_DEFS})
    endif()
    if(_CAH_PUB_COMPILE_OPTS)
        target_compile_options("${target_name}" ${_pub} ${_CAH_PUB_COMPILE_OPTS})
    endif()
    if(_CAH_PUB_LINK_OPTS)
        target_link_options("${target_name}" ${_pub} ${_CAH_PUB_LINK_OPTS})
    endif()
    if(_CAH_DEP_LIBS)
        target_link_libraries("${target_name}" ${_link_scope} ${_CAH_DEP_LIBS})
    endif()

    if(_tgt_type STREQUAL "SHARED_LIBRARY")
        target_compile_definitions("${target_name}" PUBLIC C_ABSTRACT_HTTP_BUILD_SHARED=1)
        set_target_properties("${target_name}" PROPERTIES DEFINE_SYMBOL c_abstract_http_EXPORTS)
        if(CMAKE_HOST_WIN32)
            set_target_properties("${target_name}" PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
        endif()
        if(MINGW OR CYGWIN)
            target_link_options("${target_name}" PRIVATE "-Wl,--export-all-symbols")
        endif()
    endif()
endfunction()

set(_CAH_BUILD_INSTRUMENTED FALSE)
if(BUILD_TESTING_${PROJECT_NAME} AND BUILD_TESTING
   AND NOT C_ABSTRACT_HTTP_HEADER_ONLY
   AND NOT (WIN32 AND BUILD_SHARED_LIBS)
   AND NOT _CAH_IS_DOS)
    set(_CAH_BUILD_INSTRUMENTED TRUE)
endif()

if(C_ABSTRACT_HTTP_HEADER_ONLY)
    add_library(c-abstract-http INTERFACE)
    cah_populate_library(c-abstract-http)
else()
    add_library(c-abstract-http)
    if(C_ABSTRACT_HTTP_COVERAGE_ACTIVE AND NOT _CAH_BUILD_INSTRUMENTED)
        cah_populate_library(c-abstract-http USE_COVERAGE)
    else()
        cah_populate_library(c-abstract-http)
    endif()
endif()

if(NOT TARGET c-abstract-http::c-abstract-http)
    add_library(c-abstract-http::c-abstract-http ALIAS c-abstract-http)
endif()

# ------------------------------------------------------------------------------
# Installation Rules
# ------------------------------------------------------------------------------
if(C_ABSTRACT_HTTP_INSTALL)
    install(TARGETS c-abstract-http
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/c_abstract_http"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
endif()

# ------------------------------------------------------------------------------
# Testing & OOM-Instrumented Library Target
# ------------------------------------------------------------------------------
if(BUILD_TESTING_${PROJECT_NAME} AND BUILD_TESTING)
    set(C_ABSTRACT_HTTP_MOCK_DEFS
        C_ABSTRACT_HTTP_TEST_OOM=1
        _ACRTIMP= _CRTIMP= WINSOCK_API_LINKAGE=
        malloc=c_abstract_http_mock_malloc
        calloc=c_abstract_http_mock_calloc
        realloc=c_abstract_http_mock_realloc
        free=c_abstract_http_mock_free
        c_abstract_http_strdup=c_abstract_http_mock_strdup
        fwrite=c_abstract_http_mock_fwrite
        fclose=c_abstract_http_mock_fclose
        socket=c_abstract_http_mock_socket
        bind=c_abstract_http_mock_bind
        listen=c_abstract_http_mock_listen
        accept=c_abstract_http_mock_accept
        recv=c_abstract_http_mock_recv
        getsockname=c_abstract_http_mock_getsockname
        pthread_key_create=c_abstract_http_mock_pthread_key_create
        pthread_mutex_init=c_abstract_http_mock_pthread_mutex_init
        pthread_cond_init=c_abstract_http_mock_pthread_cond_init
        pthread_create=c_abstract_http_mock_pthread_create
        pthread_join=c_abstract_http_mock_pthread_join
        pipe=c_abstract_http_mock_pipe
        fork=c_abstract_http_mock_fork
        waitpid=c_abstract_http_mock_waitpid
        select=c_abstract_http_mock_select
        c_abstract_http_get_time_ms=c_abstract_http_mock_get_time_ms
        pthread_setspecific=c_abstract_http_mock_pthread_setspecific
        pthread_getspecific=c_abstract_http_mock_pthread_getspecific
        $<$<NOT:$<BOOL:${WIN32}>>:execv=c_abstract_http_mock_execv>
    )

    if(_CAH_BUILD_INSTRUMENTED)
        set(_cah_inst_extra_sources
            src/http_picoquic.c
            src/http_msh3.c
            src/http_xquic.c
            src/http_lsquic.c
            src/http_lsquic_h3.c
            src/http_nghttp3.c
            src/http_nghttp3_udp.c
            src/http_nghttp3_multi.c
            src/http_fetch.c
            src/http_libsoup3.c
            src/http_libevent.c
            src/http_libevent_multi.c
            src/http_libuv.c
            src/http_libuv_codec.c
            src/http_libuv_multi.c
            src/win_http_common.c
            src/http_winhttp.c
            src/http_wininet.c
            tests/mock_alloc.c
            tests/abstract_http_test_helpers/mock_server.c
        )
        if(NOT EMSCRIPTEN)
            list(APPEND _cah_inst_extra_sources src/http_wasm.c)
        endif()
        if(_CAH_BACKEND_SOURCES)
            list(REMOVE_ITEM _cah_inst_extra_sources ${_CAH_BACKEND_SOURCES})
        endif()

        add_library(c-abstract-http-instrumented STATIC)
        cah_populate_library(c-abstract-http-instrumented INSTRUMENTED USE_COVERAGE)
        target_sources(c-abstract-http-instrumented PRIVATE ${_cah_inst_extra_sources})
        target_include_directories(c-abstract-http-instrumented PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
        target_compile_definitions(c-abstract-http-instrumented PRIVATE ${C_ABSTRACT_HTTP_MOCK_DEFS})
        unset(_cah_inst_extra_sources)
    endif()

    add_subdirectory(tests)
endif()
