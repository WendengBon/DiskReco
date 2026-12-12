# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# Toolchain for the only distributable configuration: 32-bit Windows XP SP3
# using the v141_xp toolset and the Ninja generator.
#
# Ninja does not discover MSVC by itself.  Configure from an environment set up
# by:
#
#     "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvarsall.bat" x86_xp
#
# or simply run scripts/build-xp.ps1, which performs the same setup and then
# invokes CMake with the xp-x86 preset.

if(NOT WIN32)
    message(FATAL_ERROR "The xp-x86 toolchain is Windows-only.")
endif()

# CMake cannot validate a compiler before the first try_compile.  These checks
# catch the common mistake of configuring from a normal x86/x64 prompt.
if(DEFINED ENV{VSCMD_ARG_TGT_ARCH} AND NOT "$ENV{VSCMD_ARG_TGT_ARCH}" STREQUAL "x86")
    message(FATAL_ERROR
        "The xp-x86 preset needs a 32-bit developer environment.  Current "
        "VSCMD_ARG_TGT_ARCH='$ENV{VSCMD_ARG_TGT_ARCH}'.  Run vcvarsall.bat x86_xp.")
endif()

if(NOT DEFINED ENV{VSCMD_ARG_TGT_ARCH})
    message(FATAL_ERROR
        "The Visual Studio developer environment is not initialized.\n"
        "Configure from an x86_xp prompt, for example:\n"
        "  \"...\\VC\\Auxiliary\\Build\\vcvarsall.bat\" x86_xp\n"
        "  cmake --preset xp-x86\n"
        "or run scripts/build-xp.ps1.")
endif()

# Stamp the target API level in every translation unit.  CMakeLists.txt repeats
# these definitions; keeping them here means generated/third-party code compiled
# through this toolchain also sees the XP contract.
set(CMAKE_C_FLAGS_INIT "${CMAKE_C_FLAGS_INIT} /D_WIN32_WINNT=0x0501 /DWINVER=0x0501")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_CXX_FLAGS_INIT} /D_WIN32_WINNT=0x0501 /DWINVER=0x0501")

# The XP linker rejects default subsystem versions above 5.01 when combined
# with an XP CRT.  CMakeLists.txt applies this per-target as well.
set(CMAKE_EXE_LINKER_FLAGS_INIT "${CMAKE_EXE_LINKER_FLAGS_INIT} /SUBSYSTEM:CONSOLE,5.01")

# Do not let a modern SDK silently leak in through CMake's default flags.
# v141_xp supplies the matching headers and import libraries itself.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
