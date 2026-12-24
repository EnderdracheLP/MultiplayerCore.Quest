#!/usr/bin/env pwsh
param([string]$QmodName = 'MultiplayerCore', [switch]$Help)
& "$PSScriptRoot/../buildQMOD.ps1" -QmodName $QmodName -Package -Help:$Help
if (!$Help) { exit $LASTEXITCODE }
