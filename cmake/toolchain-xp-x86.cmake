# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
# Toolchain for the Windows XP SP3 x86 release build.

if(NOT WIN32)
    message(FATAL_ERROR "The xp-x86 toolchain is Windows-only.")
endif()

if(DEFINED ENV{VSCMD_ARG_TGT_ARCH} AND NOT "$ENV{VSCMD_ARG_TGT_ARCH}" STREQUAL "x86")
    message(FATAL_ERROR
        "The xp-x86 preset needs a 32-bit developer environment.  Current "
        "VSCMD_ARG_TGT_ARCH='$ENV{VSCMD_ARG_TGT_ARCH}'.  Run scripts/build-xp.ps1 "
        "or vcvarsall.bat x86 -vcvars_ver=14.16.")
endif()

if(NOT DEFINED ENV{VSCMD_ARG_TGT_ARCH})
    message(FATAL_ERROR
        "The Visual Studio developer environment is not initialized.\n"
        "Run scripts/build-xp.ps1, which sets up v141 + Windows SDK 7.1A, or see\n"
        "docs/BUILD.md for the manual environment sequence.")
endif()

if(NOT "$ENV{VCToolsVersion}" MATCHES "^14\\.16")
    message(FATAL_ERROR
        "The xp-x86 preset requires the v141 toolset (14.16.x), but "
        "VCToolsVersion='$ENV{VCToolsVersion}'.  Run:\n"
        "  vcvarsall.bat x86 -vcvars_ver=14.16\n"
        "or use scripts/build-xp.ps1.")
endif()

if(NOT DEFINED ENV{WindowsSdkDir_71A})
    message(FATAL_ERROR
        "Windows SDK 7.1A is not configured.  The XP toolset uses the 7.1A\n"
        "headers/import libraries plus the static UCRT.  Run scripts/build-xp.ps1\n"
        "or follow docs/BUILD.md.")
endif()

set(CMAKE_C_FLAGS_INIT "${CMAKE_C_FLAGS_INIT} /D_WIN32_WINNT=0x0501 /DWINVER=0x0501 /D_USING_V110_SDK71_")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_CXX_FLAGS_INIT} /D_WIN32_WINNT=0x0501 /DWINVER=0x0501 /D_USING_V110_SDK71_")

set(CMAKE_EXE_LINKER_FLAGS_INIT "${CMAKE_EXE_LINKER_FLAGS_INIT} /SUBSYSTEM:CONSOLE,5.01")

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
