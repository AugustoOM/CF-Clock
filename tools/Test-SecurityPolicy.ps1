# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'
$failures = [System.Collections.Generic.List[string]]::new()

[xml]$directoryProps = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'Directory.Build.props') -Raw
$propsText = $directoryProps.OuterXml
foreach ($required in @('TreatWarningAsError', 'SDLCheck', 'DataExecutionPrevention', 'RandomizedBaseAddress', 'RestorePackagesWithLockFile', 'NuGetAudit')) {
    if ($propsText -notmatch "<$required>true</$required>") {
        $failures.Add("Required build or supply-chain control is missing: $required.")
    }
}

[xml]$packageProps = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'Directory.Packages.props') -Raw
$versions = @($packageProps.Project.ItemGroup.PackageVersion)
foreach ($package in $versions) {
    $version = [string]$package.Version
    if ([string]::IsNullOrWhiteSpace($version) -or $version -match '[*\[\(,]') {
        $failures.Add("Package '$($package.Include)' does not use an exact centrally managed version.")
    }
}

[xml]$nuget = Get-Content -LiteralPath (Join-Path $RepositoryRoot 'nuget.config') -Raw
$sources = @($nuget.configuration.packageSources.add)
if ($sources.Count -ne 1 -or $sources[0].value -ne 'https://api.nuget.org/v3/index.json') {
    $failures.Add('nuget.config must clear inherited sources and allow only the HTTPS nuget.org v3 feed.')
}

$sourceFiles = Get-ChildItem -LiteralPath (Join-Path $RepositoryRoot 'src') -Recurse -File |
    Where-Object { $_.Extension -in '.cpp', '.hpp', '.h' -and $_.FullName -notmatch '[\\/]Generated Files[\\/]' }
$bannedPatterns = @(
    '\bstrcpy\s*\(', '\bwcscpy\s*\(', '\bsprintf\s*\(', '\bwsprintf\s*\(',
    '\bsystem\s*\(', '\bWinExec\s*\(', '\bCreateRemoteThread\s*\(',
    '\bWriteProcessMemory\s*\(', '\bSetWindowsHookEx[A-W]?\s*\('
)
foreach ($file in $sourceFiles) {
    $content = Get-Content -LiteralPath $file.FullName -Raw
    foreach ($pattern in $bannedPatterns) {
        if ($content -match $pattern) {
            $failures.Add("Banned API pattern '$pattern' found in $($file.FullName).")
        }
    }
}

if ($failures.Count -gt 0) {
    throw ($failures -join [Environment]::NewLine)
}

Write-Output "Security policy audit passed: $($versions.Count) exact direct package versions, one approved feed, and $($sourceFiles.Count) source files scanned."
