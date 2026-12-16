if(DEFINED FETCHCONTENT_SOURCE_DIR_GREATEST AND EXISTS "${FETCHCONTENT_SOURCE_DIR_GREATEST}/greatest.h")
    set(greatest_SOURCE_DIR "${FETCHCONTENT_SOURCE_DIR_GREATEST}")
else()
    set(_cah_greatest_subdir_arg "")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.18")
        set(_cah_greatest_subdir_arg SOURCE_SUBDIR _cah_header_only_greatest)
    endif()
    FetchContent_Declare(
        greatest
        GIT_REPOSITORY https://github.com/SamuelMarks/greatest.git
        GIT_TAG master
        ${_cah_greatest_subdir_arg}
    )
    unset(_cah_greatest_subdir_arg)
    FetchContent_MakeAvailable(greatest)
endif()

add_library(cah_greatest INTERFACE)
target_include_directories(cah_greatest SYSTEM INTERFACE "${greatest_SOURCE_DIR}")

set(_CAH_TEST_USE_THREADS FALSE)
if(NOT _CAH_IS_DOS AND NOT WIN32 AND NOT EMSCRIPTEN)
    if(NOT TARGET Threads::Threads)
        find_package(Threads REQUIRED)
    endif()
    set(_CAH_TEST_USE_THREADS TRUE)
endif()

if(EMSCRIPTEN)
    add_custom_target(install_ws ALL
        COMMAND npm install ws
        WORKING_DIRECTORY "${PROJECT_BINARY_DIR}"
    )
endif()

if(TARGET c-abstract-http-instrumented)
    set(_CAH_TEST_LINK_TARGET c-abstract-http-instrumented)
else()
    set(_CAH_TEST_LINK_TARGET c-abstract-http)
endif()

add_library(cah_test_includes INTERFACE)
target_include_directories(cah_test_includes INTERFACE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/src"
    "${PROJECT_BINARY_DIR}"
)

add_library(cah_test_deps INTERFACE)
target_link_libraries(cah_test_deps INTERFACE
    cah_test_includes
    ${_CAH_TEST_LINK_TARGET}
    cah_greatest
    $<$<BOOL:${_CAH_C89SU_TARGET}>:${_CAH_C89SU_TARGET}>
    $<$<BOOL:${_CAH_CFS_TARGET}>:${_CAH_CFS_TARGET}>
    $<$<BOOL:${_CAH_TEST_USE_THREADS}>:Threads::Threads>
    $<$<BOOL:${WIN32}>:ws2_32>
)

set(_CAH_DIRECT_TEST_LINK FALSE)
if(C_ABSTRACT_HTTP_HEADER_ONLY OR (WIN32 AND BUILD_SHARED_LIBS) OR _CAH_IS_DOS)
    set(_CAH_DIRECT_TEST_LINK TRUE)
endif()

set(_CAH_HARNESS_SOURCES
    abstract_http_test_helpers/abstract_http_helpers.c
    fuzz_sse.c
    fuzz_ws.c
)
if(_CAH_DIRECT_TEST_LINK)
    set(_CAH_MAIN_TEST_SOURCES main.c mock_alloc.c ${_CAH_HARNESS_SOURCES})
    if(NOT _CAH_IS_DOS)
        list(APPEND _CAH_MAIN_TEST_SOURCES abstract_http_test_helpers/mock_server.c)
    endif()
    set(_CAH_EXTRA_TEST_SOURCES mock_alloc.c)
else()
    set(_CAH_MAIN_TEST_SOURCES main.c ${_CAH_HARNESS_SOURCES})
    set(_CAH_EXTRA_TEST_SOURCES "")
endif()

set(_CAH_DLL_STAGE_CMDS "")
if(WIN32 AND BUILD_SHARED_LIBS AND NOT C_ABSTRACT_HTTP_HEADER_ONLY)
    if(NOT C_ABSTRACT_HTTP_IS_TOP_LEVEL)
        list(APPEND _CAH_DLL_STAGE_CMDS
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                $<TARGET_FILE:c-abstract-http>
                $<TARGET_FILE_DIR:c-abstract-http-test>
        )
    endif()
    foreach(_dep_stage_tgt "${_CAH_C89SU_TARGET}" "${_CAH_CFS_TARGET}")
        if(NOT "${_dep_stage_tgt}" STREQUAL "" AND TARGET "${_dep_stage_tgt}")
            get_target_property(_dep_stage_type "${_dep_stage_tgt}" TYPE)
            if(_dep_stage_type STREQUAL "SHARED_LIBRARY")
                list(APPEND _CAH_DLL_STAGE_CMDS
                    COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        $<TARGET_FILE:${_dep_stage_tgt}>
                        $<TARGET_FILE_DIR:c-abstract-http-test>
                )
            endif()
            unset(_dep_stage_type)
        endif()
    endforeach()
    unset(_dep_stage_tgt)
endif()

