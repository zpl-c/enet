cmake_minimum_required(VERSION 3.13)
project(enet C)

# -----------------------------
# 1) Build options
# -----------------------------
option(ENET_STATIC "Build enet as a static library" ON)
option(ENET_SHARED "Build enet as a shared library" OFF)
option(ENET_TEST  "Build enet tests" ON)
option(ENET_USE_MORE_PEERS  "Build enet with up to 65k peers support" OFF)
option(ENET_IPV4_ONLY "Build enet with IPv4-only support (no IPv6)" OFF)
option(ENET_USE_SELECT "Use select instead of poll on non-Windows platforms" OFF)
option(ENET_NO_ATOMICS "Use the monotonic clock without a shared 64-bit offset" OFF)

if (ENET_USE_MORE_PEERS)
    add_definitions(-DENET_USE_MORE_PEERS)
endif()

if (ENET_IPV4_ONLY)
    add_definitions(-DENET_IPV4_ONLY)
endif()

if (ENET_USE_SELECT)
    add_definitions(-DENET_USE_SELECT)
endif()

if (ENET_NO_ATOMICS)
    add_definitions(-DENET_NO_ATOMICS)
endif()

# -----------------------------
# 2) Static library
# -----------------------------
if(ENET_STATIC)
    add_library(enet_static STATIC test/library.c)

    if(WIN32)
        target_link_libraries(enet_static PUBLIC winmm ws2_32)
        if(MSVC)
            target_compile_options(enet_static PRIVATE /W3)
        endif()
    else()
        target_compile_options(enet_static PRIVATE -Wno-error)
    endif()

    target_include_directories(enet_static PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    )

    add_library(enet::enet_static ALIAS enet_static)
endif()

# -----------------------------
# 3) Shared library
# -----------------------------
if(ENET_SHARED)
    add_library(enet_shared SHARED test/library.c)
    target_compile_definitions(enet_shared PUBLIC -DENET_DLL)

    if(WIN32)
        target_link_libraries(enet_shared PUBLIC winmm ws2_32)
        if(MSVC)
            target_compile_options(enet_shared PRIVATE /W3)
        endif()
    else()
        target_compile_options(enet_shared PRIVATE -Wno-error)
    endif()

    target_include_directories(enet_shared PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    )

    add_library(enet::enet_shared ALIAS enet_shared)
endif()

# -----------------------------
# 4) Tests (optional)
# -----------------------------
if(ENET_TEST)
    add_library(enet_test_interface INTERFACE)

    target_include_directories(enet_test_interface INTERFACE 
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    )

    if(TARGET enet_static)
        target_link_libraries(enet_test_interface INTERFACE enet_static)
    elseif(TARGET enet_shared)
        target_link_libraries(enet_test_interface INTERFACE enet_shared)
    endif()

    if(WIN32)
        target_link_libraries(enet_test_interface INTERFACE winmm ws2_32)
    endif()

    # Default test
    add_executable(enet_test test/build.c)
    target_link_libraries(enet_test PRIVATE enet_test_interface)
    
    # Test with more peers
    add_executable(enet_test_extra_peers test/build.c)
    target_link_libraries(enet_test_extra_peers PRIVATE enet_test_interface)
    target_compile_definitions(enet_test_extra_peers PRIVATE ENET_USE_MORE_PEERS)

    # Test unit
    add_executable(enet_test_unit test/units/test_main.c)
    target_link_libraries(enet_test_unit PRIVATE enet_test_interface)
    target_include_directories(enet_test_unit INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/test/units/include
    )

    # Test with IPv4-only mode
    add_executable(enet_test_ipv4_only test/build.c)
    target_link_libraries(enet_test_ipv4_only PRIVATE enet_test_interface)
    target_compile_definitions(enet_test_ipv4_only PRIVATE ENET_IPV4_ONLY)

    # Test linking against the shared library (the tests above compile enet in)
    if(TARGET enet_shared)
        add_executable(enet_test_shared test/shared.c)
        target_link_libraries(enet_test_shared PRIVATE enet_shared)
    endif()
endif()

# -----------------------------
# 5) Installation
# -----------------------------
set(_enet_targets_to_install "")

if(TARGET enet_static)
    list(APPEND _enet_targets_to_install enet_static)
    # Where the shared library's import library is named like a static library
    # (enet.lib with MSVC, clang-cl and clang targeting the MSVC ABI), building
    # both would make the static one replace it, so it gets its own name instead.
    if(TARGET enet_shared
        AND "${CMAKE_STATIC_LIBRARY_PREFIX}" STREQUAL "${CMAKE_IMPORT_LIBRARY_PREFIX}"
        AND "${CMAKE_STATIC_LIBRARY_SUFFIX}" STREQUAL "${CMAKE_IMPORT_LIBRARY_SUFFIX}")
        set_target_properties(enet_static PROPERTIES OUTPUT_NAME "enet_static")
    else()
        set_target_properties(enet_static PROPERTIES OUTPUT_NAME "enet")
    endif()
endif()

if(TARGET enet_shared)
    list(APPEND _enet_targets_to_install enet_shared)
    set_target_properties(enet_shared PROPERTIES OUTPUT_NAME "enet")
endif()

if(_enet_targets_to_install)
    install(
        TARGETS ${_enet_targets_to_install}
        EXPORT enetTargets
        RUNTIME DESTINATION bin
        LIBRARY DESTINATION lib
        ARCHIVE DESTINATION lib
        INCLUDES DESTINATION include
    )

    install(
        DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/
        DESTINATION include
        FILES_MATCHING
        PATTERN "*.h"
    )

    install(
        EXPORT enetTargets
        FILE enetConfig.cmake
        NAMESPACE enet::
        DESTINATION lib/cmake/enet
    )
endif()

