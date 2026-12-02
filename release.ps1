[CmdletBinding()]
param(
    [ValidateSet('no', 'yes')]
    [string]$Upx = 'no',
    [string]$OutputPath = 'dist',
    [switch]$RunReleaseTests,
    [ValidateSet('none', 'smoke', 'full')]
    [string]$E2E = 'smoke'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repoRoot = $PSScriptRoot
Set-Location -LiteralPath $repoRoot
$checkoutParent = Split-Path -Parent $repoRoot
$checkoutName = Split-Path -Leaf $repoRoot
$checkoutsRoot = Split-Path -Parent $checkoutParent
$smokeScript = Join-Path $repoRoot 'scripts\test-release-smoke.ps1'
if ($E2E -eq 'smoke' -and (Split-Path -Leaf $checkoutParent) -eq 'private') {
    $publicSmoke = Join-Path $checkoutsRoot "github\$checkoutName\scripts\test-release-smoke.ps1"
    if (Test-Path -LiteralPath $publicSmoke -PathType Leaf) { $smokeScript = $publicSmoke }
}
if ($E2E -eq 'smoke' -and -not (Test-Path -LiteralPath $smokeScript -PathType Leaf)) {
    throw "The public E2E smoke runner was not found: $smokeScript"
}
if ($E2E -eq 'full') {
    $suiteRoot = $repoRoot
    $fullSuite = Join-Path $suiteRoot 'e2e\test_isotool.py'
    if (-not (Test-Path -LiteralPath $fullSuite -PathType Leaf)) {
        $suiteRoot = Join-Path $checkoutsRoot "private\$checkoutName"
        $fullSuite = Join-Path $suiteRoot 'e2e\test_isotool.py'
    }
    if (-not (Test-Path -LiteralPath $fullSuite -PathType Leaf)) {
        throw "The full E2E suite requires the private checkout: $fullSuite"
    }
    $python = Join-Path $suiteRoot '.venv\Scripts\python.exe'
    if (-not (Test-Path -LiteralPath $python -PathType Leaf)) {
        $python = (Get-Command python -CommandType Application -TotalCount 1).Source
    }
}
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
if ($E2E -ne 'none') {
    $testBinary = (Resolve-Path -LiteralPath (Join-Path $destination 'isotool.exe')).ProviderPath
    $workRoot = Join-Path $repoRoot ('build\release-e2e-' + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $workRoot -Force | Out-Null
    try {
        if ($E2E -eq 'smoke') {
            Write-Host "[release] Running E2E smoke via $smokeScript against $testBinary"
            & $smokeScript -ExePath $testBinary -WorkRoot $workRoot
        }
        else {
            Write-Host "[release] Running full E2E via $fullSuite against $testBinary"
            $previousExe = $env:ISO_TOOL_EXE
            $env:ISO_TOOL_EXE = $testBinary
            try {
                & $python -B -m pytest -q -p no:cacheprovider --basetemp (Join-Path $workRoot 'pytest') $fullSuite
                if ($LASTEXITCODE -ne 0) { throw "Full E2E tests failed (exit $LASTEXITCODE)." }
            }
            finally { $env:ISO_TOOL_EXE = $previousExe }
        }
    }
    finally { Remove-Item -LiteralPath $workRoot -Recurse -Force }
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
if ($RunReleaseTests) {
    $baselineName = "isotool-$($releaseMetadata.BuildNumber).zip"
    $baseline = @($packages | Where-Object { $_.Name -eq $baselineName })
    if ($baseline.Count -ne 1) { throw "Expected one baseline release ZIP: $baselineName" }
    & (Join-Path $repoRoot 'scripts\invoke-sandbox-smoke.ps1') `
        -PackagePath $baseline[0].FullName -TestScript (Join-Path $repoRoot 'scripts\test-release-smoke.ps1')
}
$checksums = foreach ($name in ($assets | Sort-Object)) {
    '{0} *{1}' -f (Get-FileHash -LiteralPath (Join-Path $destination $name) -Algorithm SHA256).Hash.ToLowerInvariant(), $name
}
Set-Content -LiteralPath (Join-Path $destination 'SHA256SUMS.txt') -Value $checksums -Encoding ascii
Write-Host "[release] Four clang/MinGW variants verified (Win64 UCRT, Win32 MSVCRT) in $destination"
}
