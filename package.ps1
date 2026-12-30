# Mengisi folder Windows dengan hasil build, siap dipasang lewat Pasang.cmd.
$ErrorActionPreference = 'Stop'
$out = "$PSScriptRoot\Windows"
$plugin = "$out\el-qurra-studio"
New-Item -ItemType Directory -Force "$plugin\bin\64bit", "$plugin\data" | Out-Null
Copy-Item "$PSScriptRoot\build\el-qurra-studio.dll" "$plugin\bin\64bit" -Force
Copy-Item "$PSScriptRoot\data\*" "$plugin\data" -Recurse -Force
Copy-Item "$PSScriptRoot\installer\*.cmd" $out -Force
Get-ChildItem $out -Recurse -File | ForEach-Object { $_.FullName.Substring($PSScriptRoot.Length + 1) }
