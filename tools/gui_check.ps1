# gui_check.ps1 - Drives the graphical interface (imgproc --gui) automatically (Windows only).
#
# Steps, and what each one checks:
#   1. start  imgproc --gui data/scene.pgm  and wait for the main window;
#   2. apply median 3, contrast, sobel and threshold 60 through the form
#      (category list, operation list, parameter boxes, Apply), then Undo;
#   3. apply crop 500 0 10 10 and reduce 3 reject: both must FAIL and leave
#      the image, the pipeline and the undo depth unchanged;
#   4. Restore original, then Undo (a reset can be undone);
#   5. take a screenshot (docs/images/gui_main_window.png) and check that the
#      image area shows real image content;
#   6. close the window: the unsaved-changes question must appear, and
#      Cancel must keep the window open;
#   7. save through the Save dialog and compare the file byte for byte with
#      the same pipeline run as a script (imgproc --script); saving to the
#      same file again must ask before overwriting (No keeps the file);
#   8. close again: no question now (the image is saved) and the program
#      must end with exit code 0.
# Controls are found by their IDs (src/gui.c) and receive the same messages a
# mouse click sends, so the real window code runs.
#
# Usage (from the project root, after build.bat):
#     powershell -ExecutionPolicy Bypass -File tools\gui_check.ps1
# Options: -Exe PATH (default imgproc.exe)   -WorkDir DIR (default: project root)
#          -Screenshot PATH ('' = none)       -Log PATH (program output, e.g. the
#          MEMCHECK line of a build.bat memcheck build)
param(
    [string]$Exe = '',
    [string]$WorkDir = '',
    [string]$Screenshot = '<default>',
    [string]$Log = ''
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
if ($WorkDir -eq '') { $WorkDir = $project }
$WorkDir = (Resolve-Path $WorkDir).Path
if ($Exe -eq '') { $Exe = Join-Path $WorkDir 'imgproc.exe' }
if (-not [IO.Path]::IsPathRooted($Exe)) { $Exe = Join-Path $WorkDir $Exe }
if ($Screenshot -eq '<default>') { $Screenshot = Join-Path $project 'docs\images\gui_main_window.png' }
if ($Screenshot -ne '' -and -not [IO.Path]::IsPathRooted($Screenshot)) { $Screenshot = Join-Path $WorkDir $Screenshot }
if ($Log -ne '' -and -not [IO.Path]::IsPathRooted($Log)) { $Log = Join-Path $WorkDir $Log }
if (-not (Test-Path $Exe)) { throw "$Exe not found - run build.bat first" }

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class GuiWin {
    public delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsWindowEnabled(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr h, int id);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr h);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr l);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, string l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr w, StringBuilder l);
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

    // top-level window of process `pid` with class `cls` whose title starts with `title`
    public static IntPtr Find(uint pid, string cls, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((h, l) => {
            uint p; GetWindowThreadProcessId(h, out p);
            if (p != pid) return true;
            var c = new StringBuilder(256); GetClassName(h, c, 256);
            var t = new StringBuilder(512); GetWindowText(h, t, 512);
            if (c.ToString() == cls && t.ToString().StartsWith(title)) { found = h; return false; }
            return true; }, IntPtr.Zero);
        return found;
    }
    // any descendant window of class `cls` with control ID `id` (dialogs nest their controls)
    public static IntPtr Descendant(IntPtr parent, int id, string cls) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(parent, (h, l) => {
            var c = new StringBuilder(64); GetClassName(h, c, 64);
            if (GetDlgCtrlID(h) == id && c.ToString() == cls) { found = h; return false; }
            return true; }, IntPtr.Zero);
        return found;
    }
    public static string Text(IntPtr h) {             // WM_GETTEXTLENGTH, WM_GETTEXT
        int n = (int)SendMessage(h, 0x000E, IntPtr.Zero, IntPtr.Zero);
        var sb = new StringBuilder(n + 1); SendMessage(h, 0x000D, (IntPtr)(n + 1), sb); return sb.ToString();
    }
    public static int Count(IntPtr list) { return (int)SendMessage(list, 0x018B, IntPtr.Zero, IntPtr.Zero); }  // LB_GETCOUNT
    public static string Item(IntPtr list, int i) {   // LB_GETTEXTLEN, LB_GETTEXT
        int n = (int)SendMessage(list, 0x018A, (IntPtr)i, IntPtr.Zero);
        var sb = new StringBuilder(n + 1); SendMessage(list, 0x0189, (IntPtr)i, sb); return sb.ToString();
    }
}
'@

