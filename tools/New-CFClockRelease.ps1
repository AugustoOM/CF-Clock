# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidatePattern('^\d+\.\d+\.\d+\.\d+$')]
    [string]$Version,

    [Parameter(Mandatory)]
    [ValidateSet('x64', 'arm64')]
    [string]$Architecture,

    [string]$Publisher = 'CN=CF-Clock Development',
    [string]$CertificatePath,
    [string]$TimestampUrl = 'http://timestamp.digicert.com',
    [string]$BaseUri,
    [switch]$AllowDirty,
    [switch]$SkipSourceArchive
)

$ErrorActionPreference = 'Stop'
$repositoryRoot = Split-Path -Parent $PSScriptRoot
$artifactsRoot = Join-Path $repositoryRoot 'artifacts'
$releaseRoot = Join-Path $artifactsRoot "release\$Version\$Architecture"
$workRoot = Join-Path $releaseRoot 'work'
$buildRoot = Join-Path $workRoot 'build'
$portableRoot = Join-Path $workRoot 'portable'
$msixRoot = Join-Path $workRoot 'msix'
$assetsRoot = Join-Path $workRoot 'assets'
$distRoot = Join-Path $releaseRoot 'dist'

function Reset-GeneratedDirectory([string]$Path) {
    $absoluteArtifacts = [IO.Path]::GetFullPath($artifactsRoot).TrimEnd('\') + '\'
    $absolutePath = [IO.Path]::GetFullPath($Path)
    if (-not $absolutePath.StartsWith($absoluteArtifacts, [StringComparison]::OrdinalIgnoreCase) -or
        $absolutePath.TrimEnd('\') -eq $absoluteArtifacts.TrimEnd('\')) {
        throw "Refusing to reset a path outside the artifacts tree: $absolutePath"
    }
    if (Test-Path -LiteralPath $absolutePath) {
        Remove-Item -LiteralPath $absolutePath -Recurse -Force
    }
    New-Item -ItemType Directory -Path $absolutePath -Force | Out-Null
}

function Find-WindowsSdkTool([string]$Name) {
    $binRoot = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'
    $tool = Get-ChildItem -LiteralPath $binRoot -Recurse -Filter $Name -ErrorAction SilentlyContinue |
        Where-Object FullName -match '[\\/]x64[\\/]' |
        Sort-Object FullName -Descending |
        Select-Object -First 1
    if (-not $tool) { throw "$Name was not found in the Windows SDK." }
    return $tool.FullName
}

function Invoke-Checked([string]$FilePath, [string[]]$Arguments) {
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$([IO.Path]::GetFileName($FilePath)) failed with exit code $LASTEXITCODE."
    }
}

function New-PackageAssets {
    Reset-GeneratedDirectory $assetsRoot
    $browserCandidates = @(
        'C:\Program Files\Google\Chrome\Application\chrome.exe',
        'C:\Program Files (x86)\Google\Chrome\Application\chrome.exe',
        'C:\Program Files\Microsoft\Edge\Application\msedge.exe',
        'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe'
    )
    $browser = $browserCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (-not $browser) { throw 'Chrome or Edge is required to rasterize the repository SVG identity.' }

    $svgPath = (Resolve-Path (Join-Path $repositoryRoot 'assets\brand\cfclock.svg')).Path
    $svgUri = ([Uri]$svgPath).AbsoluteUri
    $htmlPath = Join-Path $assetsRoot 'render.html'
    $html = '<!doctype html><html><head><style>html,body{margin:0;width:100%;height:100%;overflow:hidden;background:transparent}img{display:block;width:100vw;height:100vh}</style></head><body><img src="' + $svgUri + '"></body></html>'
    Set-Content -LiteralPath $htmlPath -Value $html -Encoding utf8
    $htmlUri = ([Uri]$htmlPath).AbsoluteUri
    $profilePath = Join-Path $assetsRoot 'browser-profile'

    $masterSize = 512
    $masterPath = Join-Path $assetsRoot 'master.png'
    $arguments = @(
        '--headless=new', '--disable-gpu', '--hide-scrollbars', '--no-first-run',
        '--no-default-browser-check', '--default-background-color=00000000',
        "--user-data-dir=$profilePath", "--window-size=$masterSize,$masterSize",
        '--force-device-scale-factor=1', "--screenshot=$masterPath", $htmlUri
    )
    $process = Start-Process -FilePath $browser -ArgumentList $arguments -Wait -PassThru -WindowStyle Hidden
    if ($process.ExitCode -ne 0 -or -not (Test-Path -LiteralPath $masterPath)) {
        throw 'Failed to render the package icon master image.'
    }

    Add-Type -AssemblyName System.Drawing
    $master = [Drawing.Bitmap]::FromFile($masterPath)
    $specifications = @(
        @{ Name = 'Square44x44Logo.png'; Size = 44 },
        @{ Name = 'StoreLogo.png'; Size = 50 },
        @{ Name = 'Square150x150Logo.png'; Size = 150 }
    )
    try {
        foreach ($specification in $specifications) {
            $output = Join-Path $assetsRoot $specification.Name
            $bitmap = [Drawing.Bitmap]::new($specification.Size, $specification.Size, [Drawing.Imaging.PixelFormat]::Format32bppArgb)
            $graphics = [Drawing.Graphics]::FromImage($bitmap)
            try {
                $graphics.CompositingMode = [Drawing.Drawing2D.CompositingMode]::SourceCopy
                $graphics.CompositingQuality = [Drawing.Drawing2D.CompositingQuality]::HighQuality
                $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
                $graphics.SmoothingMode = [Drawing.Drawing2D.SmoothingMode]::HighQuality
                $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::HighQuality
                $graphics.DrawImage($master, 0, 0, $specification.Size, $specification.Size)
                $bitmap.Save($output, [Drawing.Imaging.ImageFormat]::Png)
            }
            finally {
                $graphics.Dispose()
                $bitmap.Dispose()
            }

            $rendered = [Drawing.Bitmap]::FromFile($output)
            try {
                $contentSamples = 0
                $step = [Math]::Max(1, [int]($specification.Size / 16))
                for ($x = 0; $x -lt $rendered.Width; $x += $step) {
                    for ($y = 0; $y -lt $rendered.Height; $y += $step) {
                        if ($rendered.GetPixel($x, $y).A -gt 0) { $contentSamples++ }
                    }
                }
                if ($rendered.Width -ne $specification.Size -or $rendered.Height -ne $specification.Size -or $contentSamples -lt 16) {
                    throw "$($specification.Name) is blank or has invalid dimensions."
                }
            }
            finally { $rendered.Dispose() }
        }
    }
    finally {
        $master.Dispose()
        Remove-Item -LiteralPath $masterPath -Force
    }
}

function New-SpdxDocument([string]$OutputPath) {
    $lock = Get-Content -LiteralPath (Join-Path $repositoryRoot 'packages.lock.json') -Raw | ConvertFrom-Json
    $target = $lock.dependencies.PSObject.Properties | Select-Object -First 1
    $components = @($target.Value.PSObject.Properties | Where-Object { $_.Value.type -ne 'Project' } | Sort-Object Name)
    $packages = [System.Collections.Generic.List[object]]::new()
    $relationships = [System.Collections.Generic.List[object]]::new()
    $packages.Add([ordered]@{
        name = 'CF-Clock'; SPDXID = 'SPDXRef-Package-CFClock'; versionInfo = $Version
        downloadLocation = 'NOASSERTION'; filesAnalyzed = $false
        licenseConcluded = 'GPL-3.0-only'; licenseDeclared = 'GPL-3.0-only'; copyrightText = 'NOASSERTION'
    })
    foreach ($component in $components) {
        $safeId = $component.Name -replace '[^A-Za-z0-9.-]', '-'
        $spdxId = "SPDXRef-Package-$safeId"
        $resolved = [string]$component.Value.resolved
        $packages.Add([ordered]@{
            name = $component.Name; SPDXID = $spdxId; versionInfo = $resolved
            downloadLocation = "https://www.nuget.org/packages/$($component.Name)/$resolved"
            filesAnalyzed = $false; licenseConcluded = 'NOASSERTION'; licenseDeclared = 'NOASSERTION'
            copyrightText = 'NOASSERTION'
            externalRefs = @([ordered]@{
                referenceCategory = 'PACKAGE-MANAGER'; referenceType = 'purl'
                referenceLocator = "pkg:nuget/$([Uri]::EscapeDataString($component.Name))@$resolved"
            })
            annotations = @([ordered]@{
                annotationType = 'OTHER'; annotator = 'Tool: CF-Clock release script'
                annotationDate = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
                comment = "NuGet lock contentHash: $($component.Value.contentHash); dependency type: $($component.Value.type)"
            })
        })
        $relationships.Add([ordered]@{
            spdxElementId = 'SPDXRef-Package-CFClock'; relationshipType = 'DEPENDS_ON'; relatedSpdxElement = $spdxId
        })
    }
    $commit = (& git -C $repositoryRoot rev-parse HEAD).Trim()
    $document = [ordered]@{
        spdxVersion = 'SPDX-2.3'; dataLicense = 'CC0-1.0'; SPDXID = 'SPDXRef-DOCUMENT'
        name = "CF-Clock-$Version-$Architecture"
        documentNamespace = "https://cf-clock.invalid/spdx/$Version/$Architecture/$commit"
        creationInfo = [ordered]@{
            created = [DateTime]::UtcNow.ToString('yyyy-MM-ddTHH:mm:ssZ')
            creators = @('Tool: CF-Clock release script')
        }
        packages = $packages; relationships = $relationships
    }
    $document | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $OutputPath -Encoding utf8
}

function Copy-ThirdPartyLicenses([string]$Destination) {
    $licenseDestination = Join-Path $Destination 'ThirdPartyLicenses'
    New-Item -ItemType Directory -Path $licenseDestination -Force | Out-Null
    $lock = Get-Content -LiteralPath (Join-Path $repositoryRoot 'packages.lock.json') -Raw | ConvertFrom-Json
    $target = $lock.dependencies.PSObject.Properties | Select-Object -First 1
    $components = @($target.Value.PSObject.Properties | Where-Object { $_.Value.type -ne 'Project' })
    foreach ($component in $components) {
        $version = [string]$component.Value.resolved
        $packageRoot = Join-Path $repositoryRoot "packages\$($component.Name.ToLowerInvariant())\$version"
        $nuspecPath = Get-ChildItem -LiteralPath $packageRoot -Filter *.nuspec -File -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $nuspecPath) { continue }
        [xml]$nuspec = Get-Content -LiteralPath $nuspecPath.FullName -Raw
        $licenseName = [string]$nuspec.package.metadata.license.'#text'
        if ([string]::IsNullOrWhiteSpace($licenseName)) { continue }
        $licensePath = Join-Path $packageRoot $licenseName
        if (Test-Path -LiteralPath $licensePath) {
            $safeName = ($component.Name + '-' + $version + '-' + [IO.Path]::GetFileName($licenseName)) -replace '[^A-Za-z0-9._-]', '-'
            Copy-Item -LiteralPath $licensePath -Destination (Join-Path $licenseDestination $safeName)
        }
    }
}

