[CmdletBinding()]
param(
    [ValidateSet('no', 'yes')]
    [string]$Upx = 'no',
    [string]$OutputPath = 'dist'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
Set-Location -LiteralPath $repoRoot
. (Join-Path $repoRoot 'scripts\version-common.ps1')
Invoke-VersionedAction -RepoRoot $repoRoot -GeneratedPaths 'src\version.h' -Action {
param($releaseMetadata)
. (Join-Path $repoRoot 'scripts\build-common.ps1')
$BuildType = 'release'
$Compiler = 'clang'
$Arch = 'win64'
$Optimization = 'sse2'
$Toolchain = 'mingw-ucrt'
$MsvcRuntime = 'static'
Assert-BuildConfiguration
$compilerPath = Resolve-BuildCompiler
[void](Get-BuildFlags $compilerPath)
$destination = if ([IO.Path]::IsPathRooted($OutputPath)) { $OutputPath } else { Join-Path $repoRoot $OutputPath }
New-Item -ItemType Directory -Path $destination -Force | Out-Null
$variants = @(
    @{ Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'sse2'; Name = 'isotool.exe' },
    @{ Toolchain = 'mingw-msvcrt'; Arch = 'win32'; Optimization = 'sse2'; Name = 'isotool-win32.exe' },
    @{ Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'sse42'; Name = 'isotool-sse42.exe' },
    @{ Toolchain = 'mingw-ucrt'; Arch = 'win64'; Optimization = 'avx2'; Name = 'isotool-avx2.exe' }
)
# Do not remove unrelated files from a user-supplied output directory.
foreach ($name in @('isotool-tcc-win64.exe', 'isotool-tcc-win32.exe', 'isotool-clang-ucrt-win64-sse2.exe')) {
    foreach ($file in @($name, ($name -replace '\.exe$', '-upx.exe'))) {
        Remove-Item -LiteralPath (Join-Path $destination $file) -Force -ErrorAction SilentlyContinue
    }
}
$assets = [Collections.Generic.List[string]]::new()
foreach ($variant in $variants) {
    $target = Join-Path $destination $variant.Name
    if ($Upx -eq 'no') {
        Remove-Item -LiteralPath ($target -replace '\.exe$', '-upx.exe') -Force -ErrorAction SilentlyContinue
    }
    & (Join-Path $repoRoot 'build.ps1') -BuildType release -Compiler clang -Arch $variant.Arch -Optimization $variant.Optimization -Toolchain $variant.Toolchain -Upx $Upx -OutputPath $target -VersionMetadata $releaseMetadata
    Assert-VersionIdentity -ExePath $target -Metadata $releaseMetadata
    if ($Upx -eq 'yes') {
        Assert-VersionIdentity -ExePath ($target -replace '\.exe$', '-upx.exe') -Metadata $releaseMetadata
    }
    $assets.Add($variant.Name)
    if ($Upx -eq 'yes') { $assets.Add(($variant.Name -replace '\.exe$', '-upx.exe')) }
    & $target --help
    if ($LASTEXITCODE -ne 0) { throw "Release help smoke test failed: $($variant.Name)" }
}
$manifestPath = Join-Path $repoRoot 'release-packages.psd1'
$manifest = Import-PowerShellDataFile -LiteralPath $manifestPath
foreach ($pattern in $manifest.Common) {
    $files = @(Get-Item -Path (Join-Path $repoRoot $pattern) -Force | ForEach-Object {
        if ($_.PSIsContainer) { Get-ChildItem -LiteralPath $_.FullName -File -Recurse -Force }
        else { $_ }
    })
    if ($files.Count -eq 0) { throw "No release assets match: $pattern" }
    foreach ($file in $files) {
        $relativePath = $file.FullName.Substring($repoRoot.Length + 1)
        $outputFile = Join-Path $destination $relativePath
        New-Item -ItemType Directory -Path (Split-Path -Parent $outputFile) -Force | Out-Null
        if ($file.FullName -ne [IO.Path]::GetFullPath($outputFile)) {
            Copy-Item -LiteralPath $file.FullName -Destination $outputFile -Force
        }
        $assets.Add($relativePath)
    }
}
$packages = @(& (Join-Path $repoRoot 'scripts\package-release.ps1') `
    -SourcePath $destination -ManifestPath $manifestPath -BuildNumber $releaseMetadata.BuildNumber -IncludeUpx:($Upx -eq 'yes'))
foreach ($package in $packages) { $assets.Add($package.Name) }
$checksums = foreach ($name in ($assets | Sort-Object)) {
    '{0} *{1}' -f (Get-FileHash -LiteralPath (Join-Path $destination $name) -Algorithm SHA256).Hash.ToLowerInvariant(), $name
}
Set-Content -LiteralPath (Join-Path $destination 'SHA256SUMS.txt') -Value $checksums -Encoding ascii
Write-Host "[release] Four clang/MinGW variants verified (Win64 UCRT, Win32 MSVCRT) in $destination"
}
