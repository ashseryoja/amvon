# Installs the program, starts it, opens a song and removes it again, as a person would, without questions.
$ErrorActionPreference = "Stop"
Set-Location (Split-Path $PSScriptRoot)
$failed = 0
function Check([string]$what, [bool]$good) { if ($good) { "installer: $what ok" } else { "installer: $what FAILED ()"; $script:failed++ } }
$setup = Get-ChildItem dist\Amvon-*-Setup.exe -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $setup) { "installer: there is none FAILED ()"; exit 1 }
"{0:N0} MB in {1}" -f ($setup.Length / 1MB), $setup.Name
New-Item -ItemType Directory pictures -Force | Out-Null
$key = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6B0C6B52-7E0D-4B52-9F6E-3A1D0B7C24E1}_is1"
$p = Start-Process $setup.FullName -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/TASKS="desktopicon,files"', "/LOG=`"$PWD\pictures\installer.txt`"" -PassThru -Wait
Check "installs" ($p.ExitCode -eq 0 -and (Test-Path $key))
$folder = (Get-ItemProperty $key).InstallLocation.TrimEnd("\")
Check "for this person only" ($folder.StartsWith($env:LOCALAPPDATA))
Check "Start menu" (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Amvon.lnk")
Check "desktop icon" (Test-Path "$([Environment]::GetFolderPath('Desktop'))\Amvon.lnk")
Check "opens .pro" ((Get-ItemProperty "HKCU:\Software\Classes\.pro\OpenWithProgids").PSObject.Properties.Name -contains "Amvon.Presentation")

# Nothing of Qt or of the compiler is in the path: only what was installed.
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"; $env:AMVON_SILENT = "1"; $env:QSG_RHI_PREFER_SOFTWARE_RENDERER = "1"
$env:AMVON_WORKSPACE = "$env:TEMP\amvon-installed\Рабочая папка"
$song = Get-ChildItem ..\samples\*.pro | Select-Object -First 1
$p = Start-Process "$folder\Amvon.exe" -ArgumentList "`"$($song.FullName)`" --wait 4 --snapshot `"$PWD\pictures\installed.png`"" -PassThru -RedirectStandardError "pictures\installed.log"
if (-not $p.WaitForExit(60000)) { $p.Kill() }
Check "starts and opens a song" (Test-Path pictures\installed.png)

# The next version over this one, then away with it.
$p = Start-Process $setup.FullName -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru -Wait
Check "installs over itself" ($p.ExitCode -eq 0)
$p = Start-Process "$folder\unins000.exe" -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru -Wait
for ($i = 0; $i -lt 40 -and (Test-Path "$folder\Amvon.exe"); $i++) { Start-Sleep -Milliseconds 500 }
Check "removes everything it brought" (-not (Test-Path "$folder\Amvon.exe") -and -not (Test-Path $key) -and -not (Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Amvon.lnk"))
Check "leaves the songs" (Test-Path "$env:AMVON_WORKSPACE\Settings")
exit $failed
