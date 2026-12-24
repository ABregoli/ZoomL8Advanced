# ZOOM L-8 ADVANCED - crea l'installer per Windows x64.
#   powershell -ExecutionPolicy Bypass -File packaging\windows\crea-pacchetto.ps1 [cartella-di-uscita]
# Compila in Release con Visual Studio 2022 in build\pacchetto (la build normale
# non viene toccata), esegue i test e produce
#   ZoomL8Advanced-<versione>-windows-x64-setup.exe
# Servono Visual Studio 2022, Git e Inno Setup 6.3+ (https://jrsoftware.org).
# Solo caratteri ASCII: Windows PowerShell 5 legge male gli accenti senza BOM.
param([string]$Out = "")
$ErrorActionPreference = "Stop"
$src = (Resolve-Path "$PSScriptRoot\..\..").Path
if (-not $Out) { $Out = "$src\build" }
New-Item -ItemType Directory -Force $Out | Out-Null
$Out = (Resolve-Path $Out).Path
$build = "$src\build\pacchetto"

function Run([string]$exe, [string[]]$arguments) {
    & $exe @arguments
    if ($LASTEXITCODE -ne 0) { throw "$exe non riuscito (codice $LASTEXITCODE)" }
}

$iscc = @((Get-Command iscc -ErrorAction SilentlyContinue).Source,
          "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe",
          "$env:ProgramFiles\Inno Setup 6\ISCC.exe",
          "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe") |
    Where-Object { $_ -and (Test-Path $_) } | Select-Object -First 1
if (-not $iscc) { throw "Inno Setup 6 non trovato: installalo da https://jrsoftware.org/isdl.php" }

# FLTK scaricata e non quella personale: il runtime C++ e' incluso (/MT).
Run cmake @("-S", $src, "-B", $build, "-G", "Visual Studio 17 2022", "-A", "x64", "-DZL8_PACKAGE=ON", "-DZL8_FLTK_DIR=")
Run cmake @("--build", $build, "--config", "Release", "--parallel")
Run ctest @("--test-dir", $build, "-C", "Release", "--output-on-failure")

$ver = [regex]::Match((Get-Content "$src\CMakeLists.txt" -Raw), '(?m)^\s*VERSION (\d+\.\d+\.\d+)\s*$').Groups[1].Value
$stage = "$build\stage"
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
Run cmake @("--install", $build, "--config", "Release", "--component", "ZoomL8Advanced", "--prefix", $stage)
New-Item -ItemType Directory -Force "$stage\doc\img" | Out-Null
Copy-Item "$src\README.md", "$src\CHANGELOG.md", "$src\docs\MANUALE_PROCEDURE.md" "$stage\doc"
Copy-Item "$src\docs\img\*" "$stage\doc\img"

# Licenze delle librerie incluse nell'eseguibile.
$lic = "$stage\doc\LICENZE_LIBRERIE.txt"
Get-ChildItem "$build\_deps" -Directory -Filter "*-src" | ForEach-Object {
    $lib = $_.Name -replace "-src$", ""
    $files = @(Get-ChildItem $_.FullName -File | Where-Object { $_.Name -match "^(LICENSE|COPYING)" })
    if ($lib -eq "qrcodegen") { $files = @(Get-Item "$($_.FullName)\cpp\qrcodegen.hpp") }
    if (-not $files) { throw "Licenza di $lib non trovata" }
    foreach ($f in $files) {
        Add-Content $lic "==================== $lib ($($f.Name)) ====================" -Encoding UTF8
        $text = Get-Content $f.FullName -Encoding UTF8
        if ($lib -eq "qrcodegen") { $text = $text | Select-Object -First 23 }
        Add-Content $lic $text -Encoding UTF8
    }
}

Run $iscc @("/Qp", "/DAppVersion=$ver", "/DStageDir=$stage", "/DOutDir=$Out", "$PSScriptRoot\ZoomL8Advanced.iss")
Write-Host "Installer: $Out\ZoomL8Advanced-$ver-windows-x64-setup.exe"
