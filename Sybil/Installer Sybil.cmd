@echo off
rem Copie Sybil.vst3 dans le dossier VST3 commun de Windows (droits administrateur demandes).
if "%~1"=="--admin" goto run
fltmc >nul 2>&1
if not errorlevel 1 goto run
set "INSTALL_SELF=%~f0"
powershell -NoProfile -Command "Start-Process -FilePath $env:INSTALL_SELF -ArgumentList '--admin' -Verb RunAs"
exit /b

:run
robocopy "%~dp0build\Sybil_artefacts\Release\VST3\Sybil.vst3" "%CommonProgramFiles%\VST3\Sybil.vst3" /E /R:1 /W:1 /NFL /NDL /NJH /NJS
if errorlevel 8 (echo ECHEC : ferme FL Studio puis relance ce fichier.) else (echo Sybil est installe. Dans FL : Options, Manage plugins, Find installed plugins.)
echo.
pause
