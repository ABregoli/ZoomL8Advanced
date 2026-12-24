# Prova dell'installer su una macchina pulita (usata da GitHub Actions):
# installa in silenzio, avvia in DEMO, fotografa lo schermo, disinstalla.
# Non eseguirla sul proprio PC: disinstalla ZOOM L-8 Advanced.
param([Parameter(Mandatory)][string]$Setup, [string]$Shot = "schermata.png")
$ErrorActionPreference = "Stop"
function Check($ok, [string]$what) {
    if (-not $ok) { throw "FALLITO: $what" }
    Write-Host "ok  $what"
}
$dir = "$env:TEMP\Prova ZoomL8"
$p = Start-Process $Setup -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /CURRENTUSER /DIR=`"$dir`" /LOG=`"$env:TEMP\setup.log`"" -Wait -PassThru
Check ($p.ExitCode -eq 0) "installazione silenziosa"
$exe = "$dir\ZoomL8Advanced.exe"
foreach ($f in "ZoomL8Advanced.exe", "zl8_diag.exe", "config\default.json", "doc\MANUALE_PROCEDURE.md", "doc\LICENZE_LIBRERIE.txt") {
    Check (Test-Path "$dir\$f") "file $f"
}
Check (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\ZOOM L-8 Advanced\ZOOM L-8 Advanced.lnk") "voce nel menu Start"
# Nessuna DLL del runtime Visual C++ richiesta.
$text = [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($exe))
Check ($text -notmatch "(?i)(vcruntime|msvcp)140[a-z0-9_]*\.dll") "nessun Visual C++ Redistributable richiesto"
Check ($text -notmatch "(?i)_deps[\\/]") "nessun percorso della macchina di compilazione in evidenza"

$env:ZL8_DATA_DIR = "$env:TEMP\prova-dati"
$out = "$env:TEMP\check.txt"
$p = Start-Process $exe -ArgumentList "--demo --check" -Wait -PassThru -RedirectStandardOutput $out
Get-Content $out
Check ($p.ExitCode -eq 0) "--demo --check"
$p = Start-Process $exe -ArgumentList "--demo" -PassThru
Start-Sleep 12
$p.Refresh()
Check (-not $p.HasExited) "programma in esecuzione dopo 12 s"
Check ($p.MainWindowTitle -match "L-8") "finestra principale aperta ($($p.MainWindowTitle))"
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$b = [Windows.Forms.Screen]::PrimaryScreen.Bounds
$bmp = New-Object Drawing.Bitmap $b.Width, $b.Height
[Drawing.Graphics]::FromImage($bmp).CopyFromScreen(0, 0, 0, 0, $bmp.Size)
$bmp.Save($Shot)
Stop-Process -Id $p.Id -Force
Wait-Process -Id $p.Id -ErrorAction SilentlyContinue

$p = Start-Process "$dir\unins000.exe" -ArgumentList "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART" -Wait -PassThru
for ($i = 0; $i -lt 20 -and (Test-Path $exe); $i++) { Start-Sleep 1 }
Check (-not (Test-Path $exe)) "disinstallazione"
Check (Test-Path "$env:ZL8_DATA_DIR\config") "dati dell'utente conservati"
