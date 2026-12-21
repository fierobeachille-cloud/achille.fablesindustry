# Fabrique dist\Sybil <version>.zip a partir du build Release. Option -TestDest : exe de test sans droits admin.
param([string]$TestDest, [string]$TestOut)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$version = (Get-Content "$root\VERSION" -TotalCount 1).Trim()
$v = ($version -replace '\.', ',') + ',0'
$work = "$root\build\installer"; New-Item -ItemType Directory -Force $work | Out-Null
$bundle = "$root\build\Sybil_artefacts\Release\VST3\Sybil.vst3\Contents"
Copy-Item "$bundle\x86_64-win\Sybil.vst3" "$work\plugin.bin" -Force
Copy-Item "$bundle\Resources\moduleinfo.json" "$work\moduleinfo.bin" -Force
$licences = Get-ChildItem "$root\assets\fonts" -Filter *.txt | ForEach-Object { "==== $($_.BaseName) ====`r`n" + [IO.File]::ReadAllText($_.FullName) }
if (-not $licences) { throw 'Licences des polices introuvables' }
[IO.File]::WriteAllText("$work\licences.bin", ($licences -join "`r`n`r`n"))
@"
#include <windows.h>
1 RCDATA "plugin.bin"
2 RCDATA "moduleinfo.bin"
3 RCDATA "licences.bin"
1 VERSIONINFO
FILEVERSION $v
PRODUCTVERSION $v
FILETYPE VFT_APP
BEGIN
 BLOCK "StringFileInfo" BEGIN BLOCK "040C04B0" BEGIN
  VALUE "CompanyName", "Fables Audio"
  VALUE "FileDescription", "Installation de Sybil"
  VALUE "FileVersion", "$version"
  VALUE "ProductName", "Sybil"
  VALUE "ProductVersion", "$version"
 END END
 BLOCK "VarFileInfo" BEGIN VALUE "Translation", 0x40C, 1200 END
END
"@ | Out-File "$work\setup.rc" -Encoding ascii
$uac = 'requireAdministrator'; $define = ''; $exe = "$work\Installer Sybil.exe"
if ($TestDest) { $uac = 'asInvoker'; $define = '/DSYBIL_TEST_DEST=L\"' + $TestDest.Replace('\','/') + '\"'; $exe = $TestOut }
$vcvars = (Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\2022\*\VC\Auxiliary\Build\vcvars64.bat' | Select-Object -First 1).FullName
@"
@echo off
call "$vcvars" >nul || exit /b 1
cd /d "$work" || exit /b 1
rc /nologo setup.rc || exit /b 1
cl /nologo /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /DUNICODE $define "$PSScriptRoot\Setup.cpp" setup.res /Fe:"$exe" /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED "/MANIFESTUAC:level='$uac' uiAccess='false'" user32.lib shell32.lib ole32.lib || exit /b 1
"@ | Out-File "$work\make.cmd" -Encoding ascii
cmd /c "`"$work\make.cmd`""
if ($LASTEXITCODE) { throw 'Compilation echouee' }
if ($TestDest) { return }
$dist = "$root\dist"; New-Item -ItemType Directory -Force $dist | Out-Null
Copy-Item "$PSScriptRoot\LISEZ-MOI.txt" $work -Force
Compress-Archive -Path $exe, "$work\LISEZ-MOI.txt" -DestinationPath "$dist\Sybil $version.zip" -Force
Get-Item "$dist\Sybil $version.zip"
