# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'
$englishPath = Join-Path $RepositoryRoot 'src\CFClock.App\Strings\en-US\Resources.resw'
$spanishPath = Join-Path $RepositoryRoot 'src\CFClock.App\Strings\es-ES\Resources.resw'
$xamlPath = Join-Path $RepositoryRoot 'src\CFClock.App\MainWindow.xaml'

function Get-ResourceKeys([string]$Path) {
    [xml]$document = Get-Content -LiteralPath $Path -Raw
    $keys = @($document.root.data | ForEach-Object { [string]$_.name })
    $duplicates = @($keys | Group-Object | Where-Object Count -gt 1 | ForEach-Object Name)
    if ($duplicates.Count -gt 0) {
        throw "Duplicate resource keys in $Path`: $($duplicates -join ', ')"
    }
    return $keys
}

$english = @(Get-ResourceKeys $englishPath)
$spanish = @(Get-ResourceKeys $spanishPath)
$missingSpanish = @($english | Where-Object { $_ -notin $spanish })
$missingEnglish = @($spanish | Where-Object { $_ -notin $english })
if ($missingSpanish.Count -gt 0 -or $missingEnglish.Count -gt 0) {
    throw "Resource-key mismatch. Missing es-ES: $($missingSpanish -join ', '); missing en-US: $($missingEnglish -join ', ')"
}

[xml]$xaml = Get-Content -LiteralPath $xamlPath -Raw
$uidNamespace = 'http://schemas.microsoft.com/winfx/2006/xaml'
$uids = @(
    $xaml.SelectNodes('//*') |
        ForEach-Object { $_.GetAttribute('Uid', $uidNamespace) } |
        Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
        Sort-Object -Unique
)
$unmapped = @($uids | Where-Object {
    $prefix = "$_."
    -not ($english | Where-Object { $_.StartsWith($prefix, [StringComparison]::Ordinal) } | Select-Object -First 1)
})
if ($unmapped.Count -gt 0) {
    throw "x:Uid values without resources: $($unmapped -join ', ')"
}

Write-Output "Localization audit passed: $($english.Count) matching keys and $($uids.Count) mapped x:Uid values."
