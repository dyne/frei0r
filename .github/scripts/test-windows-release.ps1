param(
    [Parameter(Mandatory = $true)]
    [string] $PluginRoot
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$repo = (Resolve-Path "$PSScriptRoot/../..").Path
$brightness = @(Get-ChildItem -LiteralPath $PluginRoot -Recurse -File -Filter 'brightness.dll')
if ($brightness.Count -ne 1) { throw 'Expected exactly one brightness.dll' }
$smokeDir = Join-Path ([System.IO.Path]::GetTempPath()) ([System.IO.Path]::GetRandomFileName())
New-Item -ItemType Directory -Path $smokeDir | Out-Null
$originalPath = $env:PATH
$originalLocation = Get-Location
try {
    # Compile a standalone host with its own static release CRT before clearing PATH.
    & cl.exe /nologo /W4 /WX /O2 /MT "/I$repo/include" "/Fo$smokeDir/smoke.obj" "/Fe$smokeDir/smoke.exe" "$repo/test/windows-release-smoke.c"
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build the Windows release smoke host' }
    Copy-Item -LiteralPath $brightness[0].FullName -Destination "$smokeDir/brightness.dll"
    $env:PATH = "$env:SystemRoot\System32"
    Set-Location $smokeDir
    & "$smokeDir/smoke.exe" "$smokeDir/brightness.dll"
    if ($LASTEXITCODE -ne 0) { throw 'Windows release smoke test failed' }
} finally {
    $env:PATH = $originalPath
    Set-Location $originalLocation
    Remove-Item -LiteralPath $smokeDir -Recurse -Force
}