$dirty = @(& git -C $repositoryRoot status --porcelain)
if ($dirty.Count -gt 0 -and -not $AllowDirty) {
    throw 'The release tree is dirty. Commit intended changes or use -AllowDirty for a non-production validation build.'
}
if ($dirty.Count -gt 0 -and -not $SkipSourceArchive) {
    throw 'A source archive represents HEAD only. Use a clean tree or combine -AllowDirty with -SkipSourceArchive.'
}

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$msbuild = & $vswhere -latest -products * -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | Select-Object -First 1
if (-not $msbuild) { throw 'MSBuild was not found.' }
$makeappx = Find-WindowsSdkTool 'makeappx.exe'
$signtool = Find-WindowsSdkTool 'signtool.exe'
$msbuildPlatform = if ($Architecture -eq 'arm64') { 'ARM64' } else { 'x64' }
$runtimeIdentifier = "win10-$Architecture"

Reset-GeneratedDirectory $releaseRoot
New-Item -ItemType Directory -Path $buildRoot, $portableRoot, $msixRoot, $distRoot -Force | Out-Null

$commonBuildArguments = @(
    '/restore', '/m:1', '/p:Configuration=Release', "/p:Platform=$msbuildPlatform",
    '/p:WindowsAppSDKSelfContained=true', "/p:RuntimeIdentifier=$runtimeIdentifier",
    "/p:OutDir=$buildRoot\",
    "/p:CFClockReleaseIntermediateRoot=$workRoot\obj",
    '/v:minimal'
)
if ($Architecture -eq 'x64') {
    $testArguments = @('/restore', '/m:1', '/p:Configuration=Release', '/p:Platform=x64', '/v:minimal')
    Invoke-Checked $msbuild (@((Join-Path $repositoryRoot 'tests\CFClock.Core.Tests\CFClock.Core.Tests.vcxproj')) + $testArguments)
    Invoke-Checked (Join-Path $repositoryRoot 'artifacts\bin\x64\Release\CFClock.Core.Tests.exe') @()
}
Invoke-Checked $msbuild (@((Join-Path $repositoryRoot 'src\CFClock.App\CFClock.App.vcxproj')) + $commonBuildArguments)
Invoke-Checked $msbuild (@((Join-Path $repositoryRoot 'src\CFClock.Broker\CFClock.Broker.vcxproj')) + $commonBuildArguments)
if ($Architecture -eq 'x64') {
    Invoke-Checked (Join-Path $buildRoot 'CFClock.Broker.exe') @('--protocol-self-test')
}

