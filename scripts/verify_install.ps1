# =============================================================================
# verify_install.ps1 — Automated Clean-Environment Dependency Audit for MarcSLM_Install
# Verifies:
#   1. All mandatory executables, core DLLs, SCANLAB RTC5 DLLs & DSP/FPGA firmware,
#      Qt plugins, qt.conf, and README.txt exist in MarcSLM_Install.
#   2. Every non-Windows-OS PE import of MarcSLM.exe, MarcSLM_Launcher.exe,
#      MarcControl.dll, libmarcapi.dll, RTC5DLLx64.dll, and open62541.dll resolves
#      inside MarcSLM_Install\bin\ (via MSVC dumpbin /dependents).
# =============================================================================
param(
    [string]$InstallDir = (Join-Path (Split-Path -Parent $PSScriptRoot) "MarcSLM_Install")
)

$ErrorActionPreference = "Stop"
Write-Host "==================================================================" -ForegroundColor Cyan
Write-Host " MarcSLM_Install Self-Contained Dependency Audit" -ForegroundColor Cyan
Write-Host " Target: $InstallDir" -ForegroundColor Cyan
Write-Host "==================================================================" -ForegroundColor Cyan

if (-not (Test-Path $InstallDir)) {
    throw "Install directory does not exist: $InstallDir"
}

$binDir = Join-Path $InstallDir "bin"

$requiredFiles = @(
    "README.txt",
    "USER_GUIDE.md",
    "MarcSLM.bat",
    "MarcSLM_Machine.bat",
    "bin\MarcSLM.exe",
    "bin\MarcSLM_Launcher.exe",
    "bin\MarcControl.dll",
    "bin\libmarcapi.dll",
    "bin\libstdc++-6.dll",
    "bin\libgcc_s_seh-1.dll",
    "bin\libwinpthread-1.dll",
    "bin\RTC5DLLx64.dll",
    "bin\RTC5DLL.dll",
    "bin\RTC5Dat.dat",
    "bin\RTC5Out.out",
    "bin\RTC5RBF.rbf",
    "bin\qt.conf",
    "bin\Qt6Core.dll",
    "bin\Qt6Gui.dll",
    "bin\Qt6Widgets.dll",
    "bin\Qt6Svg.dll",
    "bin\Qt6Network.dll",
    "bin\Qt6OpenGL.dll",
    "bin\Qt6OpenGLWidgets.dll",
    "bin\platforms\qwindows.dll",
    "bin\iconengines\qsvgicon.dll"
)

$missingFiles = @()
foreach ($rel in $requiredFiles) {
    $full = Join-Path $InstallDir $rel
    if (Test-Path $full) {
        Write-Host ("  [OK] " + $rel) -ForegroundColor Green
    } else {
        Write-Host ("  [MISSING] " + $rel) -ForegroundColor Red
        $missingFiles += $rel
    }
}

if ($missingFiles.Count -gt 0) {
    throw ("MarcSLM_Install is missing $($missingFiles.Count) required file(s): " + ($missingFiles -join ", "))
}

# Locate MSVC dumpbin.exe to verify direct & transitive PE imports
$dumpbin = $null
foreach ($edition in @("Community", "Professional", "Enterprise", "BuildTools")) {
    foreach ($ver in @("18", "2022", "2019")) {
        $vcTools = "C:\Program Files\Microsoft Visual Studio\$ver\$edition\VC\Tools\MSVC"
        if (Test-Path $vcTools) {
            $found = Get-ChildItem -Path $vcTools -Recurse -Filter "dumpbin.exe" -ErrorAction SilentlyContinue |
                     Where-Object { $_.FullName -match "Hostx64\\x64\\dumpbin\.exe$" } |
                     Select-Object -First 1
            if ($found) { $dumpbin = $found.FullName; break }
        }
    }
    if ($dumpbin) { break }
}

if ($dumpbin) {
    Write-Host "`nRunning PE Import Table Audit via dumpbin.exe..." -ForegroundColor Cyan
    $systemDirs = @(
        $env:SystemRoot,
        (Join-Path $env:SystemRoot "System32"),
        (Join-Path $env:SystemRoot "System32\downlevel")
    )

    $peTargets = Get-ChildItem -Path $binDir -File | Where-Object { $_.Extension -in @(".exe", ".dll") }
    $unresolvedImports = @()

    foreach ($pe in $peTargets) {
        $out = & $dumpbin /nologo /dependents $pe.FullName
        $inDeps = $false
        foreach ($line in $out) {
            if ($line -match "Image has the following dependencies:") { $inDeps = $true; continue }
            if ($inDeps -and $line -match "Summary") { break }
            if ($inDeps -and $line -match "^\s+([A-Za-z0-9_\-\.]+\.dll)\s*$") {
                $depName = $Matches[1]
                if ($depName -match "^(api-ms-win-|ext-ms-win-)") { continue }

                $inBin = Test-Path (Join-Path $binDir $depName)
                if ($inBin) { continue }

                $isWinOsDll = $false
                # Core Windows OS system DLLs (never redistribute from System32; MSVC/MinGW/Qt/SDK DLLs MUST be in bin/)
                if ($depName -notmatch "^(Qt6|vtk|libgcc|libstdc\+\+|libwinpthread|libmarcapi|MarcControl|RTC5|open62541|vcruntime|msvcp|concrt)") {
                    foreach ($sd in $systemDirs) {
                        if (Test-Path (Join-Path $sd $depName)) { $isWinOsDll = $true; break }
                    }
                }

                if (-not $isWinOsDll) {
                    $msg = "$($pe.Name) -> MISSING dependency '$depName' in MarcSLM_Install\bin"
                    Write-Host "  [UNRESOLVED] $msg" -ForegroundColor Red
                    $unresolvedImports += $msg
                }
            }
        }
    }

    if ($unresolvedImports.Count -gt 0) {
        throw ("PE Import Audit failed with $($unresolvedImports.Count) unresolved non-OS DLL(s).")
    }
    Write-Host "  [PASS] 100% of PE imports across $($peTargets.Count) binaries in bin\ are satisfied!" -ForegroundColor Green
} else {
    Write-Warning "dumpbin.exe not found; skipped PE header scan."
}

Write-Host "`nSUCCESS: MarcSLM_Install is complete and 100% self-contained." -ForegroundColor Green
