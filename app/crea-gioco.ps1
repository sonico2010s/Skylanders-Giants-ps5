# Sceglie la ISO e avvia crea-gioco.sh dentro Ubuntu (WSL).
# SPDX-License-Identifier: GPL-3.0-or-later
$ErrorActionPreference = 'Stop'
$distro = 'Ubuntu-24.04'
$root = Split-Path -Parent $PSScriptRoot
if (Test-Path (Join-Path $root 'SGPS00002\eboot.bin')) {
    Write-Host "Il gioco e' gia' pronto in: $root\SGPS00002"
    Write-Host "Per ricompilarlo, rinomina o sposta quella cartella."
    exit 0
}

$env:WSL_UTF8 = '1'
$have = @()
if (Get-Command wsl.exe -ErrorAction SilentlyContinue) {
    try { $have = (wsl.exe --list --quiet) -replace "`0", '' | ForEach-Object { $_.Trim() } } catch { }
}
if ($have -notcontains $distro) {
    Write-Host "Serve Ubuntu per Windows (WSL), una volta sola."
    Write-Host "1. Apri PowerShell come amministratore e scrivi:"
    Write-Host "     wsl --install -d $distro"
    Write-Host "2. Riavvia il PC se richiesto, apri Ubuntu una volta e crea l'utente."
    Write-Host "3. Rilancia 'Crea gioco.bat'."
    exit 1
}

Add-Type -AssemblyName System.Windows.Forms
$pick = New-Object System.Windows.Forms.OpenFileDialog
$pick.Title = 'Scegli la ISO di Skylanders: Giants'
$pick.Filter = 'ISO (*.iso)|*.iso'
if ($pick.ShowDialog() -ne 'OK') { exit 1 }

function To-Linux($path) {
    $result = wsl.exe -d $distro --exec wslpath -a $path
    if ($LASTEXITCODE -ne 0) { throw "Ubuntu non vede $path" }
    return $result.Trim()
}
$iso = To-Linux $pick.FileName
$out = To-Linux $root
wsl.exe -d $distro -u root --exec bash "$out/app/crea-gioco.sh" $iso $out
exit $LASTEXITCODE
