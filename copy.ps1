#!/usr/bin/env pwsh
param(
    [Alias('rebuild')][switch]$Clean,
    [Alias('copyOnly')][switch]$NoStart,
    [switch]$UseDebug,
    [switch]$Offline
)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    & ./build.ps1 -DebugBuild:$UseDebug -Clean:$Clean -Offline:$Offline
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    & ./scripts/validate-modjson.ps1
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $manifest = Get-Content ./mod.json -Raw | ConvertFrom-Json
    $directory = if ($UseDebug) { 'build/debug' } else { 'build' }
    foreach ($library in $manifest.lateModFiles) {
        & adb push "$directory/$library" "/sdcard/ModData/com.beatgames.beatsaber/Modloader/mods/$library"
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    if (!$NoStart) { & ./scripts/restart-game.ps1 }
    if ($args[0] -eq '--log') { & ./scripts/start-logging.ps1 -File }
    if ($args[0] -eq '--debug') { & ./scripts/start-logging.ps1 -Self }
}
finally { Pop-Location }
