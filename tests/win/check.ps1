# Runs the program on its own in an empty folder, types and clicks for real, and takes pictures.
# Usage: check.ps1 <Neko Desk.exe> <output folder>
param([string]$Program, [string]$Out)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -ReferencedAssemblies System.Drawing.Common, System.Drawing.Primitives @'
using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class Win {
    [StructLayout(LayoutKind.Sequential)] public struct Rect { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct Point { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] struct Mouse { public int X, Y; public uint Data, Flags, Time; public IntPtr Extra; }
    [StructLayout(LayoutKind.Sequential)] struct Key { public ushort Vk, Scan; public uint Flags, Time; public IntPtr Extra; }
    [StructLayout(LayoutKind.Explicit)] struct Either { [FieldOffset(0)] public Mouse Mouse; [FieldOffset(0)] public Key Key; }
    [StructLayout(LayoutKind.Sequential)] struct Input { public uint Type; public Either What; }
    [DllImport("user32.dll", SetLastError = true)] static extern uint SendInput(uint n, Input[] list, int size);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr FindWindow(string type, string title);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr window, out Rect r);
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(Point p);
    [DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr window, uint which);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool GetMenuItemRect(IntPtr window, IntPtr menu, uint item, out Rect r);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    public static void Press(int scan, bool down) {
        var i = new Input { Type = 1 };
        i.What.Key = new Key { Scan = (ushort)(scan & 0xFF), Flags = 8u | (down ? 0u : 2u) | ((scan & 0xE000) != 0 ? 1u : 0u) };
        if (SendInput(1, new[] { i }, Marshal.SizeOf<Input>()) != 1) throw new Exception("SendInput failed");
    }
    public static void Button(uint flags) {
        var i = new Input { Type = 0 };
        i.What.Mouse = new Mouse { Flags = flags };
        SendInput(1, new[] { i }, Marshal.SizeOf<Input>());
    }
}
/// Watches a part of the screen as fast as it can.
public sealed class Watch : IDisposable {
    readonly Rectangle area;
    readonly Bitmap picture;
    readonly Graphics graphics;
    int[] last, now;
    public Watch(int x, int y, int w, int h) {
        area = new Rectangle(x, y, w, h);
        picture = new Bitmap(w, h, PixelFormat.Format32bppRgb);
        graphics = Graphics.FromImage(picture);
        last = new int[w * h];
        now = new int[w * h];
        Changed();
    }
    public void Dispose() { graphics.Dispose(); picture.Dispose(); }
    /// Looks once: has anything changed since the last look?
    public bool Changed() {
        graphics.CopyFromScreen(area.Location, Point.Empty, area.Size);
        var bits = picture.LockBits(new Rectangle(Point.Empty, area.Size), ImageLockMode.ReadOnly, PixelFormat.Format32bppRgb);
        Marshal.Copy(bits.Scan0, now, 0, now.Length);
        picture.UnlockBits(bits);
        bool changed = false;
        for (int i = 0; i < now.Length && !changed; i++) changed = now[i] != last[i];
        (now, last) = (last, now);
        return changed;
    }
    /// Milliseconds from sending a key press to the first change on the screen; -1 when nothing changes.
    public double Answer(int scan) {
        Changed();
        var clock = Stopwatch.StartNew();
        Win.Press(scan, true);
        double at = -1;
        while (at < 0 && clock.ElapsedMilliseconds < 300) if (Changed()) at = clock.Elapsed.TotalMilliseconds;
        Win.Press(scan, false);
        return at;
    }
    /// The same for a window that changes colour at once: what the screen and the looking take by themselves.
    public double Floor(Action change) {
        Changed();
        var clock = Stopwatch.StartNew();
        change();
        while (clock.ElapsedMilliseconds < 300) if (Changed()) return clock.Elapsed.TotalMilliseconds;
        return -1;
    }
    /// Types for some seconds and tells when the screen changed, in milliseconds.
    public double[] Typing(int[] scans, double perSecond, double seconds) {
        var clock = Stopwatch.StartNew();
        var changes = new double[4096];
        int sent = 0, seen = 0;
        bool down = false;
        while (clock.Elapsed.TotalSeconds < seconds) {
            double beat = clock.Elapsed.TotalSeconds * perSecond;
            if (!down && beat >= sent) { Win.Press(scans[sent % scans.Length], true); down = true; }
            if (down && beat >= sent + 0.45) { Win.Press(scans[sent++ % scans.Length], false); down = false; }
            if (Changed() && seen < changes.Length) changes[seen++] = clock.Elapsed.TotalMilliseconds;
        }
        if (down) Win.Press(scans[sent++ % scans.Length], false);
        Sent = sent;
        Array.Resize(ref changes, seen);
        return changes;
    }
    public int Sent;
}
'@
[void][Win]::SetProcessDPIAware()
New-Item -ItemType Directory -Force $Out | Out-Null
$key = 'HKCU:\Software\enfpdev\Neko Desk'
$failed = 0

