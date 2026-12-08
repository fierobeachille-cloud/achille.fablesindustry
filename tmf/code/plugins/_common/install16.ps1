# Installe les 16 plugins seuls The Mix x Fables (VST3) dans C:\Program Files\Common Files\VST3\The Mix x Fables.
# À lancer en administrateur. Source : code\build16 (Release).
$ErrorActionPreference = "Stop"
$src = Join-Path $PSScriptRoot "..\..\build16\plugins"
$dst = Join-Path $env:CommonProgramFiles "VST3\The Mix x Fables"
New-Item -ItemType Directory -Force $dst | Out-Null

$names = "Chorus","Phaser","Flanger","Pumper","Modulation","Doubler","StereoWidth","Distortion",
         "Bitcrusher","LoFi","HalfTime","Reverse","PitchShift","Granular","Splinter","Mutation"
foreach ($n in $names) {
    $vst3 = Get-ChildItem (Join-Path $src "$n\$($n)_artefacts\Release\VST3") -Filter *.vst3 -Directory | Select-Object -First 1
    if ($null -eq $vst3) { Write-Host "Introuvable : $n"; continue }
    Copy-Item $vst3.FullName $dst -Recurse -Force
    Write-Host "Installé : $($vst3.Name)"
}
Write-Host "`nTerminé. Dossier : $dst"
Start-Sleep -Seconds 3
