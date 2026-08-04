# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$DistDirectory,
    [Parameter(Mandatory)] [ValidatePattern('^\d+\.\d+\.\d+\.\d+$')] [string]$Version,
    [Parameter(Mandatory)] [ValidateSet('x64', 'arm64')] [string]$Architecture,
    [switch]$AllowUnsigned
)

$ErrorActionPreference = 'Stop'
$dist = (Resolve-Path -LiteralPath $DistDirectory).Path
$failures = [System.Collections.Generic.List[string]]::new()
$checksumPath = Join-Path $dist 'SHA256SUMS.txt'
if (-not (Test-Path -LiteralPath $checksumPath)) { throw 'SHA256SUMS.txt is missing.' }

foreach ($line in Get-Content -LiteralPath $checksumPath) {
    if ($line -notmatch '^([0-9a-f]{64})  (.+)$') {
        $failures.Add("Malformed checksum line: $line")
        continue
    }
    $filePath = Join-Path $dist $Matches[2]
    if (-not (Test-Path -LiteralPath $filePath)) {
        $failures.Add("Checksummed artifact is missing: $($Matches[2])")
        continue
    }
    $actual = (Get-FileHash -LiteralPath $filePath -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $Matches[1]) { $failures.Add("Checksum mismatch: $($Matches[2])") }
}

Add-Type -AssemblyName System.IO.Compression.FileSystem
$expectedPeMachine = if ($Architecture -eq 'x64') { 0x8664 } else { 0xAA64 }

function Test-PeMachine {
    param(
        [Parameter(Mandatory)] $Entry,
        [Parameter(Mandatory)] [string]$ContainerName
    )

    $stream = $Entry.Open()
    $memory = [IO.MemoryStream]::new()
    try {
        $stream.CopyTo($memory)
        $bytes = $memory.ToArray()
    }
    finally {
        $stream.Dispose()
        $memory.Dispose()
    }

    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) {
        $failures.Add("$ContainerName contains an invalid PE image: $($Entry.FullName).")
        return
    }

    $peOffset = [BitConverter]::ToInt32($bytes, 0x3C)
    if ($peOffset -lt 0 -or $peOffset + 6 -gt $bytes.Length -or
        $bytes[$peOffset] -ne 0x50 -or $bytes[$peOffset + 1] -ne 0x45 -or
        $bytes[$peOffset + 2] -ne 0 -or $bytes[$peOffset + 3] -ne 0) {
        $failures.Add("$ContainerName contains a malformed PE image: $($Entry.FullName).")
        return
    }

    $machine = [BitConverter]::ToUInt16($bytes, $peOffset + 4)
    if ($machine -ne $expectedPeMachine) {
        $failures.Add(("{0} contains {1} with PE machine 0x{2:X4}; expected 0x{3:X4} for {4}." -f
            $ContainerName, $Entry.FullName, $machine, $expectedPeMachine, $Architecture))
    }
}

$portablePath = Join-Path $dist "CF-Clock-$Version-$Architecture-portable.zip"
if (-not (Test-Path -LiteralPath $portablePath)) { $failures.Add('Portable ZIP is missing.') }
else {
    $archive = [IO.Compression.ZipFile]::OpenRead($portablePath)
    try {
        $names = @($archive.Entries | ForEach-Object FullName)
        foreach ($required in @('CFClock.exe', 'CFClock.Broker.exe', 'LICENSE', 'THIRD_PARTY_NOTICES.md', 'PORTABLE_README.txt')) {
            if ($required -notin $names) { $failures.Add("Portable ZIP is missing $required.") }
        }
        if (@($names | Where-Object { $_ -like 'ThirdPartyLicenses/*' }).Count -lt 5) {
            $failures.Add('Portable ZIP does not contain the expected third-party license set.')
        }
        if ($names -match '\.(pdb|lib|exp)$' -or $names -match 'CFClock.Core.Tests') {
            $failures.Add('Portable ZIP contains developer or test artifacts.')
        }
        foreach ($executable in @('CFClock.exe', 'CFClock.Broker.exe')) {
            $entry = $archive.GetEntry($executable)
            if ($entry) { Test-PeMachine -Entry $entry -ContainerName 'Portable ZIP' }
        }
    }
    finally { $archive.Dispose() }
}

$msix = Get-ChildItem -LiteralPath $dist -Filter "CF-Clock-$Version-$Architecture*.msix" -File | Select-Object -First 1
if (-not $msix) { $failures.Add('MSIX artifact is missing.') }
else {
    if ($msix.Name -like '*.unsigned.msix' -and -not $AllowUnsigned) {
        $failures.Add('The MSIX is explicitly unsigned.')
    }
    $archive = [IO.Compression.ZipFile]::OpenRead($msix.FullName)
    try {
        $names = @($archive.Entries | ForEach-Object FullName)
        foreach ($required in @('AppxManifest.xml', 'CFClock.exe', 'CFClock.Broker.exe', 'Assets/Square44x44Logo.png', 'Assets/Square150x150Logo.png')) {
            if ($required -notin $names) { $failures.Add("MSIX is missing $required.") }
        }
        foreach ($executable in @('CFClock.exe', 'CFClock.Broker.exe')) {
            $entry = $archive.GetEntry($executable)
            if ($entry) { Test-PeMachine -Entry $entry -ContainerName 'MSIX' }
        }
        $manifestEntry = $archive.GetEntry('AppxManifest.xml')
        if ($manifestEntry) {
            $reader = [IO.StreamReader]::new($manifestEntry.Open())
            try { [xml]$manifest = $reader.ReadToEnd() } finally { $reader.Dispose() }
            $identity = $manifest.Package.Identity
            if ([string]$identity.Version -ne $Version -or [string]$identity.ProcessorArchitecture -ne $Architecture) {
                $failures.Add('MSIX identity version or architecture does not match the requested release.')
            }
            if ([string]$manifest.Package.Dependencies.TargetDeviceFamily.MinVersion -ne '10.0.17763.0') {
                $failures.Add('MSIX minimum Windows version is not 10.0.17763.0.')
            }
            if ($manifest.OuterXml -notmatch 'windows.startupTask') {
                $failures.Add('MSIX does not declare the opt-in startup task.')
            }
        }
    }
    finally { $archive.Dispose() }
}

$sbomPath = Join-Path $dist "CF-Clock-$Version-$Architecture.spdx.json"
if (-not (Test-Path -LiteralPath $sbomPath)) { $failures.Add('SPDX SBOM is missing.') }
else {
    $sbom = Get-Content -LiteralPath $sbomPath -Raw | ConvertFrom-Json
    if ($sbom.spdxVersion -ne 'SPDX-2.3' -or $sbom.dataLicense -ne 'CC0-1.0') {
        $failures.Add('SBOM does not identify SPDX 2.3 with the required document data license.')
    }
    if (@($sbom.packages | Where-Object name -like 'cfclock.*').Count -gt 0) {
        $failures.Add('SBOM incorrectly lists internal project references as external packages.')
    }
}

if ($failures.Count -gt 0) { throw ($failures -join [Environment]::NewLine) }
Write-Output "Release artifact audit passed for CF-Clock $Version $Architecture."
