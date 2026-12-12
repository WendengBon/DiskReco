# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# Static checks for the Windows XP API surface.
#
# This is a guard rail, not a proof. Always run the XP smoke test on a real
# Windows XP SP3 machine before publishing a release.

[CmdletBinding()]
param(
    [string]$Binary = ''
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$failures = New-Object System.Collections.Generic.List[string]

$banned = @(
    @{ Token = 'std::filesystem'; Message = 'std::filesystem is not reliable on Windows XP' },
    @{ Token = '<filesystem>'; Message = 'filesystem header pulls in Vista+ APIs' },
    @{ Token = 'std::thread'; Message = 'std::thread is not part of the XP support target' },
    @{ Token = 'CreateFile2'; Message = 'CreateFile2 requires Windows 8+' },
    @{ Token = 'GetTickCount64'; Message = 'GetTickCount64 requires Windows Vista+' },
    @{ Token = 'GetSystemTimePreciseAsFileTime'; Message = 'requires Windows 8+' },
    @{ Token = 'InitializeCriticalSectionEx'; Message = 'requires Windows Vista+' },
    @{ Token = 'GetFileInformationByHandleEx'; Message = 'requires Windows Vista+' },
    @{ Token = 'SetThreadDescription'; Message = 'requires Windows 10+' },
    @{ Token = 'PathCch'; Message = 'PathCch APIs require Windows 8+' },
    @{ Token = 'SHGetKnownFolderPath'; Message = 'requires Windows Vista+' },
    @{ Token = 'bcrypt'; Message = 'CNG bcrypt requires Windows Vista+' },
    @{ Token = 'WinHttp'; Message = 'DiskReco must not use network APIs' },
    @{ Token = 'WinInet'; Message = 'DiskReco must not use network APIs' },
    @{ Token = 'WSAStartup'; Message = 'DiskReco must not use sockets' },
    @{ Token = 'winsock2.h'; Message = 'DiskReco must not use sockets' }
)

Write-Host "Scanning source for XP-incompatible constructs..." -ForegroundColor Cyan
$sourceFiles = Get-ChildItem (Join-Path $repoRoot 'src') -Recurse -File |
    Where-Object { $_.Extension -in '.cpp', '.h', '.hpp', '.inl' }

foreach ($item in $banned) {
    $found = $sourceFiles | Select-String -SimpleMatch $item.Token -ErrorAction SilentlyContinue
    foreach ($match in $found) {
        $relative = $match.Path.Substring($repoRoot.Length + 1)
        $failures.Add("$relative`:$($match.LineNumber): $($item.Token) - $($item.Message)")
    }
}

$diskIo = Join-Path $repoRoot 'src\platform\disk_io.cpp'
if (Test-Path $diskIo) {
    $writeMatches = Select-String -Path $diskIo -SimpleMatch 'GENERIC_WRITE'
    foreach ($match in $writeMatches) {
        $failures.Add("src\platform\disk_io.cpp`:$($match.LineNumber): GENERIC_WRITE in the only disk I/O layer")
    }
}

if ($Binary -ne '') {
    if (-not (Test-Path $Binary)) {
        $failures.Add("binary not found: $Binary")
    } else {
        $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
        $dumpbin = $null
        if (Test-Path $vswhere) {
            $instances = & $vswhere -all -products * -format json | ConvertFrom-Json
            foreach ($instance in $instances) {
                $candidates = Get-ChildItem (Join-Path $instance.installationPath 'VC\Tools\MSVC') `
                    -Recurse -Filter dumpbin.exe -ErrorAction SilentlyContinue |
                    Where-Object { $_.FullName -like '*Hostx64*x64*' } |
                    Select-Object -First 1
                if ($null -ne $candidates) {
                    $dumpbin = $candidates.FullName
                    break
                }
            }
        }
        if ($null -eq $dumpbin) {
            $dumpbin = (Get-Command dumpbin -ErrorAction SilentlyContinue).Source
        }
        if ($null -eq $dumpbin) {
            Write-Host "warning: dumpbin not found; skipping binary checks" -ForegroundColor Yellow
        } else {
            Write-Host "Checking binary subsystem and imports: $Binary" -ForegroundColor Cyan
            $headers = & $dumpbin /headers $Binary 2>&1 | Out-String
            if ($headers -notmatch 'subsystem\s+version\s+5\.01' -and
                $headers -notmatch '5\.01') {
                $failures.Add("binary does not report subsystem version 5.01")
            }
            if ($headers -notmatch 'machine.*\(x86\)') {
                $failures.Add("binary is not x86")
            }

            $imports = & $dumpbin /imports $Binary 2>&1 | Out-String
            $bannedImports = @(
                'CreateFile2', 'GetTickCount64', 'GetSystemTimePreciseAsFileTime',
                'InitializeCriticalSectionEx', 'GetFileInformationByHandleEx',
                'SetThreadDescription', 'PathCchCombine', 'PathCchAppend',
                'SHGetKnownFolderPath', 'BCryptOpenAlgorithmProvider'
            )
            foreach ($import in $bannedImports) {
                if ($imports -match [regex]::Escape($import)) {
                    $failures.Add("binary imports Vista+ API: $import")
                }
            }
        }
    }
}

if ($failures.Count -ne 0) {
    Write-Host ""
    foreach ($failure in $failures) {
        Write-Host "FAIL: $failure" -ForegroundColor Red
    }
    Write-Host ""
    Write-Host "$($failures.Count) XP compatibility issue(s)." -ForegroundColor Red
    exit 1
}

Write-Host "OK: no XP-incompatible constructs found." -ForegroundColor Green
exit 0
