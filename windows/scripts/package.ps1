# Puts the program and everything it needs into dist\Amvon, and makes the installer when Inno Setup is there.
param([string]$Qt, [string]$Build = "build")
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot)
$app = "dist\Amvon"
if (Test-Path dist) { Remove-Item dist -Recurse -Force }
New-Item -ItemType Directory $app | Out-Null
Copy-Item "$Build\Amvon.exe" $app
& "$Qt\bin\windeployqt.exe" --release --qmldir src --no-translations --no-system-d3d-compiler --compiler-runtime "$app\Amvon.exe" | Out-Null
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed" }
Remove-Item "$app\vc_redist*.exe" -ErrorAction SilentlyContinue
# The runtime of Visual C++ beside the program: no installation with administrator rights is needed.
if ($env:VCToolsRedistDir) { Get-ChildItem "$env:VCToolsRedistDir\x64\Microsoft.VC*.CRT\*.dll" | Copy-Item -Destination $app }
# The licences of what others made, and what Qt says about its own parts.
Copy-Item packaging\licenses "$app\licenses" -Recurse
Copy-Item src\Design\fonts\Unbounded-OFL.txt "$app\licenses"
foreach ($part in "qtbase", "qtdeclarative", "qtimageformats", "qtmultimedia", "qtsvg", "qtwebsockets") {
    Get-ChildItem "$Qt\sbom\$part-*.spdx" -Exclude "*.source.spdx" -ErrorAction SilentlyContinue | Copy-Item -Destination "$app\licenses"
}
if (-not (Test-Path "$app\licenses\qtbase-*.spdx")) { throw "The licences of Qt's parts are missing" }
$size = (Get-ChildItem $app -Recurse | Measure-Object Length -Sum).Sum / 1MB
"{0:N0} MB in {1}" -f $size, $app
if ((Test-Path packaging\Amvon.iss) -and (Test-Path "C:\Program Files (x86)\Inno Setup 6\ISCC.exe")) {
    & "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" /Qp packaging\Amvon.iss
    if ($LASTEXITCODE -ne 0) { throw "The installer was not made" }
}
