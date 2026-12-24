#!/usr/bin/env pwsh
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    # Regenerate even when an older mod.json was left behind by a prior build.
    & qpm2 qmod manifest --offline
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    $manifest = Get-Content ./mod.json -Raw | ConvertFrom-Json
    $package = Get-Content ./qpm2.json -Raw | ConvertFrom-Json
    $template = Get-Content ./mod.template.json -Raw | ConvertFrom-Json
    if ($manifest.id -ne $package.id -or $manifest.version -ne $package.version -or
        $manifest.packageVersion -ne $template.packageVersion) {
        throw 'The generated QMOD manifest does not match the package and game versions'
    }
}
finally { Pop-Location }
