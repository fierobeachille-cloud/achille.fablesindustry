# Compile les plugins seuls The Mix x Fables (VST3 + Standalone), lance leurs tests et pluginval.
# Usage : powershell -ExecutionPolicy Bypass -File build.ps1                    -> tous les plugins
#         powershell -ExecutionPolicy Bypass -File build.ps1 -Target Fragmentz  -> un seul plugin
#         ajouter -NoValidate pour sauter pluginval, -Install pour copier les VST3 (admin)
param([string]$Target = "", [switch]$NoValidate, [switch]$Install)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

if (-not (Test-Path "build\CMakeCache.txt")) {
    cmake -B build -G "Visual Studio 17 2022" -A x64
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

# Liste des plugins : un dossier par plugin dans plugins\ (plus l'exemple du socle).
$names = @(Get-ChildItem plugins -Directory | Where-Object { Test-Path (Join-Path $_.FullName "CMakeLists.txt") } | ForEach-Object { $_.Name })
if ($Target -ne "") { $names = @($Target) }

$targets = @()
foreach ($n in $names) {
    $targets += "$($n)_VST3", "$($n)_Standalone"
    if (Test-Path "plugins\$n\tests") { $targets += "$($n)Tests" }
}
if ($Target -eq "SingleExample") { $targets = @("SingleExample_VST3", "SingleExample_Standalone", "SingleExampleTests") }

cmake --build build --config Release --parallel --target $targets
if ($LASTEXITCODE -ne 0) {
    # Repli : construire cible par cible (messages d'erreur plus lisibles).
    foreach ($t in $targets) {
        cmake --build build --config Release --parallel --target $t
        if ($LASTEXITCODE -ne 0) { Write-Host "Échec de compilation : $t"; exit $LASTEXITCODE }
    }
}

$pluginval = Join-Path $PSScriptRoot "..\..\Krysalys\tools\pluginval\pluginval.exe"
$failed = @()
foreach ($n in $names) {
    $tests = "build\Release\$($n)Tests.exe"
    if (-not (Test-Path $tests)) { $tests = "build\plugins\$n\Release\$($n)Tests.exe" }
    if (-not (Test-Path $tests)) { $tests = "build\examples\$n\Release\$($n)Tests.exe" }
    if (Test-Path $tests) {
        & $tests | Out-Host
        if ($LASTEXITCODE -ne 0) { Write-Host "$n : tests en échec"; $failed += "$n (tests)" }
    }

    $vst3 = Get-ChildItem -Path build -Recurse -Filter "*.vst3" -Directory | Where-Object { $_.FullName -match "\\$($n)_artefacts\\Release\\VST3\\" } | Select-Object -First 1
    if ($null -eq $vst3) { Write-Host "$n : VST3 introuvable"; $failed += "$n (vst3)"; continue }
    Write-Host "$n : $($vst3.FullName)"

    if (-not $NoValidate -and (Test-Path $pluginval)) {
        & $pluginval --strictness-level 10 --validate-in-process --validate $vst3.FullName | Out-Host
        if ($LASTEXITCODE -ne 0) { Write-Host "$n : pluginval en échec"; $failed += "$n (pluginval)" }
        else { Write-Host "$n : pluginval niveau 10 OK" }
    }

    if ($Install) {
        Copy-Item $vst3.FullName (Join-Path $env:CommonProgramFiles "VST3") -Recurse -Force
    }
}

if ($failed.Count -gt 0) { Write-Host "`nÉchecs : $($failed -join ', ')"; exit 1 }
Write-Host "`nTout est OK."
