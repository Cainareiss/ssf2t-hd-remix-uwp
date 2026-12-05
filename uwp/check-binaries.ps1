# Structural checks; these do not prove that a game boots in Xbox AppContainer.
param([Parameter(Mandatory=$true)][string]$Directory)
$ErrorActionPreference = 'Stop'
$Directory = (Resolve-Path $Directory).Path
$required = @('rexruntime.dll', 'rexgpu-xenos.dll')
foreach ($name in $required) {
    if (!(Test-Path (Join-Path $Directory $name) -PathType Leaf)) {
        throw "Missing native runtime binary: $name"
    }
}
$binaries = Get-ChildItem $Directory -File | Where-Object Extension -In '.exe', '.dll'
foreach ($binary in $binaries) {
    $headers = (& dumpbin /nologo /headers $binary.FullName 2>&1) -join "`n"
    if ($LASTEXITCODE) { throw "Cannot inspect $($binary.Name)" }
    if ($headers -notmatch '(?im)^\s*8664 machine \(x64\)' -or $headers -notmatch 'App Container') {
        throw "$($binary.Name) is not marked as an x64 AppContainer binary"
    }
    $imports = (& dumpbin /nologo /imports $binary.FullName 2>&1) -join "`n"
    if ($LASTEXITCODE) { throw "Cannot inspect imports of $($binary.Name)" }
    if ($imports -match '(?im)^\s*[0-9a-f]+\s+DllMain\s*$') {
        throw "$($binary.Name) imports another DLL's entry point instead of defining its own"
    }
    if ($imports -match '(?im)^\s*(SDL\d*|USER32|GDI32|SHELL32|XINPUT1_[0-9]|MSVCRT)\.dll\s*$') {
        throw "$($binary.Name) imports a desktop backend: $($Matches[0].Trim())"
    }
    Write-Host "$($binary.Name): x64 AppContainer, no known desktop backend imports"
    Write-Host (($imports -split "`n" | Where-Object { $_ -match '(?i)^\s*[^\s]+\.dll\s*$' }) -join "`n")
}
