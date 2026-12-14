# Installation / mise a jour / desinstallation de la suite Fables x The Mix (Windows). Lance par Installer.cmd et
# Desinstaller.cmd (droits administrateur). Texte en ASCII : Windows PowerShell 5.1 lit ce fichier sans BOM.
#
# Anciennes versions : tout dossier ou fichier .vst3 dont le nom (sans le prefixe "TM ") est un plugin de la suite ET
# dont l'editeur (moduleinfo.json) est Fables Audio ou Momentum (ancien PARALLEL 0.5). Sans moduleinfo : seulement s'il
# est dans le dossier "The Mix x Fables". Les autres plugins (Calyx, Chrysalis, autres marques) ne sont jamais touches.
param([ValidateSet("install", "uninstall")] [string] $Mode = "install", [string] $Source = "")

$ErrorActionPreference = "Continue"
$suite = "Parallel", "Fragmentz", "Ekoz", "Reflekt", "Throwz", "Chorus", "Phaser", "Flanger", "Pumper", "Modulation",
         "Doubler", "Stereo Width", "StereoWidth", "Distortion", "Bitcrusher", "Lo-Fi", "LoFi", "HalfTime", "Half Time",
         "Reverse", "Pitch Shift", "PitchShift", "Granular", "Splinter", "Mutation"
$vendors = "fables audio", "momentum"
$dest = Join-Path $env:CommonProgramFiles "VST3\The Mix x Fables"
$roots = @((Join-Path $env:CommonProgramFiles "VST3"), (Join-Path $env:LOCALAPPDATA "Programs\Common\VST3")) | Where-Object { Test-Path -LiteralPath $_ }

function Get-Vendor ($item) {
    $info = Join-Path $item.FullName "Contents\Resources\moduleinfo.json"
    if (-not $item.PSIsContainer -or -not (Test-Path -LiteralPath $info)) { return $null }
    $m = [regex]::Match((Get-Content -LiteralPath $info -Raw), '"Vendor"\s*:\s*"([^"]*)"')
    if ($m.Success) { return $m.Groups[1].Value.ToLowerInvariant() } else { return $null }
}

function Find-Old {
    $found = @()
    foreach ($root in $roots) {
        # Les .vst3 jusqu'a 3 niveaux sous la racine, sans entrer dans les paquets .vst3 eux-memes.
        $queue = @(@{ Path = $root; Depth = 0 })
        while ($queue.Count -gt 0) {
            $cur = $queue[0]; $queue = @($queue | Select-Object -Skip 1)
            foreach ($item in Get-ChildItem -LiteralPath $cur.Path -Force -ErrorAction SilentlyContinue) {
                if ($item.Name -like "*.vst3") {
                    $base = [IO.Path]::GetFileNameWithoutExtension($item.Name) -replace '^TM ', ''
                    if ($suite -notcontains $base) { continue }
                    $vendor = Get-Vendor $item
                    $inSuiteFolder = $item.FullName.StartsWith($dest, [StringComparison]::OrdinalIgnoreCase)
                    if (($vendor -ne $null -and $vendors -contains $vendor) -or ($vendor -eq $null -and $inSuiteFolder)) { $found += $item }
                }
                elseif ($item.PSIsContainer -and $cur.Depth -lt 3) { $queue += @{ Path = $item.FullName; Depth = $cur.Depth + 1 } }
            }
        }
    }
    return $found
}

function Remove-Old ($items) {
    $failed = 0
    foreach ($item in $items) {
        try { Remove-Item -LiteralPath $item.FullName -Recurse -Force -ErrorAction Stop; Write-Host ("  supprime : " + $item.FullName) }
        catch { $failed++; Write-Host ("  IMPOSSIBLE (DAW ouvert ?) : " + $item.FullName) -ForegroundColor Red }
    }
    return $failed
}

function Ask ($question, $defaultYes) {
    $suffix = if ($defaultYes) { " [O/n] " } else { " [o/N] " }
    $a = (Read-Host ($question + $suffix)).Trim().ToLowerInvariant()
    if ($a -eq "") { return $defaultYes }
    return $a.StartsWith("o") -or $a.StartsWith("y")
}

Write-Host ""
Write-Host "FABLES x THE MIX" -ForegroundColor Magenta
Write-Host "Ferme ton DAW (FL Studio, Ableton...) avant de continuer." -ForegroundColor Yellow
Write-Host ""

$old = @(Find-Old)
if ($Mode -eq "uninstall") {
    if ($old.Count -eq 0) { Write-Host "Aucun plugin de la suite trouve : rien a desinstaller."; return }
    Write-Host ("Plugins de la suite trouves (" + $old.Count + ") :")
    $old | ForEach-Object { Write-Host ("  " + $_.FullName) }
    Write-Host ""
    if (-not (Ask "Tout desinstaller ?" $false)) { Write-Host "Annule, rien n'a ete supprime."; return }
    $failed = Remove-Old $old
    if ((Test-Path -LiteralPath $dest) -and -not (Get-ChildItem -LiteralPath $dest -Force)) { Remove-Item -LiteralPath $dest -Force }
    Write-Host ""
    if ($failed -gt 0) { Write-Host "Certains plugins n'ont pas pu etre supprimes : ferme le DAW et relance Desinstaller.cmd." -ForegroundColor Red }
    else { Write-Host "Suite desinstallee. Relance le scan des plugins dans ton DAW." -ForegroundColor Green }
    return
}

# Installation (mise a jour).
$src = Join-Path $Source "VST3"
$new = @(Get-ChildItem -LiteralPath $src -Filter "*.vst3" -ErrorAction SilentlyContinue)
if ($new.Count -eq 0) { Write-Host ("Aucun plugin trouve dans " + $src + " : dezippe d'abord le dossier.") -ForegroundColor Red; return }

if ($old.Count -gt 0) {
    Write-Host ("Versions deja installees (" + $old.Count + ") :")
    $old | ForEach-Object { Write-Host ("  " + $_.FullName) }
    Write-Host ""
    if (Ask "Les supprimer avant d'installer la nouvelle version (conseille) ?" $true) {
        if ((Remove-Old $old) -gt 0) { Write-Host "Ferme le DAW puis relance Installer.cmd." -ForegroundColor Red; return }
        Write-Host ""
    }
}

New-Item -ItemType Directory -Force $dest | Out-Null
$failed = 0
foreach ($p in $new) {
    try { Copy-Item -LiteralPath $p.FullName -Destination $dest -Recurse -Force -ErrorAction Stop; Write-Host ("  installe : " + $p.Name) }
    catch { $failed++; Write-Host ("  ECHEC : " + $p.Name + " (" + $_.Exception.Message + ")") -ForegroundColor Red }
}
Write-Host ""
if ($failed -gt 0) { Write-Host ("" + $failed + " plugins non installes : ferme le DAW et relance Installer.cmd (en repondant Oui a Windows).") -ForegroundColor Red; return }
Write-Host ("Termine : " + $new.Count + " plugins dans " + $dest) -ForegroundColor Green
Write-Host "Relance le scan des plugins dans ton DAW : ils sont sous Fables Audio."
