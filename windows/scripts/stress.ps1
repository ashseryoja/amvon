# Many copies of one test class at once, on a busy computer: finds what hangs once in a while, and says where.
$cdb = 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe'
$names = 'AMVON_COARSE', 'AMVON_ALONE', 'AMVON_ANY', 'QT_QPA_PLATFORM', 'QT_QUICK_BACKEND', 'QSG_RHI_BACKEND'
$ways = [ordered]@{
    'threads of the program, exact'  = @{ QT_QPA_PLATFORM = 'offscreen'; QT_QUICK_BACKEND = 'rhi'; QSG_RHI_BACKEND = 'null' }
    'threads of the program, coarse' = @{ QT_QPA_PLATFORM = 'offscreen'; QT_QUICK_BACKEND = 'rhi'; QSG_RHI_BACKEND = 'null'; AMVON_COARSE = '1' }
    'Direct3D windows, exact'        = @{ QSG_RHI_BACKEND = 'd3d11' }
    'Direct3D windows, coarse'       = @{ QSG_RHI_BACKEND = 'd3d11'; AMVON_COARSE = '1' }
    'software of Qt, coarse, with it' = @{ QT_QPA_PLATFORM = 'offscreen'; QT_QUICK_BACKEND = 'software'; AMVON_COARSE = '1'; AMVON_ANY = '1' }
    'software of Qt, coarse, by Qt alone' = @{ QT_QPA_PLATFORM = 'offscreen'; QT_QUICK_BACKEND = 'software'; AMVON_COARSE = '1'; AMVON_ANY = '1'; AMVON_ALONE = '1' }
}
$env:QSG_RENDER_LOOP = 'threaded'; $env:QSG_RHI_PREFER_SOFTWARE_RENDERER = '1'; $env:AMVON_UNSEEN = '1'
$busy = 1..3 | ForEach-Object { Start-Process powershell -ArgumentList '-NoProfile', '-Command', 'while ($true) { [math]::Sqrt(2) | Out-Null }' -PassThru -WindowStyle Hidden }
$n = 0
foreach ($way in $ways.Keys) {
    $names | ForEach-Object { Remove-Item "Env:$_" -ErrorAction SilentlyContinue }
    $ways[$way].GetEnumerator() | ForEach-Object { Set-Item "Env:$($_.Key)" $_.Value }
    $hung = 0; $good = 0; $other = @()
    $rounds = 2; if ($way -like 'software*') { $rounds = 1 }
    foreach ($round in 1..$rounds) {
        $all = 1..8 | ForEach-Object { $n++; $p = Start-Process build\ScreensTests.exe -ArgumentList 'HandoverTests' -PassThru -WindowStyle Hidden -RedirectStandardOutput "$env:TEMP\stress-$n.txt"; $null = $p.Handle; $p | Add-Member N $n -PassThru }
        $until = (Get-Date).AddSeconds(50)
        foreach ($p in $all) {
            $left = [int]($until - (Get-Date)).TotalMilliseconds; if ($left -lt 1) { $left = 1 }
            if (-not $p.WaitForExit($left)) {
                $hung++
                if ($hung -eq 1 -and $way -notlike 'software*') { "HANGS: $way"; & $cdb -pv -p $p.Id -c '~*kn 40; qd' 2>&1 | Select-String '!|Id:|ScreensTests' | Select-String -NotMatch 'ModLoad' | Out-String -Width 160 }
                $p.Kill()
            } else {
                $said = Get-Content "$env:TEMP\stress-$($p.N).txt"
                if ($p.ExitCode -eq 0) { $good++ } else { $other += ($said | Select-String 'FAIL!|QFATAL' | ForEach-Object { $_.Line.Substring(0, [math]::Min(150, $_.Line.Length)) }) }
                if ($p.N % 8 -eq 1) { $said | Select-String 'SPEED|drawn by' | ForEach-Object { "   " + $_.Line } }
            }
        }
    }
    "WAY $way`: $good passed, $hung hung, others: "; $other | Group-Object | ForEach-Object { "      $($_.Count) x $($_.Name)" }
}
$busy | ForEach-Object { $_.Kill() }
