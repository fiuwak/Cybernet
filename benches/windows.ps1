# Run in Windows PowerShell with a running CyberNet session. No network calls.
param([ValidateRange(1,3600)][int]$Seconds=30)
$ErrorActionPreference = 'Stop'
$root = @(Get-Process -Name CyberNet | Where-Object { $_.MainWindowHandle -ne 0 })
if ($root.Count -ne 1) {throw 'Start exactly one visible CyberNet window first.'}
$main=$root[0].Id
function Get-CyberNetSample {
    $items = @(Get-CimInstance Win32_Process)
    $ids = @($main)
    do {
        $children = @($items | Where-Object { ($ids -contains $_.ParentProcessId) -and ($ids -notcontains $_.ProcessId) } | ForEach-Object { $_.ProcessId })
        $ids += $children
    } while ($children.Count)
    $active = @(Get-Process -Id $ids -ErrorAction SilentlyContinue)
    if ($active.Id -notcontains $main) {throw 'CyberNet exited.'}
    $gpu = $null
    try {
        $engines = @(Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine -ErrorAction Stop)
        $matchesApp = @($engines | Where-Object { $_.Name -match '^pid_(\d+)_' -and ($ids -contains [int]$Matches[1]) })
        if ($matchesApp.Count) { $gpu = ($matchesApp | Measure-Object UtilizationPercentage -Sum).Sum }
    } catch { $gpu = $null }
    [pscustomobject]@{
        Time = [DateTime]::UtcNow
        Pids = (($active.Id | Sort-Object) -join ',')
        WorkingSetMiB = [math]::Round(($active | Measure-Object WorkingSet64 -Sum).Sum / 1MB, 2)
        PrivateMiB = [math]::Round(($active | Measure-Object PrivateMemorySize64 -Sum).Sum / 1MB, 2)
        CpuSeconds = ($active | Measure-Object CPU -Sum).Sum
        GpuEnginePercentSum = $gpu
    }
}
$before=Get-CyberNetSample
Start-Sleep -Seconds $Seconds
$after=Get-CyberNetSample
$before
$after
if ($before.Pids -eq $after.Pids) {
    $pct=100*($after.CpuSeconds-$before.CpuSeconds)/($after.Time-$before.Time).TotalSeconds
    Write-Output ("CPU, one core = 100%: {0:N3}%" -f $pct)
} else {
    Write-Warning 'Process set changed. Repeat for a stable session.'
}
