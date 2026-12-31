# Mengisi folder el-qurra-studio dengan hasil build, siap dipasang lewat PASANG.cmd.
$ErrorActionPreference = 'Stop'
$plugin = "$PSScriptRoot\el-qurra-studio"
New-Item -ItemType Directory -Force "$plugin\bin\64bit", "$plugin\data" | Out-Null
Copy-Item "$PSScriptRoot\build\el-qurra-studio.dll" "$plugin\bin\64bit" -Force
Copy-Item "$PSScriptRoot\data\*" "$plugin\data" -Recurse -Force
Get-ChildItem $plugin -Recurse -File | ForEach-Object { $_.FullName.Substring($PSScriptRoot.Length + 1) }
