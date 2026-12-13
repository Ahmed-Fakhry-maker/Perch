param([string]$Path = 'build/Perch.exe')
$ErrorActionPreference = 'Stop'
$bytes = [IO.File]::ReadAllBytes((Resolve-Path $Path))
$pe = [BitConverter]::ToInt32($bytes, 0x3C)
$flags = [BitConverter]::ToUInt16($bytes, $pe + 24 + 70)
$required = [ordered]@{ 'high-entropy ASLR' = 0x20; 'ASLR' = 0x40; 'DEP' = 0x100; 'Control Flow Guard' = 0x4000 }
foreach ($entry in $required.GetEnumerator()) {
    if (-not ($flags -band $entry.Value)) { throw "Release is missing $($entry.Key)." }
}
$config = (& dumpbin /nologo /loadconfig $Path) -join "`n"
if ($config -notmatch '(?m)^\s*0800 Dependent Load Flag') { throw 'Release must load imported DLLs from System32 only.' }
Write-Output 'PASS: ASLR, DEP, Control Flow Guard and System32-only DLL loading.'
