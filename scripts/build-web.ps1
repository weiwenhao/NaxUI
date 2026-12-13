<#
.SYNOPSIS
    Build a NaxUI Web example or fixture for Windows x86_64.

.DESCRIPTION
    The Web backend is a real Nax HTTP server.  This script compiles the Nax
    source with the pinned compiler's internal COFF/PE linker; no WSL, Linux
    cross-build or browser is involved at build time.
#>
param(
    [string]$Source,
    [string]$Output,
    [string]$NaxSrc,
    [string]$ProjectDir
)

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path

if (-not $NaxSrc) {
    $NaxSrc = if ($env:NAX_SRC) { $env:NAX_SRC } else { Join-Path $Root '.toolchain\nax-src' }
}
$NaxSrc = (Resolve-Path -LiteralPath $NaxSrc).Path
$ProjectRoot = if ($ProjectDir) { (Resolve-Path -LiteralPath $ProjectDir).Path } else { $Root }
Set-Location $ProjectRoot
$nax = Join-Path $NaxSrc 'build-release\nax.exe'
if (-not (Test-Path -LiteralPath $nax)) {
    throw "Nax compiler not found at $nax. Run scripts/bootstrap-nax.ps1 first."
}

function Resolve-Zig {
    if ($env:ZIG -and (Test-Path -LiteralPath $env:ZIG)) { return (Resolve-Path -LiteralPath $env:ZIG).Path }
    $candidates = @(
        (Join-Path $Root '.toolchain\zigwheel\zig-x86_64-windows-0.14.1\zig.exe'),
        (Join-Path $Root '.toolchain\zigwheel\ziglang\zig.exe'),
        (Join-Path $Root '.toolchain\zig\zig.exe')
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) { return (Resolve-Path -LiteralPath $candidate).Path }
    }
    $zigRoot = Join-Path $Root '.toolchain\zig'
    if (Test-Path -LiteralPath $zigRoot) {
        $found = Get-ChildItem -Path $zigRoot -Recurse -Filter zig.exe -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    $command = Get-Command zig -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    throw 'Zig was not found. Run scripts/bootstrap-nax.ps1 or set ZIG to zig.exe.'
}

function Find-SdkLib([string]$Name) {
    $sdkDir = Join-Path $Root '.toolchain\sdk'
    New-Item -ItemType Directory -Force -Path $sdkDir | Out-Null
    $cached = Join-Path $sdkDir $Name.ToLowerInvariant()
    if (Test-Path -LiteralPath $cached) { return (Resolve-Path -LiteralPath $cached).Path }
    $roots = @()
    if ($env:ProgramFiles) { $roots += Join-Path $env:ProgramFiles 'Windows Kits\10\Lib' }
    $x86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    if ($x86) { $roots += Join-Path $x86 'Windows Kits\10\Lib' }
    $found = @()
    foreach ($root in $roots) {
        if (Test-Path -LiteralPath $root) {
            $found += Get-ChildItem -Path $root -Directory |
                ForEach-Object { Join-Path $_.FullName "um\x64\$Name" } |
                Where-Object { Test-Path -LiteralPath $_ }
        }
    }
    if ($found.Count -eq 0) { throw "$Name was not found in the installed Windows SDK." }
    $source = $found | Sort-Object -Descending | Select-Object -First 1
    Copy-Item -LiteralPath $source -Destination $cached -Force
    return (Resolve-Path -LiteralPath $cached).Path
}

$msys = 'C:\msys64\ucrt64\bin'
if (Test-Path -LiteralPath $msys) { $env:PATH = "$msys;$env:PATH" }
$env:NAX_ROOT = (Resolve-Path -LiteralPath $NaxSrc).Path
$zig = Resolve-Zig
$env:PATH = "$(Split-Path $zig);$env:PATH"

if (-not $Source) { $Source = 'examples/web_counter/web_counter.n' }
if (-not [System.IO.Path]::IsPathRooted($Source)) {
    $Source = Join-Path $ProjectRoot $Source
}
if (-not (Test-Path -LiteralPath $Source)) { throw "missing Web source: $Source" }
if (-not $Output) {
    $stem = [System.IO.Path]::GetFileNameWithoutExtension($Source)
    $Output = Join-Path $ProjectRoot ".naxui\build\web\$stem.exe"
}
if (-not [System.IO.Path]::IsPathRooted($Output)) {
    $Output = Join-Path $ProjectRoot $Output
}
if (-not $Output.EndsWith('.exe')) { $Output += '.exe' }
$outDir = Split-Path -Parent $Output
if ($outDir) { New-Item -ItemType Directory -Force -Path $outDir | Out-Null }

$nativeDir = Join-Path $ProjectRoot '.naxui\build\native\win32\gnu'
New-Item -ItemType Directory -Force -Path $nativeDir | Out-Null
$entropyObj = Join-Path $nativeDir 'win32_entropy.obj'
Write-Host '== zig cc web/win32_entropy.c =='
& $zig cc -target x86_64-windows-gnu -O2 -c (Join-Path $Root 'web/win32_entropy.c') -o $entropyObj
if ($LASTEXITCODE -ne 0) { throw 'zig failed to compile web/win32_entropy.c' }

$secureObj = Join-Path $nativeDir 'win32_secure.obj'
Write-Host '== zig cc web/win32_secure.c =='
& $zig cc -target x86_64-windows-gnu -O2 -c (Join-Path $Root 'web/win32_secure.c') -o $secureObj
if ($LASTEXITCODE -ne 0) { throw 'zig failed to compile web/win32_secure.c' }

$advapi = Find-SdkLib 'Advapi32.Lib'
Write-Host "== nax build $Source =="
$nativeLinkFlags = @(
    $entropyObj.Replace('\', '/'),
    $secureObj.Replace('\', '/'),
    $advapi.Replace('\', '/')
) -join ' '
& $nax build --target windows_amd64 -o $Output --ldflags $nativeLinkFlags $Source
if ($LASTEXITCODE -ne 0) { throw "nax build failed for $Source" }
if (-not (Test-Path -LiteralPath $Output)) { throw "nax build did not produce $Output" }
Write-Host "built $Output ($((Get-Item -LiteralPath $Output).Length) bytes)"
