param([switch]$Test, [switch]$Package, [switch]$Installer)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force -Path 'build/obj' | Out-Null
    if (-not $env:VSCMD_VER -or $env:VSCMD_ARG_TGT_ARCH -ne 'x64') {
        $locator = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
        if (-not (Test-Path $locator)) { throw 'Install Visual Studio 2022 with the "Desktop development with C++" workload.' }
        $studio = & $locator -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if (-not $studio) { throw 'Visual Studio is missing the "Desktop development with C++" workload.' }
        cmd /c "`"$studio\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
            if ($_ -match '^([^=]+)=(.*)$') { Set-Item -LiteralPath "env:$($Matches[1])" -Value $Matches[2] }
        }
    }
    function Invoke-Tool([string]$Name, [string[]]$Arguments) {
        & $Name @Arguments | Out-Host
        if ($LASTEXITCODE -ne 0) { throw "$Name failed." }
    }
    Invoke-Tool 'rc' @('/nologo', '/Iresources', '/fobuild/app.res', 'resources/app.rc')
    # At most four files compile at once. With one job per core, the WinRT headers failed to compile (C1070) on a busy machine.
    $jobs = [Math]::Max(1, [Math]::Min(4, [Environment]::ProcessorCount))
    $compile = @('/nologo', '/std:c++14', '/O2', '/Gy', "/MP$jobs", '/EHsc', '/W3', '/WX', '/wd4244', '/wd4267', '/wd4312', '/utf-8', '/MT', '/guard:cf',
        '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/D_WIN32_WINNT=0x0A00', '/D_CRT_SECURE_NO_WARNINGS', '/D_WINSOCK_DEPRECATED_NO_WARNINGS',
        '/I.', '/FIsrc/platform/prelude.h', '/Fobuild/obj/')
    # ASLR, DEP and CFG. DEPENDENTLOADFLAG:0x800 resolves imported DLLs from System32 only,
    # so a DLL planted beside Perch.exe is never loaded, including by the elevated clock helper.
    $link = @('/nologo', '/MANIFEST:NO', '/DYNAMICBASE', '/HIGHENTROPYVA', '/NXCOMPAT', '/guard:cf', '/CETCOMPAT', '/DEPENDENTLOADFLAG:0x800', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO',
        'comctl32.lib', 'dwmapi.lib', 'comdlg32.lib', 'gdiplus.lib', 'gdi32.lib', 'user32.lib', 'shell32.lib', 'ole32.lib', 'uuid.lib', 'uxtheme.lib', 'advapi32.lib', 'ws2_32.lib', 'winmm.lib', 'imm32.lib', 'runtimeobject.lib', 'iphlpapi.lib', 'oleaut32.lib', 'build/app.res')
    $sources = Get-ChildItem src -Recurse -Filter *.cpp | Where-Object Name -ne 'main.cpp' | ForEach-Object FullName
    $tests = Get-ChildItem tests -Filter *_tests.cpp
    $units = @($sources) + (Resolve-Path 'src/main.cpp').Path
    if ($Test) { $units += $tests.FullName }
    Invoke-Tool 'cl' ($compile + @('/c') + $units)
    $objects = $sources | ForEach-Object { 'build/obj/' + [IO.Path]::GetFileNameWithoutExtension($_) + '.obj' }
    Invoke-Tool 'link' ($link + $objects + @('build/obj/main.obj', '/SUBSYSTEM:WINDOWS', '/OUT:build/Perch.exe'))
    Write-Output ('Built: ' + (Join-Path $PSScriptRoot 'build/Perch.exe'))
    if ($Test) {
        & ./tools/generate-umm-al-qura.ps1
        foreach ($item in $tests) {
            $name = $item.BaseName
            Invoke-Tool 'link' ($link + $objects + @("build/obj/$name.obj", '/SUBSYSTEM:CONSOLE', "/OUT:build/$name.exe"))
            [string[]]$arguments = if ($name -eq 'civil_calendar_tests') { @('build/ummalqura-reference.csv') } else { @() }
            & "./build/$name.exe" @arguments | Out-Host
            if ($LASTEXITCODE -ne 0) { throw "$name failed." }
        }
        & ./tools/verify-hardening.ps1 -Path build/Perch.exe
    }
    if ($Package) {
        $files = @{ 'build/Perch.exe' = 'Perch.exe'; 'resources/QUICKSTART.txt' = 'README.txt'; 'resources/THIRD_PARTY_NOTICES.txt' = 'THIRD_PARTY_NOTICES.txt' }
        foreach ($edition in 'Perch', 'Perch-Portable') {
            New-Item -ItemType Directory -Force -Path "dist/$edition" | Out-Null
            # Windows can rename a running program but not replace it. The running copy keeps working until it is closed.
            Remove-Item "dist/$edition/Perch-previous.exe" -Force -ErrorAction SilentlyContinue
            if ((Test-Path "dist/$edition/Perch.exe") -and -not (Test-Path "dist/$edition/Perch-previous.exe")) {
                Move-Item "dist/$edition/Perch.exe" "dist/$edition/Perch-previous.exe"
                Remove-Item "dist/$edition/Perch-previous.exe" -Force -ErrorAction SilentlyContinue
            }
            foreach ($entry in $files.GetEnumerator()) { Copy-Item -LiteralPath $entry.Key -Destination "dist/$edition/$($entry.Value)" -Force }
            # List release files explicitly: never include an existing data folder.
            $release = @($files.Values | ForEach-Object { "dist/$edition/$_" })
            if ($edition -eq 'Perch-Portable') {
                [IO.File]::WriteAllBytes((Join-Path $PSScriptRoot "dist/$edition/perch.portable"), [byte[]]@())
                $release += "dist/$edition/perch.portable"
            }
            # A virus scanner may hold a new executable for a moment.
            for ($try = 1; ; ++$try) {
                try { Compress-Archive -LiteralPath $release -DestinationPath "dist/$edition-Windows.zip" -Force -ErrorAction Stop; break }
                catch { if ($try -ge 10) { throw }; Start-Sleep -Seconds 2 }
            }
            Write-Output ('Packaged: ' + (Join-Path $PSScriptRoot "dist/$edition-Windows.zip"))
        }
    }
    if ($Installer) {
        # Goes to build/installer, not dist/, so an installer is never mistaken for a published one.
        $compiler = @("$env:LOCALAPPDATA/Programs", ${env:ProgramFiles(x86)}, $env:ProgramFiles) |
            ForEach-Object { Join-Path $_ 'Inno Setup 6/ISCC.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
        if (-not $compiler) { throw 'Install Inno Setup 6: winget install --id JRSoftware.InnoSetup -e --scope user' }
        Invoke-Tool $compiler @('/Qp', 'installer/Perch.iss')
        Write-Output ('Installer: ' + (Join-Path $PSScriptRoot 'build/installer/PerchSetup.exe'))
    }
} finally { Pop-Location }
