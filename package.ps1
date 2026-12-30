# Membuat release\El-Qurra-Studio dan ZIP-nya dari hasil build.
$ErrorActionPreference = 'Stop'
$out = "$PSScriptRoot\release\El-Qurra-Studio"
$plugin = "$out\el-qurra-studio"
New-Item -ItemType Directory -Force "$plugin\bin\64bit", "$plugin\data" | Out-Null
Copy-Item "$PSScriptRoot\build\el-qurra-studio.dll" "$plugin\bin\64bit" -Force
Copy-Item "$PSScriptRoot\data\*" "$plugin\data" -Recurse -Force
Copy-Item "$PSScriptRoot\installer\*.cmd", "$PSScriptRoot\LICENSE" $out -Force
Compress-Archive -Path $out -DestinationPath "$PSScriptRoot\release\El-Qurra-Studio-1.6.0-Windows.zip" -Force
Get-ChildItem $out -Recurse -File | ForEach-Object { $_.FullName.Substring($PSScriptRoot.Length + 1) }