$runtimeExtensions = @('.dll', '.exe', '.pri', '.xbf', '.winmd', '.json')
Get-ChildItem -LiteralPath $buildRoot -File |
    Where-Object { $_.Extension.ToLowerInvariant() -in $runtimeExtensions -and $_.Name -ne 'CFClock.Core.Tests.exe' } |
    Copy-Item -Destination $portableRoot
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'LICENSE') -Destination $portableRoot
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'THIRD_PARTY_NOTICES.md') -Destination $portableRoot
Copy-Item -LiteralPath (Join-Path $repositoryRoot 'packaging\PORTABLE_README.txt') -Destination $portableRoot
Copy-ThirdPartyLicenses $portableRoot

$portableName = "CF-Clock-$Version-$Architecture-portable.zip"
$portablePath = Join-Path $distRoot $portableName
Compress-Archive -Path (Join-Path $portableRoot '*') -DestinationPath $portablePath -CompressionLevel Optimal

New-PackageAssets
Copy-Item -Path (Join-Path $portableRoot '*') -Destination $msixRoot -Recurse
$msixAssets = Join-Path $msixRoot 'Assets'
New-Item -ItemType Directory -Path $msixAssets -Force | Out-Null
Get-ChildItem -LiteralPath $assetsRoot -Filter *.png | Copy-Item -Destination $msixAssets

