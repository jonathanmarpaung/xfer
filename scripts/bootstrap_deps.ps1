param([switch]$CoreOnly)
$ErrorActionPreference = "Stop"
$RootDir = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$TpDir = Join-Path $RootDir "third_party"
New-Item -ItemType Directory -Force -Path $TpDir | Out-Null

function Clone-Dep($Name, $Url, $Ref) {
  $Dest = Join-Path $TpDir $Name
  if ((Test-Path $Dest) -and ((Get-ChildItem -Force $Dest).Count -gt 0)) {
    Write-Host "[skip] $Name already exists"
    return
  }
  if (Test-Path $Dest) { Remove-Item -Recurse -Force $Dest }
  if ($Ref) {
    Write-Host "[fetch] $Name ($Ref)"
    git clone -c advice.detachedHead=false --depth 1 --branch $Ref $Url $Dest
  } else {
    Write-Host "[fetch] $Name (default branch)"
    git clone -c advice.detachedHead=false --depth 1 $Url $Dest
  }
  if ($LASTEXITCODE -ne 0) {
    if (Test-Path $Dest) { Remove-Item -Recurse -Force $Dest }
    throw "Failed to clone $Name"
  }
}

Clone-Dep "xxHash"     "https://github.com/Cyan4973/xxHash.git"                 "v0.8.2"
Clone-Dep "lz4"        "https://github.com/lz4/lz4.git"                         "v1.10.0"
Clone-Dep "monocypher" "https://github.com/LoupVaillant/Monocypher.git"         "4.0.2"
Clone-Dep "utest"      "https://github.com/sheredom/utest.h.git"                ""

if (-not $CoreOnly) {
  Clone-Dep "qrcodegen" "https://github.com/nayuki/QR-Code-generator.git"       "v1.8.0"
  Clone-Dep "webview"   "https://github.com/webview/webview.git"                "0.12.0"
  Clone-Dep "nfd"       "https://github.com/btzy/nativefiledialog-extended.git" "v1.2.1"
}

Write-Host "Done. Configure with: cmake --preset win-release"
