$ErrorActionPreference = 'Stop'
Copy-Item Radar.vcxproj base/Plugins/Radar/
Copy-Item src/* base/Plugins/Radar/src/
Copy-Item json/single_include/nlohmann/json.hpp base/Plugins/Radar/src/
Push-Location base
try {
    msbuild Radar.sln /m /p:Platform=x64 /p:Configuration=Release /p:PlatformToolset=v143
    if ($LASTEXITCODE) { throw 'MSBuild failed' }
} finally { Pop-Location }
$d='stage/Plugins/Radar-extended'
New-Item -ItemType Directory -Force $d | Out-Null
Copy-Item base/x64/Release/Plugins/Radar-extended/Radar-extended.dll $d
Copy-Item base/Plugins/Radar/lang,assets $d -Recurse
Copy-Item json/LICENSE.MIT "$d/json-license.txt"
Compress-Archive -Path stage/Plugins -DestinationPath Radar-extended.zip -Force
Expand-Archive Radar-extended.zip verify -Force
foreach ($f in 'Radar-extended.dll','assets/icons.png','assets/icons.json','lang/en.json') {
    if (!(Test-Path "verify/Plugins/Radar-extended/$f")) { throw $f }
}
