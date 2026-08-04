# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param(
    [string]$BuildDirectory = (Join-Path (Split-Path -Parent $PSScriptRoot) 'artifacts\bin\x64\Debug')
)

$ErrorActionPreference = 'Stop'

function Measure-CFClockProcess {
    param(
        [string]$Name,
        [string]$Executable,
        [double]$WorkingSetBudgetMb,
        [double]$CpuBudgetPercent,
        [bool]$WaitForWindow
    )

    $process = $null
    try {
        $watch = [Diagnostics.Stopwatch]::StartNew()
        $process = Start-Process -FilePath $Executable -PassThru
        $startupMs = 0
        if ($WaitForWindow) {
            while (-not $process.HasExited -and $process.MainWindowHandle -eq 0 -and $watch.ElapsedMilliseconds -lt 10000) {
                Start-Sleep -Milliseconds 100
                $process.Refresh()
            }
            $startupMs = $watch.ElapsedMilliseconds
        }
        else {
            Start-Sleep -Milliseconds 1500
        }

        if ($process.HasExited) {
            throw "$Name exited before the idle sample (exit code $($process.ExitCode))."
        }

        $process.Refresh()
        $cpuStart = $process.TotalProcessorTime
        $sampleWatch = [Diagnostics.Stopwatch]::StartNew()
        Start-Sleep -Seconds 5
        $process.Refresh()
        $sampleWatch.Stop()
        $cpuSeconds = ($process.TotalProcessorTime - $cpuStart).TotalSeconds
        $cpuPercent = 100.0 * $cpuSeconds / ($sampleWatch.Elapsed.TotalSeconds * [Environment]::ProcessorCount)
        $workingSetMb = $process.WorkingSet64 / 1MB

        if ($workingSetMb -gt $WorkingSetBudgetMb) {
            throw "$Name working set $([math]::Round($workingSetMb, 2)) MB exceeds $WorkingSetBudgetMb MB."
        }
        if ($cpuPercent -gt $CpuBudgetPercent) {
            throw "$Name idle CPU $([math]::Round($cpuPercent, 3))% exceeds $CpuBudgetPercent%."
        }
        if ($WaitForWindow -and ($process.MainWindowHandle -eq 0 -or $startupMs -gt 3000)) {
            throw "$Name did not expose a window within the 3000 ms startup budget (observed $startupMs ms)."
        }

        [pscustomobject]@{
            Process = $Name
            StartupMs = if ($WaitForWindow) { $startupMs } else { $null }
            WorkingSetMb = [math]::Round($workingSetMb, 2)
            IdleCpuPercent = [math]::Round($cpuPercent, 3)
            WorkingSetBudgetMb = $WorkingSetBudgetMb
            IdleCpuBudgetPercent = $CpuBudgetPercent
        }
    }
    finally {
        if ($null -ne $process -and -not $process.HasExited) {
            Stop-Process -Id $process.Id
            $process.WaitForExit(5000) | Out-Null
        }
    }
}

$appPath = Join-Path $BuildDirectory 'CFClock.exe'
$brokerPath = Join-Path $BuildDirectory 'CFClock.Broker.exe'
if (-not (Test-Path -LiteralPath $appPath) -or -not (Test-Path -LiteralPath $brokerPath)) {
    throw "Build outputs are missing from $BuildDirectory."
}

$results = @(
    Measure-CFClockProcess -Name 'CFClock.App' -Executable $appPath -WorkingSetBudgetMb 150 -CpuBudgetPercent 1.0 -WaitForWindow $true
    Measure-CFClockProcess -Name 'CFClock.Broker' -Executable $brokerPath -WorkingSetBudgetMb 25 -CpuBudgetPercent 0.5 -WaitForWindow $false
)
$results | Format-Table -AutoSize
