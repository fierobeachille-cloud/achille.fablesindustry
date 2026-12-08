@echo off
rem Installe tous les plugins seuls deja compiles (VST3) dans le dossier VST3 commun de Windows (droits administrateur demandes).
if "%~1"=="--admin" goto run
fltmc >nul 2>&1
if not errorlevel 1 goto run
set "INSTALL_SELF=%~f0"
powershell -NoProfile -Command "Start-Process -FilePath $env:INSTALL_SELF -ArgumentList '--admin' -Verb RunAs"
exit /b

:run
set "HERE=%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$dest = Join-Path $env:CommonProgramFiles 'VST3'; $src = Join-Path $env:HERE 'build\plugins'; $found = Get-ChildItem -LiteralPath $src -Recurse -Directory -Filter '*.vst3' -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match '_artefacts\\Release\\VST3\\[^\\]+\.vst3$' }; if (-not $found) { Write-Host ('Aucun plugin compile dans ' + $src) } else { foreach ($p in $found) { Copy-Item -LiteralPath $p.FullName -Destination $dest -Recurse -Force; Write-Host ('Installe : ' + $p.Name) }; Write-Host ''; Write-Host ('Dossier : ' + $dest); Write-Host 'Relance le scan des plugins dans ton DAW.' }"
echo.
pause