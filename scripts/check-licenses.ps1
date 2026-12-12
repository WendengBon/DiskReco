# SPDX-License-Identifier: AGPL-3.0-only
# Copyright (C) 2026 DiskReco contributors
#
# Lightweight license guard for a repository that intentionally has no external
# dependencies. This is not a substitute for legal review.

[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$failures = New-Object System.Collections.Generic.List[string]

$licensePath = Join-Path $repoRoot 'LICENSE'
if (-not (Test-Path $licensePath)) {
    $failures.Add('LICENSE is missing')
} else {
    $license = Get-Content $licensePath -Raw
    if ($license -notmatch 'GNU AFFERO GENERAL PUBLIC LICENSE') {
        $failures.Add('LICENSE does not contain the AGPL heading')
    }
    if ($license -notmatch 'Version 3, 19 November 2007') {
        $failures.Add('LICENSE does not look like AGPL-3.0')
    }
    if ($license.Length -lt 30000) {
        $failures.Add('LICENSE appears truncated')
    }
}

# Every project source/test/tool file must carry the project SPDX identifier.
$extensions = @('.cpp', '.h', '.hpp', '.inl', '.ps1', '.cmake', '.py')
$sourceRoots = @('src', 'tests', 'scripts', 'cmake')
foreach ($root in $sourceRoots) {
    $path = Join-Path $repoRoot $root
    if (-not (Test-Path $path)) {
        continue
    }
    $files = Get-ChildItem $path -Recurse -File | Where-Object { $_.Extension -in $extensions }
    foreach ($file in $files) {
        if (-not (Select-String -Path $file.FullName -SimpleMatch 'SPDX-License-Identifier: AGPL-3.0-only' -Quiet)) {
            $relative = $file.FullName.Substring($repoRoot.Length + 1)
            $failures.Add("$relative is missing the AGPL SPDX identifier")
        }
    }
}

# Catch accidental incompatible license headers in code (documentation may
# legitimately discuss GPL-2.0 compatibility).
$incompatible = @('SPDX-License-Identifier: GPL-2.0', 'SPDX-License-Identifier: GPL-2.0-only')
foreach ($root in $sourceRoots) {
    $path = Join-Path $repoRoot $root
    if (-not (Test-Path $path)) {
        continue
    }
    $files = Get-ChildItem $path -Recurse -File | Where-Object { $_.Extension -in $extensions }
    foreach ($file in $files) {
        if ($file.Name -eq 'check-licenses.ps1') {
            continue  # this script contains the search patterns themselves
        }
        foreach ($token in $incompatible) {
            if (Select-String -Path $file.FullName -SimpleMatch $token -Quiet) {
                $relative = $file.FullName.Substring($repoRoot.Length + 1)
                $failures.Add("$relative contains incompatible license marker: $token")
            }
        }
    }
}

$required = @(
    'AGENTS.md',
    'README.md',
    'SECURITY.md',
    'THIRD_PARTY_NOTICES.md',
    'docs/PROJECT_SIGNALS.md',
    'docs/LEGAL_COMPLIANCE.md'
)
foreach ($file in $required) {
    if (-not (Test-Path (Join-Path $repoRoot $file))) {
        $failures.Add("required license/compliance file is missing: $file")
    }
}

if ($failures.Count -ne 0) {
    foreach ($failure in $failures) {
        Write-Host "FAIL: $failure" -ForegroundColor Red
    }
    exit 1
}

Write-Host "OK: AGPL-3.0-only headers and required compliance files are present." -ForegroundColor Green
exit 0