function Check([string]$name, [bool]$ok, $value) {
    Write-Host ($ok ? 'ok  ' : 'FAIL') $name ':' $value
    if (-not $ok) { $script:failed++ }
}
function Wait([double]$seconds) { # while our own window keeps working
    $end = [DateTime]::Now.AddSeconds($seconds)
    while ([DateTime]::Now -lt $end) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 5 }
}
function Shot([string]$name) {
    $b = [System.Windows.Forms.SystemInformation]::VirtualScreen
    $picture = [System.Drawing.Bitmap]::new($b.Width, $b.Height)
    $g = [System.Drawing.Graphics]::FromImage($picture)
    $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
    $picture.Save((Join-Path (Resolve-Path $Out) "$name.png"))
    $g.Dispose(); $picture.Dispose()
}
function Find([string]$type) { [Win]::FindWindow($type, [NullString]::Value) }
function Cats { Find 'NekoDeskCats' }
function CatsAt { $r = [Win+Rect]::new(); [void][Win]::GetWindowRect((Cats), [ref]$r); $r }
function Start-Neko([string[]]$options = @()) {
    $script:app = $options ? (Start-Process "$folder\Neko Desk.exe" $options -PassThru) : (Start-Process "$folder\Neko Desk.exe" -PassThru)
    Wait 4
}
function Stop-Neko { [void][Win]::PostMessage((Cats), 0x10, 0, 0); [void]$app.WaitForExit(5000); Check 'quits when asked' $app.HasExited $app.ExitCode }
function Saved([string]$name) { (Get-ItemProperty $key -ErrorAction SilentlyContinue).$name }
function Strike([int[]]$scans, [double]$perSecond) {
    foreach ($s in $scans) { [Win]::Press($s, $true); Wait 0.03; [Win]::Press($s, $false); Wait (1 / $perSecond - 0.03) }
}
function Click([int]$x, [int]$y, [switch]$Right) {
    [void][Win]::SetCursorPos($x, $y); Wait 0.2
    [Win]::Button($Right ? 8 : 2); Wait 0.05
    [Win]::Button($Right ? 16 : 4); Wait 0.4
}
function Pick([int]$item) { # a line in the open menu
    $menu = Find '#32768'
    $r = [Win+Rect]::new()
    [void][Win]::GetMenuItemRect(0, [Win]::SendMessage($menu, 0x1E1, 0, 0), $item, [ref]$r)
    Click (($r.Left + $r.Right) / 2) (($r.Top + $r.Bottom) / 2)
}

# Alone in a new folder: nothing but the one file is needed.
$folder = Join-Path $env:TEMP 'neko-alone'
New-Item -ItemType Directory -Force $folder | Out-Null
Copy-Item $Program $folder
Remove-Item $key -Recurse -ErrorAction SilentlyContinue
$version = (Get-Item "$folder\Neko Desk.exe").VersionInfo
Check 'version' ($version.ProductName -eq 'Neko Desk' -and $version.FileVersion -eq '1.0.0') "$($version.ProductName) $($version.FileVersion)"

