# Use real MSVC DLLs to prove the packaging gate rejects both CRT flavors.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$check = (Resolve-Path "$PSScriptRoot/../.github/scripts/check-windows-release.ps1").Path
$fixtures = Join-Path ([System.IO.Path]::GetTempPath()) ([System.IO.Path]::GetRandomFileName())
New-Item -ItemType Directory -Path $fixtures | Out-Null
$originalLocation = Get-Location

function Expect-Rejection([string] $Root, [int] $Count, [string] $Reason) {
    try {
        & $check -PluginRoot $Root -ExpectedPluginCount $Count
    } catch {
        if ($_.ToString() -notlike "*$Reason*") { throw }
        Write-Host "Correctly rejected: $Reason"
        return
    }
    throw "Dependency gate accepted a fixture that should fail: $Reason"
}

try {
    Set-Location $fixtures
    @'
#include <stdio.h>
__declspec(dllexport) int fixture(void) { return puts("CRT dependency fixture"); }
'@ | Set-Content fixture.c
    foreach ($runtime in @('MT', 'MD', 'MDd')) {
        New-Item -ItemType Directory -Path $runtime | Out-Null
        & cl.exe /nologo /LD /Od "/$runtime" fixture.c "/Fe$runtime/fixture.dll" "/Fo$runtime/fixture.obj"
        if ($LASTEXITCODE -ne 0) { throw "Failed to compile $runtime fixture" }
    }

    & $check -PluginRoot MT -ExpectedPluginCount 1
    Expect-Rejection MD 1 'CRT DLL imports'
    Expect-Rejection MDd 1 'CRT DLL imports'
    Expect-Rejection MT 163 'Expected 163 plugin DLLs, found 1'
    New-Item -ItemType Directory -Path empty | Out-Null
    Expect-Rejection empty 163 'Expected 163 plugin DLLs, found 0'
    New-Item -ItemType Directory -Path MT/duplicate | Out-Null
    Copy-Item MT/fixture.dll MT/duplicate/fixture.dll
    Expect-Rejection MT 2 'Duplicate plugin filenames'
    Write-Host 'Windows dependency gate: static CRT accepted; five invalid packages rejected'
} finally {
    Set-Location $originalLocation
    Remove-Item -LiteralPath $fixtures -Recurse -Force
}
