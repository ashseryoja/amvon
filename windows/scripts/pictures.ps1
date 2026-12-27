# Runs the finished program on Windows with made-up songs and keeps pictures of its pages.
Set-Location (Split-Path $PSScriptRoot)
$env:QSG_RHI_PREFER_SOFTWARE_RENDERER = "1"; $env:AMVON_SILENT = "1"; $env:AMVON_WORKSPACE = "$env:TEMP\amvon-pictures"
New-Item -ItemType Directory pictures, "$env:AMVON_WORKSPACE\Libraries\Default" -Force | Out-Null
Copy-Item ..\samples\*.pro "$env:AMVON_WORKSPACE\Libraries\Default"
$failed = 0
Get-Content scripts\pictures.txt | Where-Object { $_ -and -not $_.StartsWith("#") } | ForEach-Object {
    $name, $options = $_ -split "\s+", 2
    $p = Start-Process "dist\Amvon\Amvon.exe" -ArgumentList "$options --wait 4 --snapshot pictures\$name.png" -PassThru -RedirectStandardError "pictures\$name.log"
    if (-not $p.WaitForExit(60000)) { $p.Kill(); "$name did not end" }
    if (Test-Path "pictures\$name.png") { "$name ok" } else { "$name FAILED ($($p.ExitCode))"; Get-Content "pictures\$name.log" | Select-Object -First 20; $failed++ }
}
exit $failed
