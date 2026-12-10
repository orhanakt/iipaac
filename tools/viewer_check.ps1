# viewer_check.ps1 - Checks the graphical viewer extension (Windows only).
#
# Starts imgproc.exe through its menu (load data/scene.pgm, apply the negative,
# View -> "original vs current"), captures the viewer window, closes it and
# checks that the program then ends normally. The screenshot is saved as
# docs/images/viewer_original_vs_current.png (usable in the report).
#
# The console is started HIDDEN on purpose: Windows passes that start-up state
# on to the program's first window, which is the case src/viewer.c handles.
#
# Usage (from the project root, after build.bat):
#     powershell -ExecutionPolicy Bypass -File tools\viewer_check.ps1
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$outDir = Join-Path $project 'docs\images'
$outPng = Join-Path $outDir 'viewer_original_vs_current.png'
New-Item -ItemType Directory -Force $outDir | Out-Null

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class ViewerWin {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    public static IntPtr Find(string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => { var sb = new StringBuilder(256); GetWindowText(h, sb, 256);
            if (sb.ToString() == title) { found = h; return false; } return true; }, IntPtr.Zero);
        return found;
    }
}
'@

$exe = Join-Path $project 'imgproc.exe'
if (-not (Test-Path $exe)) { throw "imgproc.exe not found - run build.bat first" }
$menuInput = Join-Path $env:TEMP 'imgproc_viewer_input.txt'
$menuOutput = Join-Path $env:TEMP 'imgproc_viewer_output.txt'
# 1 load, 5/1 negative, 15/4 window with original and current side by side
[IO.File]::WriteAllText($menuInput, "1`ndata/scene.pgm`n5`n1`n15`n4`n")

$p = Start-Process -FilePath $exe -WorkingDirectory $project -RedirectStandardInput $menuInput `
     -RedirectStandardOutput $menuOutput -WindowStyle Hidden -PassThru
$null = $p.Handle   # keep the handle so the exit code can be read later
$title = 'imgproc - original vs current'
$h = [IntPtr]::Zero
for ($i = 0; $i -lt 50 -and $h -eq [IntPtr]::Zero; $i++) { Start-Sleep -Milliseconds 200; $h = [ViewerWin]::Find($title) }
if ($h -eq [IntPtr]::Zero) { Stop-Process $p -Force; throw "FAIL: the viewer window did not appear" }
Start-Sleep -Milliseconds 800
$visible = [ViewerWin]::IsWindowVisible($h)

$r = New-Object ViewerWin+RECT
[void][ViewerWin]::GetWindowRect($h, [ref]$r)
$bmp = New-Object System.Drawing.Bitmap ($r.Right - $r.Left), ($r.Bottom - $r.Top)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc(); [void][ViewerWin]::PrintWindow($h, $dc, 2); $g.ReleaseHdc($dc); $g.Dispose()

# the window must show real image content, not a blank or black area
$colours = @{}
for ($y = 40; $y -lt $bmp.Height; $y += 7) { for ($x = 5; $x -lt $bmp.Width; $x += 7) { $colours[$bmp.GetPixel($x, $y).ToArgb()] = 1 } }
$bmp.Save($outPng, [System.Drawing.Imaging.ImageFormat]::Png)
$size = "$($bmp.Width)x$($bmp.Height)"
$bmp.Dispose()

[void][ViewerWin]::PostMessage($h, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)   # WM_CLOSE
if (-not $p.WaitForExit(5000)) { Stop-Process $p -Force; throw "FAIL: imgproc did not continue after the window was closed" }
$exitCode = $p.ExitCode
Remove-Item $menuInput, $menuOutput -ErrorAction SilentlyContinue

$ok = $visible -and $colours.Count -ge 20 -and $exitCode -eq 0
"window visible: $visible, size $size, distinct colours sampled: $($colours.Count), imgproc exit code: $exitCode"
"screenshot: $outPng"
if ($ok) { "PASS: the viewer shows both images and the program ends normally" } else { "FAIL"; exit 1 }
