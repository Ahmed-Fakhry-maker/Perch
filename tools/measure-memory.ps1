param(
    [Parameter(Mandatory=$true)][int]$ProcessId,
    [ValidateRange(1,1800)][int]$Seconds = 180,
    [string]$OutputPath = (Join-Path $PSScriptRoot '../build/memory-report.json')
)
$ErrorActionPreference = 'Stop'
$appProcess = Get-Process -Id $ProcessId
if ($appProcess.ProcessName -ne 'Perch') { throw 'Select a running Perch process.' }
$measuredExecutable = $appProcess.Path
$started = [DateTime]::UtcNow
$maxWorkingSet = 0L
$maxPrivateBytes = 0L
$lifetimePeak = 0L
$samples = 0
$firstWorkingSet = 0L
$initialCpu = $appProcess.TotalProcessorTime.TotalSeconds
do {
    $appProcess.Refresh()
    if ($appProcess.HasExited) { throw 'Perch exited during measurement.' }
    if ($samples -eq 0) { $firstWorkingSet = $appProcess.WorkingSet64 }
    $maxWorkingSet = [Math]::Max($maxWorkingSet, $appProcess.WorkingSet64)
    $maxPrivateBytes = [Math]::Max($maxPrivateBytes, $appProcess.PrivateMemorySize64)
    $lifetimePeak = [Math]::Max($lifetimePeak, $appProcess.PeakWorkingSet64)
    $samples++
    Start-Sleep -Milliseconds 250
} while (([DateTime]::UtcNow - $started).TotalSeconds -lt $Seconds)
$appProcess.Refresh()
$report = [ordered]@{
    measuredAtUtc = [DateTime]::UtcNow.ToString('o')
    processId = $ProcessId
    executablePath = $measuredExecutable
    executableSha256 = (Get-FileHash -LiteralPath $measuredExecutable -Algorithm SHA256).Hash
    durationSeconds = [Math]::Round(([DateTime]::UtcNow - $started).TotalSeconds, 2)
    samples = $samples
    firstWorkingSetBytes = $firstWorkingSet
    finalWorkingSetBytes = $appProcess.WorkingSet64
    maxSampledWorkingSetBytes = $maxWorkingSet
    lifetimePeakWorkingSetBytes = [Math]::Max($lifetimePeak,$appProcess.PeakWorkingSet64)
    maxPrivateCommittedBytes = $maxPrivateBytes
    cpuSecondsDuringMeasurement = [Math]::Round($appProcess.TotalProcessorTime.TotalSeconds - $initialCpu, 3)
    memoryLimitBytes = 50000000
    passed = ([Math]::Max($lifetimePeak,$appProcess.PeakWorkingSet64) -le 50000000)
}
$report | ConvertTo-Json | Set-Content -LiteralPath $OutputPath -Encoding utf8
$report | ConvertTo-Json
if (-not $report.passed) { throw 'The measured process exceeded the 50 MB ceiling.' }