# message numbers and control IDs (see the enum in src/gui.c)
$WM_SETTEXT = 0x000C; $WM_CLOSE = 0x0010; $WM_COMMAND = 0x0111
$CB_SETCURSEL = 0x014E; $CB_FINDSTRINGEXACT = 0x0158; $LB_SETCURSEL = 0x0186; $LB_FINDSTRING = 0x018F
$ID_SAVE = 102; $ID_UNDO = 103; $ID_REDO = 104; $ID_RESET = 105
$ID_CATEGORY = 201; $ID_OPLIST = 202; $ID_APPLY = 204; $ID_PEDIT = 220
$ID_PIPELINE = 230; $ID_LOG = 231; $ID_MESSAGE = 232; $ID_STATUS = 233

$outDir = Join-Path $WorkDir 'tests\out'
New-Item -ItemType Directory -Force $outDir | Out-Null
$stdout = Join-Path $outDir 'gui_stdout.txt'
$stderr = Join-Path $outDir 'gui_stderr.txt'
$result = Join-Path $outDir 'gui_result.pgm'
$expected = Join-Path $outDir 'gui_expected.pgm'
Remove-Item $result, $expected -ErrorAction SilentlyContinue

$script:p = $null
function Save-Log {
    if ($Log -ne '') {
        $text = ''
        foreach ($f in @($stdout, $stderr)) { if (Test-Path $f) { $text += [IO.File]::ReadAllText($f) } }
        [IO.File]::WriteAllText($Log, $text)
    }
}
function Fail([string]$why) {
    if ($script:p -ne $null -and -not $script:p.HasExited) { Stop-Process $script:p -Force; $script:p.WaitForExit(3000) | Out-Null }
    Save-Log
    "FAIL: $why"
    exit 1
}
function WParam([int]$id, [int]$code) { return [IntPtr](($code -shl 16) -bor $id) }
function Wait-Window([string]$cls, [string]$title, [int]$seconds) {
    for ($i = 0; $i -lt $seconds * 10; $i++) {
        $h = [GuiWin]::Find([uint32]$script:p.Id, $cls, $title)
        if ($h -ne [IntPtr]::Zero) { return $h }
        if ($script:p.HasExited) { Fail "imgproc ended unexpectedly while waiting for '$title'" }
        Start-Sleep -Milliseconds 100
    }
    Fail "the window '$title' did not appear"
}
function Message { return [GuiWin]::Text($script:message) }
function Pipeline-Count { return [GuiWin]::Count($script:pipeline) }

# Select an operation in the form, fill in its parameter boxes and press Apply.
function Apply-Op([string]$category, [string]$name, [string[]]$params) {
    $i = [GuiWin]::SendMessage($script:combo, $CB_FINDSTRINGEXACT, [IntPtr](-1), $category).ToInt32()
    if ($i -lt 0) { Fail "category '$category' is not in the list" }
    [void][GuiWin]::SendMessage($script:combo, $CB_SETCURSEL, [IntPtr]$i, [IntPtr]::Zero)
    [void][GuiWin]::SendMessage($script:main, $WM_COMMAND, (WParam $ID_CATEGORY 1), $script:combo)  # CBN_SELCHANGE
    $j = [GuiWin]::SendMessage($script:oplist, $LB_FINDSTRING, [IntPtr](-1), "$name ").ToInt32()
    if ($j -lt 0) { Fail "operation '$name' is not in the '$category' list" }
    [void][GuiWin]::SendMessage($script:oplist, $LB_SETCURSEL, [IntPtr]$j, [IntPtr]::Zero)
    [void][GuiWin]::SendMessage($script:main, $WM_COMMAND, (WParam $ID_OPLIST 1), $script:oplist)   # LBN_SELCHANGE
    for ($k = 0; $k -lt 4; $k++) {
        $value = ''
        if ($k -lt $params.Count) { $value = $params[$k] }
        [void][GuiWin]::SendMessage([GuiWin]::GetDlgItem($script:main, $ID_PEDIT + $k), $WM_SETTEXT, [IntPtr]::Zero, $value)
    }
    if (-not [GuiWin]::IsWindowEnabled($script:apply)) { Fail "the Apply button is disabled" }
    [void][GuiWin]::SendMessage($script:main, $WM_COMMAND, (WParam $ID_APPLY 0), $script:apply)    # BN_CLICKED
    return Message
}
function Click([int]$id) {
    $b = [GuiWin]::GetDlgItem($script:main, $id)
    if (-not [GuiWin]::IsWindowEnabled($b)) { Fail "button $id is disabled" }
    [void][GuiWin]::SendMessage($script:main, $WM_COMMAND, (WParam $id 0), $b)
    return Message
}
function Expect([bool]$ok, [string]$what) { if (-not $ok) { Fail $what }; "  ok   $what" }