$manifest = Get-Content -LiteralPath (Join-Path $repositoryRoot 'packaging\AppxManifest.template.xml') -Raw
$manifest = $manifest.Replace('__VERSION__', $Version).
    Replace('__ARCHITECTURE__', $Architecture).
    Replace('__PUBLISHER__', [Security.SecurityElement]::Escape($Publisher))
Set-Content -LiteralPath (Join-Path $msixRoot 'AppxManifest.xml') -Value $manifest -Encoding utf8

$unsignedSuffix = if ($CertificatePath) { '' } else { '.unsigned' }
$msixName = "CF-Clock-$Version-$Architecture$unsignedSuffix.msix"
$msixPath = Join-Path $distRoot $msixName
Invoke-Checked $makeappx @('pack', '/d', $msixRoot, '/p', $msixPath, '/o')

if ($CertificatePath) {
    $resolvedCertificate = (Resolve-Path -LiteralPath $CertificatePath).Path
    $signArguments = @('sign', '/fd', 'SHA256', '/f', $resolvedCertificate)
    $certificatePassword = [Environment]::GetEnvironmentVariable('CFCLOCK_CERT_PASSWORD')
    if (-not [string]::IsNullOrEmpty($certificatePassword)) { $signArguments += @('/p', $certificatePassword) }
    if (-not [string]::IsNullOrWhiteSpace($TimestampUrl)) { $signArguments += @('/tr', $TimestampUrl, '/td', 'SHA256') }
    $signArguments += $msixPath
    Invoke-Checked $signtool $signArguments
    Invoke-Checked $signtool @('verify', '/pa', '/v', $msixPath)
}

