param([string]$CompilerRoot,[string]$Python)
$ErrorActionPreference='Stop'
if (-not $CompilerRoot) {
  $scatterCompilerParent=Join-Path $PSScriptRoot '..\..\work\scatter-build\compiler'
  $CompilerRoot=(Get-ChildItem -LiteralPath $scatterCompilerParent -Directory | Select-Object -First 1).FullName
}
if (-not $Python) { $Python=(Get-Command python -ErrorAction Stop).Source }
$scatterCxx=Join-Path $CompilerRoot 'bin\clang++.exe'
$scatterWindres=Join-Path $CompilerRoot 'bin\x86_64-w64-mingw32-windres.exe'
if (-not (Test-Path -LiteralPath $scatterCxx)) { throw 'Pass -CompilerRoot pointing to a Windows LLVM-MinGW toolchain.' }
Push-Location (Join-Path $PSScriptRoot 'source')
try {
  & $Python '.\make_pipl.py'
  if ($LASTEXITCODE -ne 0) { throw 'PiPL generation failed' }
  & $scatterWindres '-i' 'ScatterLight.rc' '-o' 'ScatterLight-resource.o' '-O' 'coff'
  if ($LASTEXITCODE -ne 0) { throw 'Resource compilation failed' }
  & $scatterCxx '-std=c++17' '-O3' '-ffp-contract=off' '-static' '-shared' '-pthread' '-Wl,--no-insert-timestamp' 'scatter_core.cpp' 'scatter_plugin.cpp' 'ScatterLight-resource.o' '-o' '..\ScatterLight.aex'
  if ($LASTEXITCODE -ne 0) { throw 'Plugin compilation failed' }
} finally { Pop-Location }
Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'ScatterLight.aex') -Algorithm SHA256
