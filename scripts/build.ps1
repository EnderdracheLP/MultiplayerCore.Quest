#!/usr/bin/env pwsh
param([switch]$Clean, [switch]$Offline, [switch]$Help)
if ($Help) {
    Write-Output 'build.ps1 [-Clean] [-Offline]'
    return
}
& "$PSScriptRoot/../build.ps1" -Clean:$Clean -Offline:$Offline
exit $LASTEXITCODE
