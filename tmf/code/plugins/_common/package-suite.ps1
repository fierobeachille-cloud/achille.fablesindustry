# Fabrique le zip de toute la suite The Mix x Fables (Windows) : PARALLEL, Fragmentz / Ekoz / Reflekt, Throwz et les 16 plugins seuls.
# Source : code\build16 (Release, construit au préalable). Sortie : THE MIX x FABLES\livraison\<nom>.zip
$ErrorActionPreference = "Stop"
$code = Resolve-Path (Join-Path $PSScriptRoot "..\..")
$build = Join-Path $code "build16\plugins"
$version = (Get-Content (Join-Path $code "VERSION") -TotalCount 1).Trim()
$name = "Fables x The Mix - Suite complete v$version (Windows)"
$out = Join-Path $code "..\livraison"
$stage = Join-Path $out $name
$names = "Parallel","Fragmentz","Ekoz","Reflekt","Throwz",
         "Chorus","Phaser","Flanger","Pumper","Modulation","Doubler","StereoWidth","Distortion",
         "Bitcrusher","LoFi","HalfTime","Reverse","PitchShift","Granular","Splinter","Mutation"

if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
New-Item -ItemType Directory -Force "$stage\VST3", "$stage\Standalone" | Out-Null

foreach ($n in $names) {
    $art = Join-Path $build "$n\$($n)_artefacts\Release"
    $vst3 = Get-ChildItem (Join-Path $art "VST3") -Filter *.vst3 -Directory -ErrorAction SilentlyContinue | Select-Object -First 1
    $exe = Get-ChildItem (Join-Path $art "Standalone") -Filter *.exe -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($null -eq $vst3 -or $null -eq $exe) { throw "Plugin non construit : $n" }
    # Noms de fichiers préfixés « TM » (The Mix) : TM Parallel.vst3, TM Modulation.exe... (le nom affiché dans le DAW ne change pas).
    $base = [IO.Path]::GetFileNameWithoutExtension($vst3.Name)
    $dst = "$stage\VST3\TM $base.vst3"
    Copy-Item $vst3.FullName $dst -Recurse
    Rename-Item "$dst\Contents\x86_64-win\$base.vst3" "TM $base.vst3"
    Copy-Item $exe.FullName "$stage\Standalone\TM $($exe.Name)"
}

# Installateur : copie les VST3 dans C:\Program Files\Common Files\VST3\The Mix x Fables (droits administrateur).
# Pas de bloc entre parenthèses : un chemin contenant ')' (ex. '(Windows)') casserait le script.
@'
@echo off
rem Installe les 21 plugins VST3 de ce dossier dans C:\Program Files\Common Files\VST3\The Mix x Fables (autorisation administrateur demandee).
if "%~1"=="--admin" goto run
fltmc >nul 2>&1
if not errorlevel 1 goto run
set "INSTALL_SELF=%~f0"
powershell -NoProfile -Command "Start-Process -FilePath $env:INSTALL_SELF -ArgumentList '--admin' -Verb RunAs"
exit /b

:run
set "HERE=%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -Command "$dest = Join-Path $env:CommonProgramFiles 'VST3\The Mix x Fables'; New-Item -ItemType Directory -Force $dest | Out-Null; $src = Join-Path $env:HERE 'VST3'; $found = Get-ChildItem -LiteralPath $src -Directory -Filter '*.vst3' -ErrorAction SilentlyContinue; if (-not $found) { Write-Host ('Aucun plugin trouve dans ' + $src + ' : dezippe d''abord le dossier.') } else { foreach ($p in $found) { Copy-Item -LiteralPath $p.FullName -Destination $dest -Recurse -Force; Write-Host ('Installe : ' + $p.Name) }; Write-Host ''; Write-Host ('Dossier : ' + $dest); Write-Host 'Relance le scan des plugins dans ton DAW.' }"
echo.
pause
'@ | Set-Content -Encoding ascii "$stage\Installer.cmd"

@"
FABLES AUDIO x THE MIX - Suite complete v$version, Windows 64 bits (21 plugins)

PARALLEL (rack vocal parallele), Fragmentz (EQ), Ekoz (delay), Reflekt (reverb), Throwz (throws de voix),
Chorus, Phaser, Flanger, Pumper, Modulation, Doubler, Stereo Width, Distortion,
Bitcrusher, Lo-Fi, HalfTime, Reverse, Pitch Shift, Granular, Splinter, Mutation.

1. Dezipper le dossier.
2. Double-cliquer sur Installer.cmd, puis repondre "Oui" a Windows (droits administrateur).
3. Relancer le scan des plugins dans le DAW : ils apparaissent sous "Fables Audio".

Sans DAW : les versions autonomes sont dans Standalone\ (double-clic).
Installation a la main : copier les dossiers de VST3\ dans C:\Program Files\Common Files\VST3.
"@ | Set-Content -Encoding utf8 "$stage\LISEZ-MOI.txt"

$zip = "$stage.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
Write-Host "Zip : $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) Mo)"
