# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'
$failures = [System.Collections.Generic.List[string]]::new()

[xml]$buildProps = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'Directory.Build.props') -Raw
if ($buildProps.Project.PropertyGroup.WindowsTargetPlatformMinVersion -notcontains '10.0.17763.0') {
    $failures.Add('WindowsTargetPlatformMinVersion is not Windows 10 1809 (10.0.17763.0).')
}

$supportPolicy = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'src\CFClock.Core\include\CFClock\Core\SupportPolicy.hpp') -Raw
$supportTests = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'tests\CFClock.Core.Tests\main.cpp') -Raw
if ($supportPolicy -notmatch 'minimum_windows_build\s*=\s*17763') {
    $failures.Add('The runtime support policy is not pinned to build 17763.')
}
if ($supportTests -notmatch 'is_supported\(17762\)' -or $supportTests -notmatch 'is_supported\(17763\)') {
    $failures.Add('The support boundary is not tested immediately below and at build 17763.')
}

[xml]$appProject = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'src\CFClock.App\CFClock.App.vcxproj') -Raw
$ridText = [string]($appProject.Project.PropertyGroup.RuntimeIdentifiers | Select-Object -First 1)
if ($ridText -notmatch 'win10-x64' -or $ridText -notmatch 'win10-arm64') {
    $failures.Add('The app must restore both win10-x64 and win10-arm64 runtime identifiers.')
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$dumpbin = & $vswhere -latest -products * -find 'VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe' | Select-Object -First 1
if (-not $dumpbin) {
    $failures.Add('dumpbin.exe was not found; PE architecture validation could not run.')
}
else {
    $outputs = @(
        @{ Path = 'artifacts\bin\x64\Release\CFClock.exe'; Machine = '8664' },
        @{ Path = 'artifacts\bin\x64\Release\CFClock.Broker.exe'; Machine = '8664' },
        @{ Path = 'artifacts\bin\ARM64\Release\CFClock.exe'; Machine = 'AA64' },
        @{ Path = 'artifacts\bin\ARM64\Release\CFClock.Broker.exe'; Machine = 'AA64' }
    )
    foreach ($output in $outputs) {
        $path = Join-Path $RepositoryRoot $output.Path
        if (-not (Test-Path -LiteralPath $path)) {
            $failures.Add("Missing Release compatibility artifact: $($output.Path).")
            continue
        }
        $headers = (& $dumpbin /headers $path) -join "`n"
        if ($headers -notmatch "(?im)^\s*$($output.Machine) machine") {
            $failures.Add("Unexpected PE architecture for $($output.Path); expected $($output.Machine).")
        }
    }
}

if ($failures.Count -gt 0) {
    throw ($failures -join [Environment]::NewLine)
}

Write-Output 'Windows 10 compatibility audit passed: 1809 boundary, win10 RIDs, and x64/ARM64 Release PE architecture are consistent.'
