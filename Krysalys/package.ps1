# Met à jour le paquet de test dans dist\ (VST3 + standalone + LISEZMOI + licences) à partir du dernier build Release,
# et note la version (fichier VERSION + commit git) dans dist\...\VERSION.txt.
# Usage : powershell -ExecutionPolicy Bypass -File package.ps1          -> dossier dist\Chrysalis-maquette-win64
#         powershell -ExecutionPolicy Bypass -File package.ps1 -Zip     -> idem + zip à envoyer
param([switch]$Zip)

$ErrorActionPreference = "Stop"
Set-Location $PSScriptRoot

$version = (Get-Content VERSION -TotalCount 1).Trim()
$commit = (git rev-parse --short HEAD 2>$null)
$artefacts = "build\Chrysalis_artefacts\Release"
$dest = "dist\Chrysalis-maquette-win64"

New-Item -ItemType Directory -Force "$dest\Standalone", "$dest\Licences" | Out-Null

# Copie seulement (jamais de suppression hors de dist\) : on remplace le contenu du bundle VST3.
Copy-Item "$artefacts\VST3\Chrysalis.vst3" $dest -Recurse -Force
Copy-Item "$artefacts\Standalone\Chrysalis.exe" "$dest\Standalone" -Force

# CLAP (Suite 7), s'il a été construit.
if (Test-Path "$artefacts\CLAP\Chrysalis.clap") {
    New-Item -ItemType Directory -Force "$dest\CLAP" | Out-Null
    Copy-Item "$artefacts\CLAP\Chrysalis.clap" "$dest\CLAP" -Force
}
Copy-Item "assets\fonts\OFL-*.txt" "$dest\Licences" -Force
Copy-Item "THIRD_PARTY_LICENSES.md" "$dest\Licences" -Force

# Textes des licences du code tiers compilé dans le plugin (Suite 2).
$thirdParty = @{
    "VST3_SDK.txt"            = "JUCE\modules\juce_audio_processors_headless\format_types\VST3_SDK\LICENSE.txt"
    "zlib.txt"                = "JUCE\modules\juce_core\zip\zlib\LICENSE"
    "libpng.txt"              = "JUCE\modules\juce_graphics\image_formats\pnglib\LICENSE"
    "libjpeg-README.txt"      = "JUCE\modules\juce_graphics\image_formats\jpglib\README"
    "HarfBuzz.txt"            = "JUCE\modules\juce_graphics\fonts\harfbuzz\COPYING"
    "SheenBidi.txt"           = "JUCE\modules\juce_graphics\unicode\sheenbidi\LICENSE"
    "LunaSVG.txt"             = "JUCE\modules\juce_graphics\drawables\lunasvg\LICENSE"
    "PlutoVG.txt"             = "JUCE\modules\juce_graphics\drawables\lunasvg\plutovg\LICENSE"
    "melatonin_inspector.txt" = "modules\melatonin_inspector\LICENSE"
    "clap-juce-extensions.txt" = "modules\clap-juce-extensions\LICENSE.md"
    "CLAP.txt"                = "modules\clap-juce-extensions\clap-libs\clap\LICENSE"
    "signalsmith-stretch.txt" = "source\dsp\third_party\signalsmith-stretch\LICENSE.txt"
    "signalsmith-linear.txt"  = "source\dsp\third_party\signalsmith-linear\LICENSE.txt"
    "clap-helpers.txt"        = "modules\clap-juce-extensions\clap-libs\clap-helpers\LICENSE"
}

foreach ($name in $thirdParty.Keys) {
    Copy-Item $thirdParty[$name] "$dest\Licences\$name" -Force
}

# Copie versionnée du VST3 (jamais écrasée) : dist/versions\Chrysalis-<version>.vst3
$versioned = "dist/versions\Chrysalis-$version.vst3"
if (-not (Test-Path $versioned)) {
    New-Item -ItemType Directory -Force "dist/versions" | Out-Null
    Copy-Item "$artefacts\VST3\Chrysalis.vst3" $versioned -Recurse
}

$versionedClap = "dist/versions\Chrysalis-$version.clap"
if ((Test-Path "$artefacts\CLAP\Chrysalis.clap") -and -not (Test-Path $versionedClap)) {
    Copy-Item "$artefacts\CLAP\Chrysalis.clap" $versionedClap
}

$stamp = Get-Date -Format "yyyy-MM-dd HH:mm"
[IO.File]::WriteAllText((Join-Path $PSScriptRoot "$dest\VERSION.txt"),
    "Chrysalis $version (commit $commit), paquet du $stamp`r`n", (New-Object Text.UTF8Encoding $false))

Write-Host "Paquet $version ($commit) dans $dest"

if ($Zip) {
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $zipPath = Join-Path $PSScriptRoot "$dest.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    $root = Join-Path $PSScriptRoot "dist"
    $archive = [IO.Compression.ZipFile]::Open($zipPath, 'Create')

    # Entrées avec des « / » (les « \ » cassent l'extraction sur certains outils).
    Get-ChildItem (Join-Path $PSScriptRoot $dest) -Recurse -File | ForEach-Object {
        $entry = $_.FullName.Substring($root.Length + 1).Replace('\', '/')
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive, $_.FullName, $entry) | Out-Null
    }

    $archive.Dispose()
    Write-Host "Zip : $zipPath"
}
