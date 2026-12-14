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

# Installateur et desinstallateur : deux lanceurs .cmd (droits administrateur) autour de outils\setup.ps1
# (suite-setup.ps1). L'installeur propose d'abord de supprimer les anciennes versions (mise a jour propre).
# Pas de bloc entre parentheses : un chemin contenant ')' (ex. '(Windows)') casserait le script.
New-Item -ItemType Directory -Force "$stage\outils" | Out-Null
Copy-Item (Join-Path $PSScriptRoot "suite-setup.ps1") "$stage\outils\setup.ps1"
$launcher = @'
@echo off
rem __TITLE__ (autorisation administrateur demandee).
if "%~1"=="--admin" goto run
fltmc >nul 2>&1
if not errorlevel 1 goto run
set "INSTALL_SELF=%~f0"
powershell -NoProfile -Command "Start-Process -FilePath $env:INSTALL_SELF -ArgumentList '--admin' -Verb RunAs"
exit /b

:run
set "HERE=%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%HERE%outils\setup.ps1" -Mode __MODE__ -Source "%HERE%."
echo.
pause
'@
$launcher.Replace("__TITLE__", "Installe ou met a jour les plugins Fables x The Mix, en supprimant si tu veux les anciennes versions").Replace("__MODE__", "install") |
    Set-Content -Encoding ascii "$stage\Installer.cmd"
$launcher.Replace("__TITLE__", "Desinstalle tous les plugins Fables x The Mix, toutes versions").Replace("__MODE__", "uninstall") |
    Set-Content -Encoding ascii "$stage\Desinstaller.cmd"

@"
FABLES AUDIO x THE MIX - Suite complete v$version, Windows 64 bits ($($names.Count) plugins)

PARALLEL (rack vocal parallele), Fragmentz (EQ), Ekoz (delay), Reflekt (reverb), Throwz (throws de voix),
Chorus, Phaser, Flanger, Pumper, Modulation, Doubler, Stereo Width, Distortion,
Bitcrusher, Lo-Fi, HalfTime, Reverse, Pitch Shift, Granular, Splinter, Mutation.

INSTALLER / METTRE A JOUR
1. Fermer le DAW.
2. Dezipper le dossier (clic droit > Extraire tout).
3. Double-cliquer sur Installer.cmd, repondre "Oui" a Windows.
4. Si d'anciennes versions sont trouvees, la liste s'affiche : Entree = les supprimer avant d'installer (conseille).
5. Relancer le scan des plugins dans le DAW : ils apparaissent sous "Fables Audio".

DESINSTALLER
Double-cliquer sur Desinstaller.cmd : liste tous les plugins de la suite (toutes versions), "o" puis Entree pour tout
supprimer. Seuls les plugins de cette suite sont touches.

Sans DAW : les versions autonomes sont dans Standalone\ (double-clic).
"@ | Set-Content -Encoding utf8 "$stage\LISEZ-MOI.txt"

$zip = "$stage.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
Compress-Archive -Path $stage -DestinationPath $zip -CompressionLevel Optimal
Write-Host "Zip : $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) Mo)"
