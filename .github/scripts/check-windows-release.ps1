param(
    [Parameter(Mandatory = $true)]
    [string] $PluginRoot,
    [int] $ExpectedPluginCount = 163
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$plugins = @(Get-ChildItem -LiteralPath $PluginRoot -Recurse -File -Filter '*.dll')
if ($plugins.Count -ne $ExpectedPluginCount) {
    throw "Expected $ExpectedPluginCount plugin DLLs, found $($plugins.Count)"
}
if (@($plugins | Group-Object Name | Where-Object Count -gt 1).Count) {
    throw 'Duplicate plugin filenames would overwrite each other in the ZIP'
}

foreach ($plugin in $plugins) {
    $headers = & dumpbin.exe /nologo /headers $plugin.FullName
    if ($LASTEXITCODE -ne 0) { throw "dumpbin /headers failed: $($plugin.FullName)" }
    if (-not ($headers -match '^\s*8664 machine \(x64\)\s*$')) {
        throw "Plugin is not x64: $($plugin.FullName)"
    }

    # /dependents includes both ordinary and delay-loaded DLL dependencies.
    $dependencies = & dumpbin.exe /nologo /dependents $plugin.FullName
    if ($LASTEXITCODE -ne 0) { throw "dumpbin /dependents failed: $($plugin.FullName)" }
    $imports = @($dependencies | ForEach-Object {
        if ($_ -match '^\s+([^\s]+\.dll)\s*$') { $Matches[1] }
    })
    if ($imports.Count -eq 0) { throw "No DLL imports found: $($plugin.FullName)" }

    # Reject debug CRTs and dynamic release CRTs: the ZIP promises a static CRT.
    $crt = @($imports | Where-Object {
        $_ -match '^(ucrtbase[d]?|vcruntime\d+[^.]*|msvcp\d+[^.]*|msvcr\d+[^.]*|concrt\d+[^.]*|vcomp\d+[^.]*)\.dll$' -or
        $_ -match '^api-ms-win-crt-.*\.dll$'
    })
    if ($crt.Count) {
        throw "CRT DLL imports in $($plugin.FullName): $($crt -join ', ')"
    }
    Write-Host "$($plugin.Name): x64; imports: $($imports -join ', ')"
}

Write-Host "Validated $($plugins.Count) x64 plugins with no debug or dynamic CRT imports"
