# Fetches the parts of Qt we use from its official server into C:\Qt\<version>\msvc2022_64, checking every file.
# (aqtinstall 3.3 does not know the folders of Qt 6.12 for Windows.)
param([string]$Version = "6.12.1", [string]$To = "C:\Qt")
$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"
$v = $Version.Replace(".", "")
$base = "https://download.qt.io/online/qtsdkrepository/windows_x86/desktop/qt6_$v/qt6_${v}_msvc2022_64"
$want = @("qt.qt6.$v.win64_msvc2022_64") + (@("qtmultimedia", "qtshadertools", "qtwebsockets", "qtimageformats", "qtwebview") | ForEach-Object { "qt.qt6.$v.addons.$_.win64_msvc2022_64" })
$skip = "qttranslations|qtdoc|opengl32sw|qtlottie"
$work = Join-Path $env:TEMP "qt-parts"
New-Item -ItemType Directory $work, "$To\$Version\msvc2022_64" -Force | Out-Null
[xml]$list = (Invoke-WebRequest "$base/Updates.xml" -UseBasicParsing).Content
foreach ($p in $list.Updates.PackageUpdate) {
    if ($want -notcontains $p.Name) { continue }
    foreach ($a in ($p.DownloadableArchives -split ",\s*")) {
        if (-not $a -or $a -match $skip) { continue }
        $url = "$base/$($p.Name)/$($p.Version)$a"
        $file = Join-Path $work $a
        & curl.exe -sSfL --retry 4 -o $file $url
        if ($LASTEXITCODE -ne 0) { throw "Could not fetch $a" }
        $sum = (& curl.exe -sSfL --retry 4 "$url.sha1").Trim().Split()[0]
        if ((Get-FileHash $file -Algorithm SHA1).Hash -ne $sum) { throw "$a is damaged" }
        & 7z x -y -bso0 -bsp0 "-o$To\$Version\msvc2022_64" $file
        if ($LASTEXITCODE -ne 0) { throw "Could not unpack $a" }
        "$a"
        Remove-Item $file
    }
}
# Some archives bring the folders "6.12.1\msvc2022_64" along.
$inner = "$To\$Version\msvc2022_64\$Version\msvc2022_64"
if (Test-Path $inner) { Copy-Item "$inner\*" "$To\$Version\msvc2022_64" -Recurse -Force; Remove-Item "$To\$Version\msvc2022_64\$Version" -Recurse -Force }
if (-not (Test-Path "$To\$Version\msvc2022_64\lib\cmake\Qt6\Qt6Config.cmake")) { Get-ChildItem "$To\$Version\msvc2022_64" | Select-Object Name; throw "Qt is not where it should be" }
