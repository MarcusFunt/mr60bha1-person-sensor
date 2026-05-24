param(
  [switch]$FirmwareOnly,
  [switch]$SkipHashCheck
)

$ErrorActionPreference = "Stop"

$firmwareUrl = "https://files.seeedstudio.com/wiki/60GHzradar/new_res/UART_MR60BHA1-230904.bin"
$packageMakeUrl = "https://files.seeedstudio.com/wiki/60GHzradar/new_res/PackageMake-v1.1.1.zip"
$expectedSha256 = "69E9EEC36758A346A5CDD81A57062ACC8838928ACA1AC8121C9651A74FCD157A"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
$vendorDir = Join-Path $repoRoot "vendor"
$firmwarePath = Join-Path $vendorDir "UART_MR60BHA1-230904.bin"
$hashPath = Join-Path $vendorDir "UART_MR60BHA1-230904.bin.sha256.txt"
$packagePath = Join-Path $vendorDir "PackageMake-v1.1.1.zip"

New-Item -ItemType Directory -Force -Path $vendorDir | Out-Null

Write-Host "Downloading MR60BHA1 UART firmware..."
Write-Host $firmwareUrl
Invoke-WebRequest -Uri $firmwareUrl -OutFile $firmwarePath -UseBasicParsing

$hash = (Get-FileHash -Algorithm SHA256 -Path $firmwarePath).Hash
"$hash  UART_MR60BHA1-230904.bin" | Set-Content -Path $hashPath -Encoding ASCII

if (-not $SkipHashCheck -and $hash -ne $expectedSha256) {
  throw "SHA256 mismatch. Expected $expectedSha256 but got $hash. If Seeed intentionally changed the file, inspect it first and rerun with -SkipHashCheck."
}

Write-Host "Saved $firmwarePath"
Write-Host "SHA256 $hash"

if (-not $FirmwareOnly) {
  Write-Host "Downloading Seeed PackageMake tool..."
  Write-Host $packageMakeUrl
  Invoke-WebRequest -Uri $packageMakeUrl -OutFile $packagePath -UseBasicParsing
  $packageHash = (Get-FileHash -Algorithm SHA256 -Path $packagePath).Hash
  "$packageHash  PackageMake-v1.1.1.zip" | Set-Content -Path (Join-Path $vendorDir "PackageMake-v1.1.1.zip.sha256.txt") -Encoding ASCII
  Write-Host "Saved $packagePath"
  Write-Host "SHA256 $packageHash"
}
