# Build El Qurra Studio di Windows memakai alat portabel di folder -Tools (isinya dijelaskan di README).
param(
  [Parameter(Mandatory)][string]$Tools,
  [string]$ObsInstall = 'C:\Program Files\obs-studio'
)
$ErrorActionPreference = 'Stop'
$Tools = (Resolve-Path $Tools).Path
New-Item -ItemType Directory -Force "$Tools\tmp" | Out-Null
$vc  = (Get-ChildItem "$Tools\msvc\VC\Tools\MSVC" | Sort-Object Name | Select-Object -Last 1).FullName
$kit = "$Tools\msvc\Windows Kits\10"
$ver = (Get-ChildItem "$kit\Include" | Sort-Object Name | Select-Object -Last 1).Name
$env:TEMP = $env:TMP = "$Tools\tmp"
$env:PATH = "$vc\bin\Hostx64\x64;$kit\bin\$ver\x64;$Tools\cmake\bin;$Tools\ninja;$env:PATH"
$env:INCLUDE = "$vc\include;$kit\Include\$ver\ucrt;$kit\Include\$ver\shared;$kit\Include\$ver\um;$kit\Include\$ver\winrt"
$env:LIB = "$vc\lib\x64;$kit\Lib\$ver\ucrt\x64;$kit\Lib\$ver\um\x64"

if (-not (Test-Path "$PSScriptRoot\build\build.ninja")) {
  cmake -S $PSScriptRoot -B "$PSScriptRoot\build" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_COMPILER=cl -DCMAKE_C_COMPILER=cl "-DCMAKE_PREFIX_PATH=$Tools\qt6" "-DOBS_SOURCE_DIR=$Tools\obs" "-DOBS_INSTALL_DIR=$ObsInstall"
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
}
cmake --build "$PSScriptRoot\build"
exit $LASTEXITCODE