# Something plain to type into.
$form = [System.Windows.Forms.Form]@{ Text = 'Typing'; WindowState = 'Maximized'; BackColor = [System.Drawing.Color]::FromArgb(230, 237, 230) }
$plain = [System.Windows.Forms.TextBox]@{ Left = 40; Top = 40; Width = 400; Height = 80; Multiline = $true; AcceptsTab = $true; AcceptsReturn = $true }
$secret = [System.Windows.Forms.TextBox]@{ Left = 40; Top = 160; Width = 400; UseSystemPasswordChar = $true }
$script:clicks = 0
$form.add_MouseDown({ $script:clicks++ })
$form.Controls.AddRange(@($plain, $secret))
$form.Show(); $form.Activate(); $plain.Select()
Wait 1

Start-Neko
Check 'window' ([Win]::IsWindowVisible((Cats))) (Cats)
Shot '1-greeting'
$greeting = Find 'NekoDeskPanel'
Check 'greeting on the first launch' ($greeting -ne 0) $greeting
[void][Win]::PostMessage($greeting, 0x10, 0, 0); Wait 0.5
Check 'greeted only once' ((Saved 'greeted') -eq 1) (Saved 'greeted')
$form.Activate(); $plain.Select(); Wait 0.5

# Every letter, digit and symbol, tab, enter, backspace and space, then arrows and delete.
$all = @(0x02..0x0D) + @(0x0F..0x1B) + @(0x1C) + @(0x1E..0x29) + @(0x2B..0x35) + @(0x39, 0x0E)
$more = @(0xE04B, 0xE04D, 0xE053)
Strike $all 8
Strike $more 5
Shot '2-typing'
$sent = $all.Count + $more.Count
1..40 | ForEach-Object { [Win]::Press(0x1E, $true); Wait 0.03 } # a held key repeats without coming up
[Win]::Press(0x1E, $false); $sent++
Strike (@(0x10, 0x31, 0x26, 0x1E) * 30) 15; $sent += 120

# How soon the keys on the screen answer, and how often the picture changes while typing.
function Middle($times) { $sorted = @($times | Sort-Object); $sorted[[int]([Math]::Floor($sorted.Count / 2))] }
$blink = [System.Windows.Forms.Form]@{ FormBorderStyle = 'None'; StartPosition = 'Manual'; Left = 500; Top = 300; Width = 300; Height = 60; TopMost = $true; ShowInTaskbar = $false }
$blink.Show(); $form.Activate(); $plain.Select(); Wait 0.5
$look = [Watch]::new(500, 300, 300, 60)
$floor = Middle (1..20 | ForEach-Object { $look.Floor({ $blink.BackColor = $_ % 2 ? 'White' : 'Black'; $blink.Update() }); Wait 0.05 })
$look.Dispose(); $blink.Close(); $form.Activate(); $plain.Select(); Wait 0.3
$r = CatsAt
$w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
$watch = [Watch]::new($r.Left, $r.Top + [int]($h * 0.78), $w, [int]($h * 0.16))
Wait 2
$delays = foreach ($scan in @(0x10, 0x31, 0x26, 0x1E) * 5) { $watch.Answer($scan); Wait 0.55 }
$sent += 20
$answered = @($delays | Where-Object { $_ -ge 0 } | Sort-Object)
Check 'presses answered' ($answered.Count -eq 20) "$($answered.Count) of 20"
if ($answered) { $median = Middle $answered; Check 'delay ms (median, worst, of which the screen itself)' ($median - $floor -le 33.4) "$([int]$median), $([int]$answered[-1]), $([int]$floor)" }
foreach ($rate in 1, 5, 15) {
    $changes = $watch.Typing(@(0x10, 0x31, 0x26, 0x1E), $rate, 5); $sent += $watch.Sent
    $gap = 0; for ($i = 1; $i -lt $changes.Count; $i++) { $gap = [Math]::Max($gap, $changes[$i] - $changes[$i - 1]) }
    Write-Host "     typing $rate a second: $([int]($changes.Count / 5)) different pictures a second, longest pause $([int]$gap) ms"
    Wait 0.5
    [void]$watch.Changed(); Wait 0.3
    Check "still again half a second after $rate a second" (-not $watch.Changed()) ''
}
$watch.Dispose()

$secret.Select(); Wait 1
Strike @(0x02..0x0B) 6
Shot '3-password'
Check 'password field is filled' ($secret.Text.Length -eq 10) $secret.Text.Length
$plain.Select(); Wait 1
Strike @(0x1E, 0x1F, 0x20) 5; $sent += 3
Wait 11 # saved every ten seconds
Check "presses counted, all but the password ($sent)" ((Saved 'dayCount') -eq $sent) (Saved 'dayCount')

