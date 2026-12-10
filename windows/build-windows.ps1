$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root "build-win"

if (-not (Test-Path (Join-Path $Root "third_party/ggml/CMakeLists.txt"))) {
    Write-Host "Fetching ggml into third_party/ggml..."
    git clone --depth 1 https://github.com/ggml-org/ggml.git (Join-Path $Root "third_party/ggml")
}

cmake -S $PSScriptRoot -B $BuildDir -DCMAKE_BUILD_TYPE=Release
cmake --build $BuildDir --config Release -j

Write-Host "Windows build complete: $BuildDir"
