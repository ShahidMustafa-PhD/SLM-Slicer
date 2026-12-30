# =============================================================================
# package_installer.ps1 — End-to-End Release Build, MarcSLM_Install Staging,
# Dependency Verification & Windows Installer / Portable Archive Packaging
# =============================================================================
param(
    [ValidateSet("release", "debug")]
    [string]$Preset = "release"
)

$ErrorActionPreference = "Stop"
$repoRoot   = Split-Path -Parent $PSScriptRoot
$installDir = Join-Path $repoRoot "MarcSLM_Install"
$distDir    = Join-Path $repoRoot "dist"
$buildDir   = Join-Path $repoRoot "build\$Preset"

Write-Host "=== [1/4] Building MarcSLM Suite ($Preset) ===" -ForegroundColor Cyan
& (Join-Path $PSScriptRoot "build.cmd") $Preset
if ($LASTEXITCODE -ne 0) { throw "Suite build failed with exit code $LASTEXITCODE" }

Write-Host "`n=== [2/4] Staging Self-Contained MarcSLM_Install ===" -ForegroundColor Cyan
if (Test-Path $installDir) {
    Remove-Item -Recurse -Force $installDir
}

# Run cmake --install inside MSVC environment
$cmdLine = "`"$PSScriptRoot\install_stage.cmd`" `"$buildDir`" `"$installDir`""
$cmakeExe = (Get-Command cmake -ErrorAction SilentlyContinue)
if ($cmakeExe) {
    & $cmakeExe.Source --install $buildDir --prefix $installDir
} else {
    # Locate CMake via Visual Studio installation
    $vsCmake = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Recurse -Filter "cmake.exe" -ErrorAction SilentlyContinue |
               Select-Object -First 1
    if (-not $vsCmake) { throw "cmake.exe not found." }
    & $vsCmake.FullName --install $buildDir --prefix $installDir
}
if ($LASTEXITCODE -ne 0) { throw "cmake --install failed with exit code $LASTEXITCODE" }

Write-Host "`n=== [3/4] Auditing MarcSLM_Install Dependencies ===" -ForegroundColor Cyan
& (Join-Path $PSScriptRoot "verify_install.ps1") -InstallDir $installDir

Write-Host "`n=== [4/4] Packaging Redistributable Windows Setup & SHA-256 ===" -ForegroundColor Cyan
if (-not (Test-Path $distDir)) {
    New-Item -ItemType Directory -Path $distDir | Out-Null
}

# Look for Inno Setup 6 Compiler (iscc.exe)
$isccCandidates = @(
    (Get-Command iscc.exe -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Source -ErrorAction SilentlyContinue),
    "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
    "${env:ProgramFiles}\Inno Setup 6\ISCC.exe",
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe"
) | Where-Object { $_ -and (Test-Path $_) }

$artifacts = @()

if ($isccCandidates.Count -gt 0) {
    $iscc = $isccCandidates[0]
    $issFile = Join-Path $repoRoot "installer\MarcSLM_Suite.iss"
    Write-Host "Compiling Windows Setup EXE with Inno Setup ($iscc)..." -ForegroundColor Cyan
    & $iscc $issFile
    if ($LASTEXITCODE -ne 0) { throw "Inno Setup compilation failed." }
    $setupExe = Get-ChildItem -Path $distDir -Filter "MarcSLM_Suite_Setup_*_x64.exe" |
                Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($setupExe) { $artifacts += $setupExe.FullName }
} else {
    Write-Host "Note: Inno Setup 6 (ISCC.exe) is not installed on this machine yet." -ForegroundColor Yellow
    Write-Host "      Install Inno Setup 6 (`winget install JRSoftware.InnoSetup`) and re-run this script" -ForegroundColor Yellow
    Write-Host "      to compile MarcSLM_Suite_Setup_4.1.0_x64.exe from installer\MarcSLM_Suite.iss." -ForegroundColor Yellow
}

# Always produce a clean portable redistributable ZIP alongside or as fallback
$zipPath = Join-Path $distDir "MarcSLM_Suite_4.1.0_Portable_x64.zip"
if (Test-Path $zipPath) { Remove-Item -Force $zipPath }
Write-Host "Creating self-contained portable package: $zipPath" -ForegroundColor Cyan
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($installDir, $zipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)
$artifacts += $zipPath

$shaFile = Join-Path $distDir "SHA256SUMS.txt"
$shaLines = @()
foreach ($a in $artifacts) {
    $h = Get-FileHash -Path $a -Algorithm SHA256
    $line = "$($h.Hash.ToLower())  $(Split-Path -Leaf $a)"
    $shaLines += $line
    Write-Host "  [ARTIFACT] $a" -ForegroundColor Green
    Write-Host "  [SHA-256]  $line" -ForegroundColor Gray
}
Set-Content -Path $shaFile -Value $shaLines -Encoding ASCII
Write-Host "`nPackaging complete! Redistributable output is in: $distDir" -ForegroundColor Green