# Mouse: through the empty corner, not through a cat; dragging; the menu.
$catX = $r.Left + [int]($w * 0.216); $catY = $r.Top + [int]($h * 0.66)
$clicks = 0; Click ($r.Left + 6) ($r.Top + 6)
Check 'click passes through empty space' ($clicks -eq 1) $clicks
Click $catX $catY
Check 'click stays on the cat' ($clicks -eq 1) $clicks
Shot '4-petted'
[void][Win]::SetCursorPos($catX, $catY); Wait 0.2; [Win]::Button(2); Wait 0.1
1..20 | ForEach-Object { [void][Win]::SetCursorPos($catX - $_ * 10, $catY - $_ * 5); Wait 0.02 }
[Win]::Button(4); Wait 0.5
$moved = CatsAt
Check 'drag moves the window' ([Math]::Abs($moved.Left - $r.Left + 200) -le 2 -and [Math]::Abs($moved.Top - $r.Top + 100) -le 2) "$($moved.Left - $r.Left), $($moved.Top - $r.Top)"
Check 'place is remembered' ($null -ne (Saved 'placeX')) "$(Saved 'placeX'), $(Saved 'placeY')"
Check 'no network connections' (-not (Get-NetTCPConnection -OwningProcess $app.Id -ErrorAction SilentlyContinue)) 0
$app.Refresh()
Write-Host "     memory $([int]($app.PrivateMemorySize64 / 1MB)) MB, processor $($app.TotalProcessorTime.TotalSeconds) s"

# Full screen hides them, leaving it brings them back.
$form.FormBorderStyle = 'None'; $form.WindowState = 'Normal'; $form.WindowState = 'Maximized'; $form.Activate(); Wait 2.5
Check 'hidden over full screen' (-not [Win]::IsWindowVisible((Cats))) ([Win]::IsWindowVisible((Cats)))
$form.FormBorderStyle = 'Sizable'; $form.WindowState = 'Normal'; Wait 2.5
Check 'back after full screen' ([Win]::IsWindowVisible((Cats))) ([Win]::IsWindowVisible((Cats)))
$form.WindowState = 'Maximized'
Stop-Neko

# Menus and windows in three languages.
foreach ($lang in 'ko', 'en', 'ja') {
    Start-Neko '--lang', $lang
    $r = CatsAt; $catX = $r.Left + [int]($w * 0.216); $catY = $r.Top + [int]($h * 0.66)
    Click $catX $catY -Right
    Shot "$lang-menu"
    foreach ($item in @(9, 'today'), @(10, 'phone'), @(13, 'about')) { # places in the menu, separators included
        Pick $item[0]
        Wait 1.5
        Shot "$lang-$($item[1])"
        $panel = Find 'NekoDeskPanel'
        Check "$lang $($item[1]) opens" ($panel -ne 0) $panel
        $p = [Win+Rect]::new(); [void][Win]::GetWindowRect($panel, [ref]$p)
        $x = [int]([Math]::Max($p.Left, $r.Left) + [Math]::Min($p.Right, $r.Right)) / 2; $y = $catY + 20 # where both of them are
        $top = [Win]::GetAncestor([Win]::WindowFromPoint([Win+Point]@{ X = $x; Y = $y }), 2)
        Check "$lang $($item[1]) is above the cats" ($top -eq $panel) $top
        [void][Win]::PostMessage($panel, 0x10, 0, 0); Wait 0.3
        if ($item[1] -ne 'about') { Click $catX $catY -Right }
    }
    Stop-Neko
}

# A saved place that is off every screen.
Set-ItemProperty $key placeX -5000; Set-ItemProperty $key placeY 9000
Start-Neko
$r = CatsAt; $s = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
Check 'comes back onto the screen' ($r.Left -ge $s.Left - 40 -and $r.Bottom -le $s.Bottom + 40) "$($r.Left), $($r.Bottom)"
Shot '5-off-screen-place'
Stop-Neko
exit $failed
