@echo off
rem ZOOM L-8 ADVANCED - compila la versione Linux da Windows, dentro WSL 2.
rem
rem   compila-linux.bat                    compila in Release
rem   compila-linux.bat debug              compila in Debug
rem   compila-linux.bat test               compila ed esegue i test
rem   compila-linux.bat distro NOME        usa la distribuzione NOME (elenco: wsl -l -v)
rem   compila-linux.bat nopause            non aspetta un tasto alla fine
rem
rem Le opzioni si possono combinare. Senza "distro" usa quella predefinita di WSL.
rem Il lavoro vero e' in packaging\linux\compila-wsl.sh.
setlocal EnableExtensions DisableDelayedExpansion
set "CONFIG=release"
set "TEST="
set "DISTRO="
set "NOPAUSE="
set "ESITO=1"

:opzioni
if "%~1"=="" goto avvio
if /i "%~1"=="release" (set "CONFIG=release" & shift & goto opzioni)
if /i "%~1"=="debug" (set "CONFIG=debug" & shift & goto opzioni)
if /i "%~1"=="test" (set "TEST=test" & shift & goto opzioni)
if /i "%~1"=="nopause" (set "NOPAUSE=1" & shift & goto opzioni)
if /i "%~1"=="distro" goto distro
echo Opzione sconosciuta: %~1
echo Uso: compila-linux.bat [release^|debug] [test] [distro NOME] [nopause]
goto fine

:distro
if "%~2"=="" (
    echo Dopo "distro" serve il nome della distribuzione. Elenco: wsl -l -v
    goto fine
)
set "DISTRO=%~2"
shift
shift
goto opzioni

:avvio
where wsl.exe >nul 2>nul
if errorlevel 1 (
    echo WSL non trovato. Installalo da PowerShell come amministratore: wsl --install
    goto fine
)
rem Lo script passa da "tr" perche' git su Windows lo salva con fine riga CRLF.
set "COMANDO=bash <(tr -d '\r' < packaging/linux/compila-wsl.sh) %CONFIG% %TEST%"
if defined DISTRO (
    wsl.exe -d "%DISTRO%" --cd "%~dp0." --exec bash -c "%COMANDO%"
) else (
    wsl.exe --cd "%~dp0." --exec bash -c "%COMANDO%"
)
set "ESITO=%ERRORLEVEL%"
echo.
if "%ESITO%"=="0" (
    echo COMPILAZIONE LINUX RIUSCITA
) else (
    echo COMPILAZIONE LINUX NON RIUSCITA ^(codice %ESITO%^)
    echo Se la compilazione era partita, il testo completo e' in build\compila-linux.log
)

:fine
if not defined NOPAUSE pause
exit /b %ESITO%
