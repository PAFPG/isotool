[CmdletBinding(DefaultParameterSetName = 'Package')]
param(
    [Parameter(Mandatory = $true, ParameterSetName = 'Package')]
    [string]$PackageRoot,
    [AllowEmptyString()]
    [string]$FixtureRoot = '',
    [Parameter(Mandatory = $true)]
    [string]$WorkRoot,
    [Parameter(Mandatory = $true, ParameterSetName = 'Executable')]
    [string]$ExePath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($PSCmdlet.ParameterSetName -eq 'Package') {
    $ExePath = Join-Path $PackageRoot 'isotool.exe'
    if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
        throw 'The baseline package is missing isotool.exe.'
    }
}
if (-not (Test-Path -LiteralPath $ExePath -PathType Leaf)) {
    throw "The E2E executable was not found: $ExePath"
}
$exe = (Resolve-Path -LiteralPath $ExePath).ProviderPath

function Invoke-IsoTool {
    param([string[]]$Arguments)

    $output = & $exe @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "isotool $($Arguments[0]) failed (exit $LASTEXITCODE): $($output -join [Environment]::NewLine)"
    }
    $output -join [Environment]::NewLine
}

function Set-BothEndian {
    param([byte[]]$Buffer, [int]$Offset, [int]$Width, [int]$Value)

    for ($i = 0; $i -lt $Width; $i++) {
        $octet = ($Value -shr (8 * $i)) -band 255
        $Buffer[$Offset + $i] = $octet
        $Buffer[$Offset + 2 * $Width - 1 - $i] = $octet
    }
}

function Write-DirectoryRecord {
    param([int]$Offset, [int]$Lba, [int]$Size, [byte[]]$Identifier, [switch]$Directory)

    $length = 33 + $Identifier.Length
    $length += $length % 2
    $image[$Offset] = $length
    Set-BothEndian $image ($Offset + 2) 4 $Lba
    Set-BothEndian $image ($Offset + 10) 4 $Size
    ([byte[]]@(126, 1, 1, 12, 0, 0, 0)).CopyTo($image, $Offset + 18)
    if ($Directory) { $image[$Offset + 25] = 2 }
    Set-BothEndian $image ($Offset + 28) 2 1
    $image[$Offset + 32] = $Identifier.Length
    $Identifier.CopyTo($image, $Offset + 33)
    $length
}

# One ISO 9660 volume: descriptors, two path tables, root directory and one file.
$blockSize = 2048
$blockCount = 22
$rootLba = 20
$fileLba = 21
$image = [byte[]]::new($blockSize * $blockCount)
$ascii = [Text.Encoding]::ASCII
$payload = $ascii.GetBytes("ISO Tool release smoke`r`n")
$pvd = 16 * $blockSize
$terminator = 17 * $blockSize
foreach ($offset in @($pvd, $terminator)) {
    $ascii.GetBytes('CD001').CopyTo($image, $offset + 1)
    $image[$offset + 6] = 1
}
$image[$pvd] = 1
$image[$terminator] = 255
$ascii.GetBytes(('ISO_TOOL_SMOKE').PadRight(32)).CopyTo($image, $pvd + 40)
Set-BothEndian $image ($pvd + 80) 4 $blockCount
Set-BothEndian $image ($pvd + 120) 2 1
Set-BothEndian $image ($pvd + 124) 2 1
Set-BothEndian $image ($pvd + 128) 2 $blockSize
Set-BothEndian $image ($pvd + 132) 4 10
$image[$pvd + 140] = 18
$image[$pvd + 151] = 19
$image[$pvd + 881] = 1
[byte[]]$littlePath = @(1, 0, $rootLba, 0, 0, 0, 1, 0, 0, 0)
[byte[]]$bigPath = @(1, 0, 0, 0, 0, $rootLba, 0, 1, 0, 0)
$littlePath.CopyTo($image, 18 * $blockSize)
$bigPath.CopyTo($image, 19 * $blockSize)

$null = Write-DirectoryRecord ($pvd + 156) $rootLba $blockSize @(0) -Directory
$rootOffset = $rootLba * $blockSize
$rootOffset += Write-DirectoryRecord $rootOffset $rootLba $blockSize @(0) -Directory
$rootOffset += Write-DirectoryRecord $rootOffset $rootLba $blockSize @(1) -Directory
$null = Write-DirectoryRecord $rootOffset $fileLba $payload.Length ($ascii.GetBytes('SMOKE.TXT;1'))
$payload.CopyTo($image, $fileLba * $blockSize)

$isoPath = Join-Path $WorkRoot 'smoke.iso'
$exportPath = Join-Path $WorkRoot 'exported.txt'
[IO.File]::WriteAllBytes($isoPath, $image)
$null = Invoke-IsoTool @('verify', $isoPath)
$listing = Invoke-IsoTool @('dir', $isoPath)
if ($listing -notmatch '\bSMOKE\.TXT\b') {
    throw "The ISO directory listing did not contain SMOKE.TXT: $listing"
}
$null = Invoke-IsoTool @('export-file', $isoPath, $fileLba, $exportPath)
if ([Convert]::ToBase64String([IO.File]::ReadAllBytes($exportPath)) -cne [Convert]::ToBase64String($payload)) {
    throw 'The extracted file did not match the synthetic ISO payload.'
}
Write-Host '[release-smoke] Verified a synthetic ISO, listed SMOKE.TXT and checked the exported bytes.'
