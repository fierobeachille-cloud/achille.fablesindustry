# Compile Chrysalis (VST3 + Standalone + tests), lance les tests et pluginval.
# Usage : powershell -ExecutionPolicy Bypass -File build.ps1            -> compile + tests + pluginval
#         powershell -ExecutionPolicy Bypass -File build.ps1 -Install   -> idem, puis copie le VST3 dans C:\Program Files\Common Files\VST3 (admin)
# Première fois : git submodule update --init  (JUCE et modules/)
param([switch]$Install)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

cmake -B build -G "Visual Studio 17 2022" -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

cmake --build build --config Release --parallel --target Chrysalis_VST3 Chrysalis_Standalone Chrysalis_CLAP Tests Benchmarks
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# CLAP (Suite 7) : pas de pluginval pour ce format ; test de chargement maison (init, activation, traitement).
python tools\clap_smoke.py "build\Chrysalis_artefacts\Release\CLAP\Chrysalis.clap"
if ($LASTEXITCODE -ne 0) { Write-Host "CLAP : échec du test de chargement"; exit $LASTEXITCODE }

& ".\build\Release\Tests.exe"
if ($LASTEXITCODE -ne 0) { Write-Host "Tests en échec"; exit $LASTEXITCODE }

$vst3 = Join-Path $PSScriptRoot "build\Chrysalis_artefacts\Release\VST3\Chrysalis.vst3"
$pluginval = Join-Path $PSScriptRoot "tools\pluginval\pluginval.exe"

if (Test-Path $pluginval) {
    # Brief v8 : niveau 10 à chaque étape. pluginval est un programme fenêtré : sans le « | Out-Host », PowerShell
    # n'attend pas sa fin et ne lit pas son code de sortie (un plantage passait inaperçu).
    & $pluginval --strictness-level 10 --validate-in-process --validate $vst3 | Out-Host
    if ($LASTEXITCODE -ne 0) { Write-Host "pluginval en échec (code $LASTEXITCODE)"; exit 1 }
    Write-Host "pluginval niveau 10 : OK"
} else {
    Write-Host "pluginval absent (tools\pluginval\pluginval.exe) : validation sautée"
}

Write-Host "`nVST3 : $vst3"
Write-Host "Standalone : $(Join-Path $PSScriptRoot 'build\Chrysalis_artefacts\Release\Standalone\Chrysalis.exe')"

if ($Install) {
    $dest = Join-Path $env:CommonProgramFiles "VST3"
    Copy-Item $vst3 $dest -Recurse -Force
    Write-Host "Copié dans $dest"
}
