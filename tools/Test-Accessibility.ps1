# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [string]$RepositoryRoot = (Split-Path -Parent $PSScriptRoot)
)

$ErrorActionPreference = 'Stop'
$xamlPath = Join-Path $RepositoryRoot 'src\CFClock.App\MainWindow.xaml'
[xml]$xaml = Get-Content -LiteralPath $xamlPath -Raw
$namespace = New-Object System.Xml.XmlNamespaceManager($xaml.NameTable)
$namespace.AddNamespace('p', 'http://schemas.microsoft.com/winfx/2006/xaml/presentation')

$failures = [System.Collections.Generic.List[string]]::new()
$buttons = @($xaml.SelectNodes('//p:Button', $namespace))
foreach ($button in $buttons) {
    $content = $button.GetAttribute('Content')
    $automationName = $button.GetAttribute('AutomationProperties.Name')
    if ([string]::IsNullOrWhiteSpace($content) -and [string]::IsNullOrWhiteSpace($automationName)) {
        $failures.Add('A button has neither visible content nor an automation name.')
    }
}

$pageTitles = @($xaml.SelectNodes("//p:TextBlock[contains(@Style, 'TitleTextBlockStyle')]", $namespace))
foreach ($title in $pageTitles) {
    if ($title.GetAttribute('AutomationProperties.HeadingLevel') -ne 'Level1') {
        $failures.Add("Page title '$($title.GetAttribute('Text'))' is not exposed as a level-one heading.")
    }
}

if ($xaml.OuterXml -match 'IsTextScaleFactorEnabled="False"') {
    $failures.Add('Text scaling is explicitly disabled.')
}
if ($xaml.OuterXml -match '<Storyboard|<DoubleAnimation|<ColorAnimation') {
    $failures.Add('Decorative XAML animation requires a reduced-motion gate.')
}

if ($failures.Count -gt 0) {
    throw ($failures -join [Environment]::NewLine)
}

Write-Output "Accessibility structure audit passed: $($buttons.Count) named buttons and $($pageTitles.Count) semantic page headings."
