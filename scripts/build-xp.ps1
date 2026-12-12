# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# Build the only distributable configuration: Windows XP SP3 x86 with v141_xp.
# Run from anywhere; the script locates Visual Studio and Ninja itself.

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

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) {
    Fail "vswhere.exe not found. Install Visual Studio 2022 with Desktop C++."
}

$instances = & $vswhere -all -products * -format json | ConvertFrom-Json
$selected = $null
$vcvars = $null
$toolset = $null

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
        $toolset = $v141.Name
        break
    }
}

if ($null -eq $selected) {
    Fail @"
The v141_xp toolset was not found in any Visual Studio installation.

Install it from the Visual Studio Installer:
  Modify -> Individual components -> search for "XP"
  -> "C++ Windows XP Support for VS 2017 (v141) tools [Deprecated]"

Then re-run this script. Do NOT build a release with v143 and call it XP-compatible.
"@
}

$ninja = Get-Command ninja -ErrorAction SilentlyContinue
if ($null -eq $ninja) {
    $candidates = @(
        (Join-Path $selected.installationPath 'Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja\ninja.exe'),
        (Join-Path ${env:ProgramFiles} 'Ninja\ninja.exe')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            $ninja = Get-Item $candidate
            $env:PATH = (Split-Path $candidate) + ';' + $env:PATH
            break
        }
    }
}
if ($null -eq $ninja) {
    Fail "Ninja was not found. Add ninja.exe to PATH or install the VS CMake tools component."
}

if ($Clean -and (Test-Path $buildDir)) {
    Write-Host "Removing $buildDir"
    Remove-Item -Recurse -Force $buildDir
}

Write-Host "Visual Studio : $($selected.installationPath)"
Write-Host "v141_xp       : $toolset"
Write-Host "Ninja         : $($ninja.Source)"
Write-Host "Preset        : $preset ($Configuration)"
Write-Host ""

$commands = @(
    "call `"$vcvars`" x86_xp",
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
