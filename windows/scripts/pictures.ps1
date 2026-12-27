# Runs the finished program on Windows with made-up songs and keeps pictures of its pages.
# Lines of pictures.txt: name, options. A name starting with "desktop" is a photo of the whole screen with the program's real windows on it.
Set-Location (Split-Path $PSScriptRoot)
$env:QSG_RHI_PREFER_SOFTWARE_RENDERER = "1"; $env:AMVON_SILENT = "1"
New-Item -ItemType Directory pictures -Force | Out-Null
Add-Type -AssemblyName System.Drawing, System.Windows.Forms
Add-Type -Namespace Amvon -Name Dpi -MemberDefinition '[DllImport("user32.dll")] public static extern bool SetProcessDPIAware();'
[Amvon.Dpi]::SetProcessDPIAware() | Out-Null
$failed = 0
Get-Content scripts\pictures.txt | Where-Object { $_ -and -not $_.StartsWith("#") } | ForEach-Object {
    $name, $options = $_ -split "\s+", 2
    $env:AMVON_WORKSPACE = "$env:TEMP\amvon-pictures\$name"
    New-Item -ItemType Directory "$env:AMVON_WORKSPACE\Libraries\Default" -Force | Out-Null
    Copy-Item ..\samples\*.pro "$env:AMVON_WORKSPACE\Libraries\Default"
    $picture = "$PWD\pictures\$name.png"
    if ($name.StartsWith("desktop")) {
        $p = Start-Process "dist\Amvon\Amvon.exe" -ArgumentList $options -PassThru -RedirectStandardError "pictures\$name.log"
        Start-Sleep 6
        $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
        $i = New-Object System.Drawing.Bitmap $b.Width, $b.Height
        $g = [System.Drawing.Graphics]::FromImage($i)
        try { $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size); $i.Save($picture) } catch { "$name no photo: $_" }
        if ($p.HasExited) { "$name ended by itself ($($p.ExitCode))"; $failed++ }
        else {
            "{0}: {1:N0} MB of memory, {2:N1} s of processor time" -f $name, ($p.WorkingSet64 / 1MB), $p.TotalProcessorTime.TotalSeconds
            # The window in front first, then the one behind it.
            1..3 | ForEach-Object { if (-not $p.HasExited) { $p.Refresh(); $p.CloseMainWindow() | Out-Null; $p.WaitForExit(3000) | Out-Null } }
            if (-not $p.HasExited) { "$name did not close"; $p.Kill(); $failed++ }
        }
        Get-ChildItem "$env:AMVON_WORKSPACE\Settings\Amvon\Problems" -ErrorAction SilentlyContinue | Copy-Item -Destination { "pictures\$name " + $_.Name }
    } else {
        $p = Start-Process "dist\Amvon\Amvon.exe" -ArgumentList "$options --wait 4 --snapshot `"$picture`"" -PassThru -RedirectStandardError "pictures\$name.log"
        if (-not $p.WaitForExit(60000)) { $p.Kill(); "$name did not end" }
    }
    if (Test-Path $picture) { "$name ok" } else { "$name FAILED ($($p.ExitCode))"; $failed++ }
    Get-Content "pictures\$name.log" -ErrorAction SilentlyContinue | Select-Object -First 20
}
exit $failed
