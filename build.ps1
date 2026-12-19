$ErrorActionPreference = 'Stop'
Copy-Item Radar.vcxproj base/Plugins/Radar/
Copy-Item src/* base/Plugins/Radar/src/
Copy-Item json/single_include/nlohmann/json.hpp base/Plugins/Radar/src/
Push-Location base
try {
    msbuild Radar.sln /m /p:Platform=x64 /p:Configuration=Release /p:PlatformToolset=v143
    if ($LASTEXITCODE) { throw 'MSBuild failed' }
} finally { Pop-Location }
$d='stage/Plugins/Radar_extended'
New-Item -ItemType Directory -Force $d | Out-Null
Copy-Item base/x64/Release/Plugins/Radar_extended/Radar_extended.dll $d
Copy-Item base/Plugins/Radar/lang,assets $d -Recurse
Copy-Item json/LICENSE.MIT "$d/json-license.txt"
Compress-Archive -Path stage/Plugins -DestinationPath Radar_extended.zip -Force
Expand-Archive Radar_extended.zip verify -Force
foreach ($f in 'Radar_extended.dll','assets/icons.png','assets/icons.json','lang/en.json') {
    if (!(Test-Path "verify/Plugins/Radar_extended/$f")) { throw $f }
}