if (-not [string]::IsNullOrWhiteSpace($BaseUri)) {
    if (-not $CertificatePath) { throw 'An .appinstaller feed requires a signed MSIX; provide -CertificatePath.' }
    $base = $BaseUri.TrimEnd('/')
    $appInstallerName = "CF-Clock-$Version-$Architecture.appinstaller"
    $appInstaller = Get-Content -LiteralPath (Join-Path $repositoryRoot 'packaging\CF-Clock.appinstaller.template') -Raw
    $appInstaller = $appInstaller.Replace('__VERSION__', $Version).
        Replace('__ARCHITECTURE__', $Architecture).
        Replace('__PUBLISHER__', [Security.SecurityElement]::Escape($Publisher)).
        Replace('__APPINSTALLER_URI__', "$base/$appInstallerName").
        Replace('__PACKAGE_URI__', "$base/$msixName")
    Set-Content -LiteralPath (Join-Path $distRoot $appInstallerName) -Value $appInstaller -Encoding utf8
}

$sbomPath = Join-Path $distRoot "CF-Clock-$Version-$Architecture.spdx.json"
New-SpdxDocument $sbomPath
if (-not $SkipSourceArchive) {
    $sourcePath = Join-Path $distRoot "CF-Clock-$Version-source.zip"
    Invoke-Checked 'git' @('-C', $repositoryRoot, 'archive', '--format=zip', "--prefix=CF-Clock-$Version-source/", '-o', $sourcePath, 'HEAD')
}

$releaseMetadata = [ordered]@{
    name = 'CF-Clock'; version = $Version; architecture = $Architecture
    minimumWindowsVersion = '10.0.17763.0'; license = 'GPL-3.0-only'
    commit = (& git -C $repositoryRoot rev-parse HEAD).Trim()
    signed = [bool]$CertificatePath; publisher = $Publisher
    portableSelfContained = $true; msixSelfContained = $true
}
$releaseMetadata | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $distRoot 'release-manifest.json') -Encoding utf8

$checksumLines = Get-ChildItem -LiteralPath $distRoot -File |
    Where-Object Name -ne 'SHA256SUMS.txt' |
    Sort-Object Name |
    ForEach-Object { $hash = Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256; "$($hash.Hash.ToLowerInvariant())  $($_.Name)" }
Set-Content -LiteralPath (Join-Path $distRoot 'SHA256SUMS.txt') -Value $checksumLines -Encoding ascii

Write-Output "Release artifacts: $distRoot"
Get-ChildItem -LiteralPath $distRoot -File | Select-Object Name, Length | Sort-Object Name
