# The UltraCombo builder on Windows: the work is done in WSL (Windows' own Linux).
# Started by "Build UltraCombo (Windows).bat". The game files are in the "roms" folder, or in a folder dropped on the .bat.
param([string]$Roms = "")
$ErrorActionPreference = 'Stop'
$Kit = Split-Path -Parent $PSScriptRoot
if (-not $Roms) { $Roms = Join-Path $Kit 'roms' }

Write-Host "== UltraCombo builder for the Pandory DX =="
Write-Host ""
if (-not (Test-Path -LiteralPath $Roms -PathType Container)) { Write-Host "Not a folder: $Roms"; exit 1 }
if (-not (Get-ChildItem -LiteralPath $Roms -Recurse -Filter *.chd)) {
    Write-Host "No game files yet. Put kinst.zip and kinst.chd (Killer Instinct) and/or kinst2.zip and kinst2.chd"
    Write-Host "(Killer Instinct 2) into this folder, then run this again:"
    Write-Host "    $Roms"
    Start-Process explorer.exe -ArgumentList "`"$Roms`""
    exit 1
}

function Install-Linux {
    Write-Host "This needs WSL, Windows' own Linux, with Ubuntu in it. It is free, from Microsoft, and installed once"
    Write-Host "(a download of about 500 MB). Windows asks for administrator rights and may ask to restart. When Ubuntu"
    Write-Host "opens for the first time it asks you to make up a user name and a password: remember the password."
    $answer = Read-Host "Install it now? [Y/n]"
    if ($answer -match '^[Nn]') { Write-Host "Nothing built."; exit 1 }
    Start-Process -FilePath wsl.exe -ArgumentList @('--install', '-d', 'Ubuntu') -Verb RunAs -Wait
    Write-Host ""
    Write-Host "When Ubuntu has asked for the user name and password (restart Windows first if it asked you to),"
    Write-Host "close it and double-click 'Build UltraCombo (Windows).bat' again."
    exit 0
}

if (-not (Get-Command wsl.exe -ErrorAction SilentlyContinue)) {
    Write-Host "Windows 10 (version 2004 or newer) or Windows 11 is needed."
    exit 1
}
$names = @()
try { $names = @((& wsl.exe -l -q 2>$null) | ForEach-Object { ($_ -replace "`0", "").Trim() } | Where-Object { $_ -like 'Ubuntu*' }) } catch { }
if ($names.Count -eq 0) { Install-Linux }
$Distro = $names[0]

# (no backslash at the end: Windows PowerShell would pass "D:\" with its closing quote lost)
$wslKit = (& wsl.exe -d $Distro -e wslpath -a $Kit.TrimEnd('\')).Trim()
$wslRoms = (& wsl.exe -d $Distro -e wslpath -a $Roms.TrimEnd('\')).Trim()
& wsl.exe -d $Distro -e bash "$wslKit/builder/windows-run.sh" "$wslKit" "$wslRoms"
$status = $LASTEXITCODE

$out = Join-Path $Kit 'output'
if ($status -eq 0) {
    Write-Host ""
    Write-Host "DONE. Now copy the TWO folders 'pandory' and 'roms_pandory' from"
    Write-Host "    $out"
    Write-Host "onto the Pandory's SD card or USB stick (the top level, next to the folders already there; say yes to merging)."
    Start-Process explorer.exe -ArgumentList "`"$out`""
} else {
    Write-Host ""
    Write-Host "Not finished. The message above says what to do."
}
exit $status
