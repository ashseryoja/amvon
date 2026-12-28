# Many copies of one test class at once, on a busy computer: finds what hangs once in a while, and says where.
$env:QT_QPA_PLATFORM = 'offscreen'; $env:QSG_RHI_BACKEND = 'null'; $env:QSG_RENDER_LOOP = 'threaded'; $env:AMVON_UNSEEN = '1'
$cdb = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'
"cdb: $(Test-Path $cdb), processors: $env:NUMBER_OF_PROCESSORS"
$busy = 1..4 | ForEach-Object { Start-Process powershell -ArgumentList '-NoProfile', '-Command', 'while ($true) { [math]::Sqrt(2) | Out-Null }' -PassThru -WindowStyle Hidden }
$hung = 0; $n = 0
foreach ($round in 1..6) {
    if ($round % 2) { $env:AMVON_COARSE = '1' } else { Remove-Item Env:AMVON_COARSE -ErrorAction SilentlyContinue }
    $all = 1..8 | ForEach-Object { $n++; $p = Start-Process build\ScreensTests.exe -ArgumentList 'HandoverTests' -PassThru -WindowStyle Hidden -RedirectStandardOutput "$env:TEMP\stress-$n.txt"; $null = $p.Handle; $p | Add-Member N $n -PassThru }
    $until = (Get-Date).AddSeconds(45)
    foreach ($p in $all) {
        $left = [int]($until - (Get-Date)).TotalMilliseconds; if ($left -lt 1) { $left = 1 }
        if (-not $p.WaitForExit($left)) {
            $hung++; "HANGS: $($p.N), round $round"
            if ($hung -le 3) { & $cdb -pv -p $p.Id -c '~*kn 40; qd' 2>&1 | Select-String -NotMatch 'ModLoad|^\s*$' | Out-String -Width 200 }
            $p.Kill()
        } else {
            $said = Get-Content "$env:TEMP\stress-$($p.N).txt"
            "$($p.N), round $round, code $($p.ExitCode), $([int]($p.ExitTime - $p.StartTime).TotalSeconds) s: " + (($said | Select-String 'FAIL!|QFATAL|SPEED') -join ' | ')
        }
    }
}
$busy | ForEach-Object { $_.Kill() }
"$n runs, $hung hang"
