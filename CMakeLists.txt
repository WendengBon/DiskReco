# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# DiskReco builds as a 32-bit Windows XP SP3 console application.
# The XP build is the only distributable build; see AGENTS.md.

cmake_minimum_required(VERSION 3.21)

project(DiskReco
    VERSION 0.1.0
    DESCRIPTION "Read-only NTFS/FAT deleted-file recovery for Windows XP SP3 and later"
    LANGUAGES CXX)

cmake_policy(SET CMP0091 NEW)  # MSVC runtime selection via CMAKE_MSVC_RUNTIME_LIBRARY

if(NOT WIN32)
    message(FATAL_ERROR "DiskReco targets Windows only.")
endif()

if(NOT MSVC)
    message(FATAL_ERROR
        "DiskReco requires MSVC. Use the xp-x86 preset from an x86_xp developer "
        "environment (see docs/BUILD.md).")
endif()

option(DISKRECO_DEV_BUILD
    "Build with the installed modern toolset for tests only (NOT XP-compatible)" OFF)
option(DISKRECO_ALLOW_NON_XP
    "Acknowledge that a dev build is not distributable" OFF)
option(DISKRECO_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# ---------------------------------------------------------------------------
# Build identity and XP enforcement
# ---------------------------------------------------------------------------
if(DISKRECO_DEV_BUILD)
    if(NOT DISKRECO_ALLOW_NON_XP)
        message(FATAL_ERROR
            "DISKRECO_DEV_BUILD produces a binary that does not run on Windows XP. "
            "Re-run with -DDISKRECO_ALLOW_NON_XP=ON and never distribute the result.")
    endif()
    message(WARNING
        "==============================================================\n"
        "  DEVELOPMENT BUILD: not Windows XP compatible, not distributable.\n"
        "  Use the xp-x86 preset for release artifacts.\n"
        "==============================================================")
    set(DISKRECO_BINARY_NAME "diskreco_dev")
    set(DISKRECO_BUILD_LABEL "development build - not XP-compatible - do not distribute")
    add_compile_definitions(DISKRECO_DEV_BUILD=1)
else()
    # v141 is the last toolset with official XP targeting support.  MSVC 19.16
    # is the v141 compiler shipped with the v141_xp toolset.
    if(NOT MSVC_VERSION EQUAL 1916)
        message(FATAL_ERROR
            "The XP build requires the v141_xp toolset (MSVC 19.16), but this "
            "compiler is ${CMAKE_CXX_COMPILER_VERSION} (MSVC_VERSION=${MSVC_VERSION}).\n"
            "Open an 'x86_xp Native Tools Command Prompt' (or run scripts/build-xp.ps1) "
            "and configure with the xp-x86 preset.  Do not ship a build made with a "
            "newer toolset: the resulting binary will not load on Windows XP.")
    endif()
    set(DISKRECO_BINARY_NAME "diskreco")
    set(DISKRECO_BUILD_LABEL "xp-x86 release - v141_xp - static CRT")
endif()

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "DiskReco is x86-only. Configure with a 32-bit (x86) toolchain.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE "Release" CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT: XP machines do not necessarily have a redistributable installed,
# and the portable release is a single executable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# /utf-8 keeps UTF-8 source literals and execution charset consistent.
add_compile_options(/utf-8 /permissive- /Zc:__cplusplus /EHsc)
add_compile_definitions(
    UNICODE
    _UNICODE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _WIN32_WINNT=0x0501
    WINVER=0x0501
    _CRT_SECURE_NO_WARNINGS
    DISKRECO_VERSION_STRING="${PROJECT_VERSION}"
    DISKRECO_BUILD_LABEL="${DISKRECO_BUILD_LABEL}")

if(DISKRECO_WARNINGS_AS_ERRORS)
    add_compile_options(/WX)
else()
    add_compile_options(/W4)
endif()

# /SUBSYSTEM:CONSOLE,5.01 stamps the image's minimum OS/subsystem version as
# Windows XP.  The v141_xp toolset supplies the matching CRT and import
# libraries; a modern CRT may link but will not load on XP.
add_link_options(/SUBSYSTEM:CONSOLE,5.01 /OPT:REF /OPT:ICF /INCREMENTAL:NO
                 /DYNAMICBASE /NXCOMPAT)

# ---------------------------------------------------------------------------
# Core library: platform I/O, filesystem parsers, carving, recovery writer
# ---------------------------------------------------------------------------
add_library(diskreco_core STATIC
    src/platform/disk_io.cpp
    src/platform/win_error.cpp
    src/platform/utf.cpp
    src/platform/console.cpp
    src/platform/same_disk.cpp

    src/fs/block_reader.cpp
    src/fs/mbr.cpp
    src/fs/fs_detect.cpp

    src/fs/ntfs/ntfs_boot.cpp
    src/fs/ntfs/ntfs_runlist.cpp
    src/fs/ntfs/ntfs_record.cpp
    src/fs/ntfs/ntfs_volume.cpp
    src/fs/ntfs/ntfs_scan.cpp

    src/fs/fat/fat_boot.cpp
    src/fs/fat/fat_dir.cpp
    src/fs/fat/fat_volume.cpp
    src/fs/fat/fat_scan.cpp

    src/carve/carver.cpp

    src/recovery/path_safety.cpp
    src/recovery/recovery_writer.cpp
    src/recovery/recover.cpp
    src/recovery/report.cpp)

target_include_directories(diskreco_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(diskreco_core PUBLIC kernel32)

# ---------------------------------------------------------------------------
# Command-line application
# ---------------------------------------------------------------------------
add_executable(diskreco_cli
    src/cli/main.cpp
    src/cli/args.cpp
    src/cli/commands.cpp)

set_target_properties(diskreco_cli PROPERTIES
    OUTPUT_NAME "${DISKRECO_BINARY_NAME}"
    DEBUG_POSTFIX "")

target_link_libraries(diskreco_cli PRIVATE diskreco_core)
# All builds run asInvoker.  Only raw-device access needs elevation, and that
# is checked at runtime by disk_open(), which emits a clear error when the
# caller lacks the required rights.  A mandatory requireAdministrator manifest
# forced UAC / SmartScreen on *every* launch (including --help and image-only
# work) and prevented non-elevated CLI tests on Windows 10/11.  Users who need
# a physical drive should right-click -> "Run as administrator".

# ---------------------------------------------------------------------------
# Tests (run on a modern host; XP smoke testing is manual, see docs/xp-smoke-test.md)
# ---------------------------------------------------------------------------
enable_testing()

add_executable(diskreco_tests
    tests/test_main.cpp
    tests/test_bytes.cpp
    tests/test_mbr.cpp
    tests/test_ntfs_runlist.cpp
    tests/test_ntfs_record.cpp
    tests/test_ntfs_boot.cpp
    tests/test_fat_boot.cpp
    tests/test_fat_dir.cpp
    tests/test_carver.cpp
    tests/test_path_safety.cpp)

target_link_libraries(diskreco_tests PRIVATE diskreco_core)
target_include_directories(diskreco_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/tests")
# Unit tests are host tools.  They still build with the selected toolset so the
# same C++ dialect is exercised, but they are never packaged.
target_link_options(diskreco_tests PRIVATE /SUBSYSTEM:CONSOLE)

add_test(NAME diskreco_unit_tests COMMAND diskreco_tests)

# Image-level integration tests exercise the actual CLI.  All builds are
# asInvoker now, so these run in the XP configuration as well as dev, giving
# the distributable binary the same coverage.  Physical-drive behaviour still
# requires manual validation (docs/xp-smoke-test.md).
set(DISKRECO_FAT16_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/images/fat16-deleted.img")
set(DISKRECO_NTFS_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/images/ntfs-deleted.img")
if(EXISTS "${DISKRECO_FAT16_FIXTURE}")
    add_test(NAME diskreco_cli_info_fat16
        COMMAND diskreco_cli info --partition 1 "${DISKRECO_FAT16_FIXTURE}")
    set_tests_properties(diskreco_cli_info_fat16 PROPERTIES
        PASS_REGULAR_EXPRESSION "FAT16")
    add_test(NAME diskreco_cli_scan_fat16
        COMMAND diskreco_cli scan --partition 1 "${DISKRECO_FAT16_FIXTURE}")
    set_tests_properties(diskreco_cli_scan_fat16 PROPERTIES
        PASS_REGULAR_EXPRESSION "_ELETED\\.TXT")
    add_test(NAME diskreco_cli_recover_fat16
        COMMAND diskreco_cli recover --partition 1
                --output "${CMAKE_CURRENT_BINARY_DIR}/test-output/fat16"
                "${DISKRECO_FAT16_FIXTURE}")
    set_tests_properties(diskreco_cli_recover_fat16 PROPERTIES
        PASS_REGULAR_EXPRESSION "Recovered: 3")
    add_test(NAME diskreco_cli_carve_fat16
        COMMAND diskreco_cli carve --partition 1
                --output "${CMAKE_CURRENT_BINARY_DIR}/test-output/carve"
                "${DISKRECO_FAT16_FIXTURE}")
    set_tests_properties(diskreco_cli_carve_fat16 PROPERTIES
        PASS_REGULAR_EXPRESSION "Carved files: 2")
endif()

set(DISKRECO_NTFS_FIXTURE "${CMAKE_CURRENT_SOURCE_DIR}/tests/images/ntfs-deleted.img")
if(EXISTS "${DISKRECO_NTFS_FIXTURE}")
    add_test(NAME diskreco_cli_info_ntfs
        COMMAND diskreco_cli info "${DISKRECO_NTFS_FIXTURE}")
    set_tests_properties(diskreco_cli_info_ntfs PROPERTIES
        PASS_REGULAR_EXPRESSION "NTFS 3\\.1")
    add_test(NAME diskreco_cli_scan_ntfs
        COMMAND diskreco_cli scan "${DISKRECO_NTFS_FIXTURE}")
    set_tests_properties(diskreco_cli_scan_ntfs PROPERTIES
        PASS_REGULAR_EXPRESSION "deleted\\.dat")
    # The NTFS fixture preallocates 32 MFT slots but writes only 4 records;
    # the other 28 are zeroed and must be reported as empty (not corrupt).
    add_test(NAME diskreco_cli_scan_ntfs_empty_slots
        COMMAND diskreco_cli scan "${DISKRECO_NTFS_FIXTURE}")
    set_tests_properties(diskreco_cli_scan_ntfs_empty_slots PROPERTIES
        PASS_REGULAR_EXPRESSION "empty slots: 28, corrupt records: 0")
    add_test(NAME diskreco_cli_recover_ntfs
        COMMAND diskreco_cli recover
                --output "${CMAKE_CURRENT_BINARY_DIR}/test-output/ntfs"
                "${DISKRECO_NTFS_FIXTURE}")
    set_tests_properties(diskreco_cli_recover_ntfs PROPERTIES
        PASS_REGULAR_EXPRESSION "Recovered: 1")
endif()

# ---------------------------------------------------------------------------
# Install / package payload required by AGPL-3.0 section 6
# ---------------------------------------------------------------------------
if(DISKRECO_DEV_BUILD)
    # Development binaries must never end up in an install/package tree.
    message(STATUS "Development build: the CLI target will not be installed.")
else()
    install(TARGETS diskreco_cli RUNTIME DESTINATION .)
endif()
install(FILES
    LICENSE
    README.md
    CHANGELOG.md
    SECURITY.md
    CONTRIBUTING.md
    THIRD_PARTY_NOTICES.md
    DESTINATION .)
install(FILES
    docs/PROJECT_SIGNALS.md
    docs/LEGAL_COMPLIANCE.md
    docs/BUILD.md
    docs/ARCHITECTURE.md
    docs/xp-smoke-test.md
    DESTINATION docs)

# AGPL-3.0 section 6: a binary distribution must be accompanied by the complete
# "corresponding source" (including the scripts that control the build).  Ship a
# single self-contained archive with the binary and its exact source tree so the
# correspondence is unambiguous.  This also satisfies the source-package
# checklist in docs/LEGAL_COMPLIANCE.md section 3.1.  Development artifacts,
# build trees and the package directory are never part of the source payload.
install(FILES
    CMakeLists.txt
    CMakePresets.json
    AGENTS.md
    .clangd
    .gitattributes
    .gitignore
    DESTINATION .)
install(DIRECTORY src cmake scripts tests DESTINATION .
    PATTERN "__pycache__" EXCLUDE
    PATTERN "*.pyc" EXCLUDE)

set(CPACK_PACKAGE_NAME "DiskReco")
set(CPACK_PACKAGE_VENDOR "DiskReco contributors")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_FILE_NAME "DiskReco-${PROJECT_VERSION}-xp-x86")
set(CPACK_GENERATOR "ZIP")
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)
set(CPACK_PACKAGE_CHECKSUM "SHA256")
include(CPack)