# ---- 1. start ----------------------------------------------------------
$script:p = Start-Process -FilePath $Exe -ArgumentList '--gui', 'data/scene.pgm' -WorkingDirectory $WorkDir `
            -RedirectStandardOutput $stdout -RedirectStandardError $stderr -WindowStyle Hidden -PassThru
$null = $script:p.Handle   # keep the handle so the exit code can be read later
$script:main = Wait-Window 'ImgprocGuiWindow' 'scene.pgm' 15
$script:combo = [GuiWin]::GetDlgItem($main, $ID_CATEGORY)
$script:oplist = [GuiWin]::GetDlgItem($main, $ID_OPLIST)
$script:apply = [GuiWin]::GetDlgItem($main, $ID_APPLY)
$script:pipeline = [GuiWin]::GetDlgItem($main, $ID_PIPELINE)
$script:message = [GuiWin]::GetDlgItem($main, $ID_MESSAGE)
$status = [GuiWin]::GetDlgItem($main, $ID_STATUS)
"GUI check"
Expect ([GuiWin]::IsWindowVisible($main)) "main window visible (although started hidden)"
Expect ((Message).StartsWith('Loaded data/scene.pgm: 320x240')) "image loaded from the command line: $(Message)"
Expect ((Pipeline-Count) -eq 1 -and -not [GuiWin]::IsWindowEnabled([GuiWin]::GetDlgItem($main, $ID_UNDO))) "pipeline has only 'Load image', Undo disabled"

# ---- 2. the completion-standard pipeline ---------------------------------
$m = Apply-Op 'Spatial filters' 'median' @('3');            Expect ($m.StartsWith('OK: median 3')) $m
$m = Apply-Op 'Intensity & histogram' 'contrast' @();        Expect ($m.StartsWith('OK: contrast')) $m
$m = Apply-Op 'Edge detection' 'sobel' @();                  Expect ($m.StartsWith('OK: sobel')) $m
$m = Apply-Op 'Intensity & histogram' 'threshold' @('60');  Expect ($m.StartsWith('OK: threshold 60')) $m
Expect ((Pipeline-Count) -eq 5) "pipeline shows load + 4 operations"
$e = [GuiWin]::Item($pipeline, 1)
Expect ($e.StartsWith('1. median filter, 3x3') -and $e.EndsWith('[median 3]')) "pipeline entry: $e"
$m = Click $ID_UNDO;                                         Expect ($m -eq 'Undone: threshold 60') $m
Expect ((Pipeline-Count) -eq 4 -and [GuiWin]::IsWindowEnabled([GuiWin]::GetDlgItem($main, $ID_REDO))) "after Undo: 3 operations, Redo enabled"

# ---- 3. failing operations leave everything unchanged --------------------
$before = [GuiWin]::Text($status)
$m = Apply-Op 'Geometric transforms' 'crop' @('500', '0', '10', '10')
Expect ($m.StartsWith('FAILED: crop 500 0 10 10') -and $m.EndsWith('The current image was not changed.')) $m
$m = Apply-Op 'Geometric transforms' 'reduce' @('3', 'reject')
Expect ($m.StartsWith('FAILED: reduce 3 reject') -and $m.Contains('not divisible')) $m
Expect ((Pipeline-Count) -eq 4 -and [GuiWin]::Text($status) -eq $before) "pipeline, statistics and undo/redo depth unchanged"
$m = Apply-Op 'Spatial filters' 'median' @('', '')
Expect ($m.StartsWith('Invalid parameters: wrong number of parameters')) $m

# ---- 4. reset is undoable --------------------------------------------------
$m = Click $ID_RESET;   Expect ((Pipeline-Count) -eq 1) "Restore original: pipeline empty ($m)"
$m = Click $ID_UNDO;    Expect ((Pipeline-Count) -eq 4 -and [GuiWin]::Text($status) -eq $before) "Undo of the reset brings the result back ($m)"
Expect ([GuiWin]::Text($status).Contains('UNSAVED changes') -and [GuiWin]::Text($main) -eq 'scene.pgm * - imgproc GUI') "status bar and title (*) show unsaved changes"

# ---- 5. screenshot (with Canny selected, so the form shows three parameters) ----
$i = [GuiWin]::SendMessage($combo, $CB_FINDSTRINGEXACT, [IntPtr](-1), 'Edge detection').ToInt32()
[void][GuiWin]::SendMessage($combo, $CB_SETCURSEL, [IntPtr]$i, [IntPtr]::Zero)
[void][GuiWin]::SendMessage($main, $WM_COMMAND, (WParam $ID_CATEGORY 1), $combo)
$i = [GuiWin]::SendMessage($oplist, $LB_FINDSTRING, [IntPtr](-1), 'canny ').ToInt32()
[void][GuiWin]::SendMessage($oplist, $LB_SETCURSEL, [IntPtr]$i, [IntPtr]::Zero)
[void][GuiWin]::SendMessage($main, $WM_COMMAND, (WParam $ID_OPLIST 1), $oplist)
Start-Sleep -Milliseconds 400
$r = New-Object GuiWin+RECT
[void][GuiWin]::GetWindowRect($main, [ref]$r)
$bmp = New-Object System.Drawing.Bitmap ($r.Right - $r.Left), ($r.Bottom - $r.Top)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$dc = $g.GetHdc(); [void][GuiWin]::PrintWindow($main, $dc, 2); $g.ReleaseHdc($dc); $g.Dispose()
$colours = @{}
for ($y = [int]($bmp.Height * 0.15); $y -lt [int]($bmp.Height * 0.5); $y += 5) {
    for ($x = [int]($bmp.Width * 0.3); $x -lt [int]($bmp.Width * 0.7); $x += 5) { $colours[$bmp.GetPixel($x, $y).ToArgb()] = 1 }
}
if ($Screenshot -ne '') {
    New-Item -ItemType Directory -Force (Split-Path -Parent $Screenshot) | Out-Null
    $bmp.Save($Screenshot, [System.Drawing.Imaging.ImageFormat]::Png)
}
$size = "$($bmp.Width)x$($bmp.Height)"
$bmp.Dispose()
Expect ($colours.Count -ge 20) "image panes show image content ($($colours.Count) distinct colours sampled, window $size)"

# ---- 6. unsaved-changes question on close ------------------------------------
[void][GuiWin]::PostMessage($main, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero)
$q = Wait-Window '#32770' 'imgproc - unsaved changes' 10
[void][GuiWin]::PostMessage($q, $WM_COMMAND, [IntPtr]2, [IntPtr]::Zero)                  # IDCANCEL
for ($i = 0; $i -lt 50 -and [GuiWin]::IsWindow($q); $i++) { Start-Sleep -Milliseconds 100 }
Start-Sleep -Milliseconds 300
Expect (-not $p.HasExited -and [GuiWin]::IsWindow($main) -and (Message).StartsWith('Close cancelled')) "closing asks about unsaved changes; Cancel keeps the window open"

# ---- 7. save through the Save dialog, compare with a script run --------------
# Press "Save as...", type the path into the dialog's file name box, press Save.
function Save-Through-Dialog([string]$path) {
    [void][GuiWin]::PostMessage($main, $WM_COMMAND, (WParam $ID_SAVE 0), [GuiWin]::GetDlgItem($main, $ID_SAVE))
    $d = Wait-Window '#32770' 'Save current image' 15
    $name = [IntPtr]::Zero
    for ($i = 0; $i -lt 50 -and $name -eq [IntPtr]::Zero; $i++) {   # the dialog fills itself in after it appears
        Start-Sleep -Milliseconds 100
        $name = [GuiWin]::Descendant($d, 1001, 'Edit')                                       # Vista and later
        if ($name -eq [IntPtr]::Zero) { $name = [GuiWin]::Descendant($d, 0x47C, 'ComboBox') } # older (cmb13)
    }
    if ($name -eq [IntPtr]::Zero) { Fail "file name box of the Save dialog not found" }
    # type the path key by key (WM_CHAR): the dialog only notices typed changes, not WM_SETTEXT
    [void][GuiWin]::SendMessage($name, $WM_SETTEXT, [IntPtr]::Zero, '')
    foreach ($ch in $path.ToCharArray()) { [void][GuiWin]::SendMessage($name, 0x0102, [IntPtr][int]$ch, [IntPtr]::Zero) }
    Start-Sleep -Milliseconds 300
    if ([GuiWin]::Text($name) -ne $path) {
        [void][GuiWin]::PostMessage($d, $WM_COMMAND, [IntPtr]2, [IntPtr]::Zero)          # IDCANCEL: write nothing elsewhere
        Fail "could not type the file name into the Save dialog (got '$([GuiWin]::Text($name))')"
    }
    [void][GuiWin]::PostMessage($d, $WM_COMMAND, [IntPtr]1, [IntPtr]::Zero)              # IDOK = Save
}
Save-Through-Dialog $result
for ($i = 0; $i -lt 100 -and -not (Message).StartsWith('Saved'); $i++) { Start-Sleep -Milliseconds 100 }
Expect ((Message).StartsWith("Saved $result (P2, 320x240")) "saved through the dialog: $(Message)"
Expect (-not [GuiWin]::Text($status).Contains('UNSAVED')) "status bar: no unsaved changes after saving"

# saving again to the same file must ask first; No keeps the existing file
$hash = (Get-FileHash $result).Hash
Save-Through-Dialog $result
$q = Wait-Window '#32770' 'imgproc - file exists' 10
[void][GuiWin]::PostMessage($q, $WM_COMMAND, [IntPtr]7, [IntPtr]::Zero)                  # IDNO
for ($i = 0; $i -lt 50 -and -not (Message).StartsWith('Not written'); $i++) { Start-Sleep -Milliseconds 100 }
Expect ((Message) -eq 'Not written; the existing file was kept.' -and (Get-FileHash $result).Hash -eq $hash) "an existing file is replaced only after asking (No kept it)"

$scriptFile = Join-Path $outDir 'gui_expected_script.txt'
[IO.File]::WriteAllText($scriptFile, "load data/scene.pgm`nmedian 3`ncontrast`nsobel`nsave tests/out/gui_expected.pgm`n")
# relative path: Start-Process in PowerShell 5.1 does not quote arguments that contain spaces
$s = Start-Process -FilePath $Exe -ArgumentList '--script', 'tests/out/gui_expected_script.txt' -WorkingDirectory $WorkDir -NoNewWindow -Wait -PassThru `
     -RedirectStandardOutput (Join-Path $outDir 'gui_script_out.txt') -RedirectStandardError (Join-Path $outDir 'gui_script_err.txt')
Expect ($s.ExitCode -eq 0 -and (Test-Path $expected)) "the same pipeline as a script runs"
Expect ((Get-FileHash $result).Hash -eq (Get-FileHash $expected).Hash) "GUI result is byte-identical to the script result (median 3, contrast, sobel)"

# ---- 8. close without a question, normal exit -----------------------------------
[void][GuiWin]::PostMessage($main, $WM_CLOSE, [IntPtr]::Zero, [IntPtr]::Zero)
for ($i = 0; $i -lt 150 -and -not $p.HasExited; $i++) {
    if ([GuiWin]::Find([uint32]$p.Id, '#32770', '') -ne [IntPtr]::Zero) { Fail "a question appeared although the image was saved" }
    Start-Sleep -Milliseconds 100
}
Expect ($p.HasExited) "window closes without a question after saving"
$p.WaitForExit()
Expect ($p.ExitCode -eq 0) "imgproc exit code 0"
Save-Log
$mem = Select-String -Path $stderr -Pattern 'MEMCHECK' -SimpleMatch -ErrorAction SilentlyContinue
if ($mem) { "  $($mem.Line)" }
if ($Screenshot -ne '') { "screenshot: $Screenshot" }
"PASS: the GUI applies, undoes, resets, rejects bad operations, protects unsaved work, saves and exits normally"
