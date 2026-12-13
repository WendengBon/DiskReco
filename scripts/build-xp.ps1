# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# Build the only distributable configuration: Windows XP SP3 x86.
#
# Visual Studio 2022's vcvarsall.bat does NOT accept "x86_xp".  The XP toolset
# is selected by combining:
#   * v141 compiler (14.16) via  vcvarsall x86 -vcvars_ver=14.16
#   * Windows SDK 7.1A headers/libs
#   * the static UCRT from Windows 10 SDK 10.0.10240.0
#   * _USING_V110_SDK71_ and /SUBSYSTEM:CONSOLE,5.01
#
# scripts/build-xp.ps1 performs all of that and locates Ninja, which ships with
# Visual Studio's CMake component.

[CmdletBinding()]
param(
    [ValidateSet('Release', 'Debug')]
    [string]$Configuration = 'Release',

    [bool]$Test = $true,

    [switch]$Clean
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$preset = if ($Configuration -eq 'Debug') { 'xp-x86-debug' } else { 'xp-x86' }
$buildDir = Join-Path $repoRoot (".build\" + $preset)

function Fail([string]$message) {
    Write-Host "error: $message" -ForegroundColor Red
    exit 1
}

# --- Visual Studio + v141 -------------------------------------------------
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    Fail "vswhere.exe not found. Install Visual Studio 2022 with Desktop C++."
}

$instances = & $vswhere -all -products * -format json | ConvertFrom-Json
$selected = $null
$vcvars = $null
$toolsetDir = $null

foreach ($instance in $instances) {
    $candidateVcvars = Join-Path $instance.installationPath 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path $candidateVcvars)) {
        continue
    }
    $toolsRoot = Join-Path $instance.installationPath 'VC\Tools\MSVC'
    if (-not (Test-Path $toolsRoot)) {
        continue
    }
    $v141 = Get-ChildItem $toolsRoot -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -like '14.16.*' } |
        Select-Object -First 1
    if ($null -ne $v141) {
        $selected = $instance
        $vcvars = $candidateVcvars
        $toolsetDir = $v141.FullName
        break
    }
}

if ($null -eq $selected) {
    Fail @"
The v141 toolset was not found in any Visual Studio installation.

Install it from the Visual Studio Installer:
  Modify -> Individual components -> search for "XP"
  -> "C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]"

Then re-run this script. Do NOT build a release with v143 and call it XP-compatible.
"@
}

# --- Windows SDK 7.1A (Win32 headers/import libs for XP) -------------------
$sdk71aCandidates = @(
    (Join-Path ${env:ProgramFiles(x86)} 'Microsoft SDKs\Windows\v7.1A'),
    (Join-Path $env:ProgramFiles 'Microsoft SDKs\Windows\v7.1A')
)
$sdk71a = $sdk71aCandidates | Where-Object { Test-Path (Join-Path $_ 'Include\windows.h') } |
    Select-Object -First 1
if ($null -eq $sdk71a) {
    Fail @"
Windows SDK 7.1A was not found.

It is installed by the Visual Studio component:
  "C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]"
or by the legacy "Microsoft Windows SDK for Windows 7 and .NET Framework 4".

Expected location: C:\Program Files (x86)\Microsoft SDKs\Windows\v7.1A
"@
}

# --- Static UCRT used by the XP toolset -----------------------------------
# Microsoft.Cpp.Common.props hardcodes 10.0.10240.0 for the 7.1A toolset.
$kitsRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10'
$ucrtVersion = '10.0.10240.0'
$ucrtInc = Join-Path $kitsRoot "Include\$ucrtVersion\ucrt"
$ucrtLib = Join-Path $kitsRoot "Lib\$ucrtVersion\ucrt\x86"
if (-not (Test-Path (Join-Path $ucrtInc 'corecrt.h')) -or
    -not (Test-Path (Join-Path $ucrtLib 'libucrt.lib'))) {
    Fail @"
The static UCRT from Windows 10 SDK $ucrtVersion was not found:
  $ucrtInc
  $ucrtLib

Install the "Windows 10 SDK (10.0.10240.0)" individual component (or a newer
SDK and adjust the version in scripts/build-xp.ps1), then re-run.
"@
}

# --- Ninja ----------------------------------------------------------------
$ninja = Get-Command ninja -ErrorAction SilentlyContinue
if ($null -eq $ninja) {
    $candidates = @(
        (Join-Path $selected.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'),
        (Join-Path ${env:ProgramFiles} 'Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'),
        (Join-Path ${env:ProgramFiles} 'Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            $ninja = Get-Item $candidate
            break
        }
    }
}
if ($null -eq $ninja) {
    Fail @"
Ninja was not found.

It is normally bundled with Visual Studio at:
  ...\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe

Either install the "C++ CMake tools for Windows" component, or install Ninja
separately (for example: pip install ninja) and add it to PATH.
"@
}
$ninjaPath = if ($ninja -is [System.Management.Automation.CommandInfo]) {
    $ninja.Source
} else {
    $ninja.FullName
}
$ninjaDir = Split-Path $ninjaPath

if ($Clean -and (Test-Path $buildDir)) {
    Write-Host "Removing $buildDir"
    Remove-Item -Recurse -Force $buildDir
}

Write-Host "Visual Studio : $($selected.installationPath)"
Write-Host "v141 toolset  : $toolsetDir"
Write-Host "Windows SDK   : $sdk71a"
Write-Host "UCRT          : $ucrtVersion"
Write-Host "Ninja         : $ninjaPath"
Write-Host "Preset        : $preset ($Configuration)"
Write-Host ""

# Keep PATH set before vcvarsall; %PATH% expands before "call" otherwise.
$commands = @(
    "set `"PATH=$ninjaDir;%PATH%`"",
    "call `"$vcvars`" x86 -vcvars_ver=14.16",
    "set `"INCLUDE=$toolsetDir\include;$ucrtInc;$sdk71a\Include`"",
    "set `"LIB=$toolsetDir\lib\x86;$ucrtLib;$sdk71a\Lib`"",
    "set `"WindowsSdkDir_71A=$sdk71a\`"",
    "cmake --preset $preset",
    "cmake --build --preset $preset"
)
if ($Test) {
    $commands += "ctest --preset $preset"
}
$commandLine = ($commands -join ' && ')

Push-Location $repoRoot
try {
    & cmd.exe /d /s /c $commandLine
    $exitCode = $LASTEXITCODE
} finally {
    Pop-Location
}

if ($exitCode -ne 0) {
    Write-Host ""
    Write-Host "Build failed with exit code $exitCode." -ForegroundColor Red
    exit $exitCode
}

Write-Host ""
Write-Host "XP build complete: $buildDir\diskreco.exe" -ForegroundColor Green
Write-Host "Run docs/xp-smoke-test.md on a real XP SP3 machine before release."
