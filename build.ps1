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
    # Built for size: /O1 optimizes for small code, /Gw drops unused data, /GR- leaves out run-time type
    # information (nothing uses dynamic_cast or typeid). Exceptions stay on: the app reports errors with them.
    $compile = @('/nologo', '/std:c++14', '/O1', '/Gy', '/Gw', '/GR-', "/MP$jobs", '/EHsc', '/W3', '/WX', '/wd4244', '/wd4267', '/wd4312', '/utf-8', '/MT', '/guard:cf',
        '/DUNICODE', '/D_UNICODE', '/DNOMINMAX', '/D_WIN32_WINNT=0x0A00', '/D_CRT_SECURE_NO_WARNINGS', '/D_WINSOCK_DEPRECATED_NO_WARNINGS',
        '/I.', '/FIsrc/platform/prelude.h')
    # ASLR, DEP and CFG. DEPENDENTLOADFLAG:0x800 resolves imported DLLs from System32 only,
    # so a DLL planted beside Perch.exe is never loaded, including by the elevated clock helper.
    # The C runtime is linked statically except the Universal CRT, which is part of Windows 10 and later
    # (api-ms-win-crt-*.dll), so no Visual C++ redistributable is needed.
    $link = @('/nologo', '/MANIFEST:NO', '/DYNAMICBASE', '/HIGHENTROPYVA', '/NXCOMPAT', '/guard:cf', '/CETCOMPAT', '/DEPENDENTLOADFLAG:0x800', '/OPT:REF', '/OPT:ICF', '/INCREMENTAL:NO',
        '/NODEFAULTLIB:libucrt.lib', 'ucrt.lib',
        'comctl32.lib', 'dwmapi.lib', 'comdlg32.lib', 'gdiplus.lib', 'gdi32.lib', 'user32.lib', 'shell32.lib', 'ole32.lib', 'uuid.lib', 'uxtheme.lib', 'advapi32.lib', 'ws2_32.lib', 'winmm.lib', 'imm32.lib', 'runtimeobject.lib', 'iphlpapi.lib', 'oleaut32.lib', 'build/app.res')
    $sources = Get-ChildItem src -Recurse -Filter *.cpp | Where-Object Name -ne 'main.cpp' | ForEach-Object FullName
    $tests = Get-ChildItem tests -Filter *_tests.cpp
    # The release is optimized as a whole program (/GL, /LTCG), which drops code no caller reaches.
    # That makes each link slow, so the tests use a second, plain set of objects.
    Invoke-Tool 'cl' ($compile + @('/GL', '/Fobuild/obj/', '/c') + @($sources) + (Resolve-Path 'src/main.cpp').Path)
    $objects = $sources | ForEach-Object { 'build/obj/' + [IO.Path]::GetFileNameWithoutExtension($_) + '.obj' }
    Invoke-Tool 'link' ($link + $objects + @('/LTCG', 'build/obj/main.obj', '/SUBSYSTEM:WINDOWS', '/OUT:build/Perch.exe'))
    Write-Output ('Built: ' + (Join-Path $PSScriptRoot 'build/Perch.exe'))
    # Size budget: the build fails when Perch.exe grows past it. Raise it on purpose, in the same change.
    $budget = 4.8MB
    $size = (Get-Item 'build/Perch.exe').Length
    if ($size -gt $budget) { throw ('Perch.exe is {0:N0} bytes, over its budget of {1:N0}. Shrink it, or raise $budget in build.ps1.' -f $size, $budget) }
    Write-Output ('Size: {0:N0} bytes of a {1:N0} budget' -f $size, $budget)
    if ($Test) {
        New-Item -ItemType Directory -Force -Path 'build/obj-test' | Out-Null
        Invoke-Tool 'cl' ($compile + @('/Fobuild/obj-test/', '/c') + @($sources) + $tests.FullName)
        $testObjects = $sources | ForEach-Object { 'build/obj-test/' + [IO.Path]::GetFileNameWithoutExtension($_) + '.obj' }
        & ./tools/generate-umm-al-qura.ps1
        foreach ($item in $tests) {
            $name = $item.BaseName
            Invoke-Tool 'link' ($link + $testObjects + @("build/obj-test/$name.obj", '/SUBSYSTEM:CONSOLE', "/OUT:build/$name.exe"))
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
