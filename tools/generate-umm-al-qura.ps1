param([string]$ReferencePath = 'build/ummalqura-reference.csv')
$ErrorActionPreference = 'Stop'
# Development-only oracle. The packaged native application has no .NET dependency.
$calendar = New-Object System.Globalization.UmAlQuraCalendar
$lines = New-Object System.Collections.Generic.List[string]
for ($year = 1318; $year -le 1500; $year++) {
    for ($month = 1; $month -le 12; $month++) {
        foreach ($day in @(1, $calendar.GetDaysInMonth($year, $month))) {
            $date = $calendar.ToDateTime($year, $month, $day, 0, 0, 0, 0)
            $lines.Add(('{0},{1},{2},{3},{4},{5}' -f $date.Year, $date.Month, $date.Day, $year, $month, $day))
        }
    }
}
[IO.File]::WriteAllLines((Join-Path (Get-Location) $ReferencePath), $lines)
Write-Output ('Umm al-Qura reference dates: ' + $lines.Count)
