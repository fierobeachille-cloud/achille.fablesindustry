# Mesure réelle du CPU de l'interface (Direct2D), sur l'application standalone :
# temps processeur du thread principal (interface) pendant 10 s, en % d'un cœur, dans 3 cas :
#   Fables animée en continu (pire cas), Fables figée, Fables masquée.
# Usage : powershell -ExecutionPolicy Bypass -File benchmarks\measure-ui.ps1 [-Label avant]
# Ouvre une fenêtre pendant ~1 minute : à lancer quand personne n'utilise le PC.
param([string]$Label = "mesure", [int]$Seconds = 10, [string]$Exe = "")

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$exe = if ($Exe) { $Exe } else { Join-Path $root "build\Chrysalis_artefacts\Release\Standalone\Chrysalis.exe" }
$prefsFile = Join-Path $env:APPDATA "Chrysalis\ChrysalisPreferences.xml"
$saved = if (Test-Path $prefsFile) { [IO.File]::ReadAllText($prefsFile) } else { $null }

function Set-Prefs([bool]$hidden, [bool]$still) {
    New-Item -ItemType Directory -Force (Split-Path $prefsFile) | Out-Null
    $xml = "<?xml version=`"1.0`" encoding=`"UTF-8`"?>`r`n<PROPERTIES>`r`n  <VALUE name=`"flowerHidden`" val=`"$([int]$hidden)`"/>`r`n  <VALUE name=`"fablesStill`" val=`"$([int]$still)`"/>`r`n</PROPERTIES>`r`n"
    [IO.File]::WriteAllText($prefsFile, $xml)
}

function Measure-Case([string]$name, [bool]$hidden, [bool]$still) {
    Set-Prefs $hidden $still
    $env:CHRYSALIS_ALWAYS_ANIMATE = "1"
    $p = Start-Process $exe -PassThru
    Start-Sleep 6
    $p.Refresh()
    $main = $p.Threads | Sort-Object StartTime | Select-Object -First 1
    $t0 = $main.TotalProcessorTime.TotalSeconds
    $all0 = $p.TotalProcessorTime.TotalSeconds
    Start-Sleep $Seconds
    $p.Refresh()
    $main = $p.Threads | Where-Object { $_.Id -eq $main.Id }
    $ui = 100.0 * ($main.TotalProcessorTime.TotalSeconds - $t0) / $Seconds
    $total = 100.0 * ($p.TotalProcessorTime.TotalSeconds - $all0) / $Seconds
    Stop-Process -Id $p.Id
    Start-Sleep 1
    [pscustomobject]@{ Cas = $name; "Interface (% d'un coeur)" = [math]::Round($ui, 1); "Processus entier" = [math]::Round($total, 1) }
}

$results = @(
    Measure-Case "Fables animee" $false $false
    Measure-Case "Fables figee" $false $true
    Measure-Case "Fables masquee" $true $false
)

if ($null -ne $saved) { [IO.File]::WriteAllText($prefsFile, $saved) } else { Remove-Item $prefsFile -ErrorAction SilentlyContinue }
$env:CHRYSALIS_ALWAYS_ANIMATE = $null

$stamp = Get-Date -Format "yyyy-MM-dd HH:mm"
$out = Join-Path $PSScriptRoot "results-ui.md"
if (-not (Test-Path $out)) { "# Mesures CPU de l'interface (standalone, Direct2D)`r`n" | Out-File $out -Encoding utf8 }
"`r`n## $stamp - $Label`r`n" | Out-File $out -Append -Encoding utf8
$results | ForEach-Object { "- $($_.Cas) : interface $($_."Interface (% d'un coeur)") %, processus $($_."Processus entier") %" } | Out-File $out -Append -Encoding utf8
$results | Format-Table -AutoSize
