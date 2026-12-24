#!/usr/bin/env pwsh
param(
    [Alias('ver')][string]$Version,
    [Alias('publish')][switch]$Release,
    [Alias('github-build')][switch]$Actions,
    [Alias('debug-build')][switch]$DebugBuild,
    [Alias('rebuild')][switch]$Clean,
    [switch]$Offline
)

$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
try {
    # A version override must be explicit. Ordinary builds leave the manifest alone.
    if ($Actions -and !$Version) { $Version = $env:version }
    if ($Version) {
        & qpm2 package edit --version $Version --offline
        if ($LASTEXITCODE) { exit $LASTEXITCODE }
    }
    $restore = @('restore')
    if ($Offline) { $restore += '--offline' }
    & qpm2 @restore
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    $configure = @('-G', 'Ninja', '-S', '.', '-B', 'build')
    $buildType = if ($DebugBuild) { 'RelWithDebInfo' } else { 'Release' }
    $configure += "-DCMAKE_BUILD_TYPE=$buildType"
    & cmake @configure
    if ($LASTEXITCODE) { exit $LASTEXITCODE }

    $build = @('--build', 'build', '--parallel', '6')
    if ($Clean) { $build += '--clean-first' }
    & cmake @build
    exit $LASTEXITCODE
}
finally { Pop-Location }
