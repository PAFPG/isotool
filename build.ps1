[CmdletBinding()]
param(
    [ValidateSet('dev', 'release', 'memwatch', 'unit', 'asan')]
    [string]$BuildType = 'dev',
    [ValidateSet('TCC', 'clang')]
    [string]$Compiler = 'TCC',
    [ValidateSet('win32', 'win64')]
    [string]$Arch = 'win64',
    [ValidateSet('native', 'sse2', 'sse42', 'avx2')]
    [string]$Optimization = 'native',
    [ValidateSet('msvc', 'mingw-ucrt', 'mingw-msvcrt')]
    [string]$Toolchain = 'mingw-ucrt',
    [ValidateSet('static', 'dynamic')]
    [string]$MsvcRuntime = 'static',
    [ValidateSet('no', 'yes')]
    [string]$Upx = 'no',
    [string]$OutputPath,
    [hashtable]$VersionMetadata
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
Set-Location -LiteralPath $repoRoot
. (Join-Path $repoRoot 'scripts\build-common.ps1')
Assert-BuildConfiguration
$compilerPath = Resolve-BuildCompiler
$compileFlags = @(Get-BuildFlags -CompilerPath $compilerPath)

$buildDir = Join-Path $repoRoot 'build'
New-Item -ItemType Directory -Path $buildDir -Force | Out-Null
if ($BuildType -eq 'unit') {
    if (-not $OutputPath) { $OutputPath = 'build\md5-unit.dll' }
    $dllPath = Resolve-RepoPath $OutputPath
    if ([IO.Path]::GetExtension($dllPath) -ine '.dll') { throw 'Unit OutputPath must name a .dll for the MD5 ctypes suite.' }
    New-Item -ItemType Directory -Path (Split-Path -Parent $dllPath) -Force | Out-Null
    $exports = if ($Compiler -eq 'TCC') { @('-rdynamic') }
    elseif ($Toolchain -eq 'msvc') { @('-Wl,/export:md5Init', '-Wl,/export:md5Update', '-Wl,/export:md5Finalize') }
    else { @('-Wl,--export-all-symbols') }
    Remove-Item -LiteralPath $dllPath -Force -ErrorAction SilentlyContinue
    Invoke-BuildCommand $compilerPath ($compileFlags + @('-shared', 'src\md5.c') + $exports + @('-o', $dllPath)) 'MD5 unit library compilation failed.'
    Assert-BuildOutput $dllPath
    $previousDll = $env:MD5_TEST_DLL
    try {
        $env:MD5_TEST_DLL = $dllPath
        Invoke-BuildCommand 'python' @('-m', 'pytest', '-q', '-x', 'e2e\test_md5.py', '--basetemp', (Join-Path $buildDir 'pytest-unit')) 'MD5 unit suite failed (Python architecture must match -Arch).'
    }
    finally { $env:MD5_TEST_DLL = $previousDll }
    return
}
if (-not $OutputPath) {
    $suffix = if ($BuildType -eq 'dev') { '' } else { "-$BuildType" }
    $OutputPath = "build\isotool$suffix.exe"
}
$resolvedOutputPath = Resolve-RepoPath $OutputPath
New-Item -ItemType Directory -Path (Split-Path -Parent $resolvedOutputPath) -Force | Out-Null
$sourcePaths = @(Get-ChildItem -Path 'src\*.c', 'src\commands\*.c' -File |
    Where-Object Name -ne 'memwatch.c' | Sort-Object FullName |
    Select-Object -ExpandProperty FullName)
$compileFlags += '-Isrc'
if ($BuildType -ne 'release') { $compileFlags += '-DISO_TOOL_BUILD_DEBUG' }

$versionHeader = Join-Path $repoRoot 'src\version.h'
. (Join-Path $repoRoot 'scripts\version-common.ps1')
Invoke-VersionedAction -RepoRoot $repoRoot -GeneratedPaths 'src\version.h' -Metadata $VersionMetadata -Action {
    param($metadata)
    $header = Get-Content -LiteralPath (Join-Path $repoRoot 'src\version.h.in') -Raw
    $values = @{
        VERSION = $metadata.Version
        BUILD_NUMBER = $metadata.BuildNumber
        BUILD_DATE = $metadata.BuildDate
        BUILD_FLAVOR = $(if ($BuildType -eq 'release') { 'release' } else { 'debug' })
        COMPILER = $Compiler
        ARCHITECTURE = $(if ($Arch -eq 'win64') { 'x64' } else { 'x86' })
        OPTIMIZATION = $Optimization
    }
    foreach ($key in $values.Keys) { $header = $header.Replace("@ISO_TOOL_$key@", [string]$values[$key]) }
    Set-Content -LiteralPath $versionHeader -Value $header -Encoding ascii
    Remove-Item -LiteralPath $resolvedOutputPath -Force -ErrorAction SilentlyContinue

    if ($BuildType -eq 'memwatch') {
        $compileFlags += @('-DMEMWATCH', '-DMEMWATCH_STDIO')
        # Compile the runtime separately so it is not force-included into itself.
        $memwatchObject = Join-Path (Split-Path -Parent $resolvedOutputPath) ("memwatch-{0}.obj" -f [guid]::NewGuid().ToString('N'))
        try {
            Invoke-BuildCommand $compilerPath ($compileFlags + @('-c', 'src\memwatch.c', '-o', $memwatchObject)) 'MEMWATCH runtime compilation failed.'
            $arguments = $compileFlags + @('-include', 'src\memwatch_include.h') + $sourcePaths + @($memwatchObject, '-lws2_32', '-o', $resolvedOutputPath)
            Invoke-BuildCommand $compilerPath $arguments 'Compilation failed.'
        }
        finally { Remove-Item -LiteralPath $memwatchObject -Force -ErrorAction SilentlyContinue }
    }
    else {
        Invoke-BuildCommand $compilerPath ($compileFlags + $sourcePaths + @('-lws2_32', '-o', $resolvedOutputPath)) 'Compilation failed.'
    }
    Assert-BuildOutput $resolvedOutputPath
    Copy-AsanRuntime $compilerPath $resolvedOutputPath
    if ($BuildType -eq 'release') {
        Set-VersionResource -RepoRoot $repoRoot -ExePath $resolvedOutputPath -Metadata $metadata
    }
    Compress-BuildOutput $resolvedOutputPath
}
Write-Host "[build] OK: $resolvedOutputPath ($BuildType, $Compiler, $Arch/$Optimization)"
