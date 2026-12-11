$ErrorActionPreference = "Stop"
$Root = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $Root "build-win"
$ModelDir = Join-Path $Root "models"

if (-not (Test-Path (Join-Path $Root "third_party/ggml/CMakeLists.txt"))) {
    Write-Host "Fetching ggml into third_party/ggml..."
    New-Item -ItemType Directory -Force -Path (Join-Path $Root "third_party") | Out-Null
    git clone --depth 1 https://github.com/ggml-org/ggml.git (Join-Path $Root "third_party/ggml")
}

New-Item -ItemType Directory -Force -Path $ModelDir | Out-Null
$BaseUrl = "https://github.com/nova-ime/nova-model/releases/download/v1"
if (-not (Test-Path (Join-Path $ModelDir "charmap.tsv"))) {
    Write-Host "Downloading charmap.tsv..."
    Invoke-WebRequest -Uri "$BaseUrl/charmap.tsv" -OutFile (Join-Path $ModelDir "charmap.tsv")
}
if (-not (Test-Path (Join-Path $ModelDir "gpt2.gguf"))) {
    Write-Host "Downloading Chinese GPT-2 (gpt2.gguf)..."
    Invoke-WebRequest -Uri "$BaseUrl/gpt2.gguf" -OutFile (Join-Path $ModelDir "gpt2.gguf")
}
if (-not (Test-Path (Join-Path $ModelDir "gpt2-en.gguf"))) {
    Write-Host "Downloading English GPT-2 (gpt2-en.gguf)..."
    Invoke-WebRequest -Uri "https://huggingface.co/QuantFactory/gpt2-GGUF/resolve/main/gpt2.Q4_K_M.gguf" -OutFile (Join-Path $ModelDir "gpt2-en.gguf")
}

cmake -S $PSScriptRoot -B $BuildDir -DCMAKE_BUILD_TYPE=Release
cmake --build $BuildDir --config Release -j

Write-Host "Windows build complete: $BuildDir"