function(cah_add_test_executable tgt_name)
    cmake_parse_arguments(_ARG "" "TEST_NAME;TIMEOUT" "SOURCES" ${ARGN})
    add_executable(${tgt_name} ${_ARG_SOURCES})
    cah_configure_target(${tgt_name} USE_COVERAGE)
    target_link_libraries(${tgt_name} PRIVATE cah_test_deps)

    if(_CAH_IS_DOS AND _CAH_IS_WATCOM AND NOT _CAH_DOS_16BIT)
        target_link_options(${tgt_name} PRIVATE "SHELL:option stack=524288")
    endif()

    if(C_ABSTRACT_HTTP_HEADER_ONLY)
        target_compile_definitions(${tgt_name} PRIVATE C_ABSTRACT_HTTP_HEADER_ONLY)
        if(NOT (WIN32 AND BUILD_SHARED_LIBS) AND NOT _CAH_IS_DOS)
            target_compile_definitions(${tgt_name} PRIVATE ${C_ABSTRACT_HTTP_MOCK_DEFS})
        endif()
    elseif(NOT (WIN32 AND BUILD_SHARED_LIBS) AND NOT _CAH_IS_DOS)
        target_compile_definitions(${tgt_name} PRIVATE C_ABSTRACT_HTTP_TEST_OOM=1)
    endif()

    if(EMSCRIPTEN)
        target_link_options(${tgt_name} PRIVATE
            "SHELL:-s STACK_SIZE=1048576 -s ALLOW_MEMORY_GROWTH=1 -s ASYNCIFY -s EXIT_RUNTIME=1 -s ASSERTIONS=2"
        )
        add_dependencies(${tgt_name} install_ws)
    endif()

    if(TARGET cah_stage_test_dlls)
        add_dependencies(${tgt_name} cah_stage_test_dlls)
    endif()

    if(_ARG_TEST_NAME)
        add_test(NAME "${_ARG_TEST_NAME}" COMMAND ${tgt_name})
        if(_ARG_TIMEOUT)
            set_tests_properties("${_ARG_TEST_NAME}" PROPERTIES TIMEOUT ${_ARG_TIMEOUT})
        endif()
    endif()
endfunction()

if(_CAH_IS_DOS)
    set(_CAH_TEST_TIMEOUT_LONG 600)
    set(_CAH_TEST_TIMEOUT_SHORT 300)
else()
    set(_CAH_TEST_TIMEOUT_LONG 300)
    set(_CAH_TEST_TIMEOUT_SHORT 30)
endif()

cah_add_test_executable(c-abstract-http-test
    TEST_NAME c-abstract-http-tests
    TIMEOUT ${_CAH_TEST_TIMEOUT_LONG}
    SOURCES ${_CAH_MAIN_TEST_SOURCES}
)

if(_CAH_DLL_STAGE_CMDS)
    add_custom_target(cah_stage_test_dlls ALL
        ${_CAH_DLL_STAGE_CMDS}
        DEPENDS c-abstract-http
    )
    add_dependencies(c-abstract-http-test cah_stage_test_dlls)
endif()

if(NOT _CAH_IS_DOS)
    add_test(NAME c-abstract-http-test-worker COMMAND c-abstract-http-test --test-worker)
    set_tests_properties(c-abstract-http-test-worker PROPERTIES WILL_FAIL TRUE TIMEOUT ${_CAH_TEST_TIMEOUT_SHORT})
endif()

add_test(NAME c-abstract-http-test-arg COMMAND c-abstract-http-test -s transport_suite)
set_tests_properties(c-abstract-http-test-arg PROPERTIES TIMEOUT ${_CAH_TEST_TIMEOUT_SHORT})

if(C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS)
    cah_add_test_executable(c-abstract-http-test-ws
        TEST_NAME c-abstract-http-test-ws
        TIMEOUT ${_CAH_TEST_TIMEOUT_SHORT}
        SOURCES test_ws.c ${_CAH_EXTRA_TEST_SOURCES}
    )
    cah_add_test_executable(c-abstract-http-test-crypto
        TEST_NAME c-abstract-http-test-crypto
        TIMEOUT ${_CAH_TEST_TIMEOUT_SHORT}
        SOURCES test_crypto.c ${_CAH_EXTRA_TEST_SOURCES}
    )
endif()

if(C_ABSTRACT_HTTP_ENABLE_SSE)
    cah_add_test_executable(c-abstract-http-test-sse
        TEST_NAME c-abstract-http-test-sse
        TIMEOUT ${_CAH_TEST_TIMEOUT_SHORT}
        SOURCES test_sse.c ${_CAH_EXTRA_TEST_SOURCES}
    )
endif()

function(cah_add_fuzzer tgt_name src_file)
    add_executable(${tgt_name} "${src_file}")
    cah_configure_target(${tgt_name})
    target_link_libraries(${tgt_name} PRIVATE c-abstract-http cah_test_includes)
    target_compile_definitions(${tgt_name} PRIVATE
        C_ABSTRACT_HTTP_ENABLE_FUZZING=1
        $<$<BOOL:${C_ABSTRACT_HTTP_HEADER_ONLY}>:C_ABSTRACT_HTTP_HEADER_ONLY>
    )
    target_compile_options(${tgt_name} PRIVATE -fsanitize=fuzzer)
    target_link_options(${tgt_name} PRIVATE -fsanitize=fuzzer)
    add_test(NAME c-abstract-http-${tgt_name} COMMAND ${tgt_name} -runs=1000)
endfunction()

if(C_ABSTRACT_HTTP_ENABLE_FUZZING)
    if(C_ABSTRACT_HTTP_ENABLE_WEBSOCKETS)
        cah_add_fuzzer(fuzz_ws fuzz_ws.c)
    endif()
    if(C_ABSTRACT_HTTP_ENABLE_SSE)
        cah_add_fuzzer(fuzz_sse fuzz_sse.c)
    endif()
endif()
