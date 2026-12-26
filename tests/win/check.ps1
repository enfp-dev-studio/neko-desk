# Runs the program on its own in an empty folder, types and clicks for real, and takes pictures.
# Usage: check.ps1 <Neko Desk.exe> <output folder>. The targets `watch`, `plain` and `late` have to be built next to the program.
param([string]$Program, [string]$Out)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'judge.ps1')
$watcher, $plainWindow, $lateProgram = 'watch.exe', 'plain.exe', 'late.exe' | ForEach-Object { Join-Path (Resolve-Path (Split-Path $Program)) $_ }
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -ReferencedAssemblies System.Drawing.Common, System.Drawing.Primitives, System.Threading.Thread @'
using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Threading;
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
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr CreateDesktop(string name, IntPtr device, IntPtr mode, uint flags, uint access, IntPtr security);
    [DllImport("user32.dll")] static extern IntPtr OpenInputDesktop(uint flags, bool inherit, uint access);
    [DllImport("user32.dll")] static extern bool SetThreadDesktop(IntPtr desktop);
    [DllImport("user32.dll")] static extern bool SwitchDesktop(IntPtr desktop);
    [DllImport("user32.dll")] static extern bool CloseDesktop(IntPtr desktop);
    // Lets a key go while another desktop is in front, as the lock screen is. False when this Windows does not let us.
    public static bool LetGoElsewhere(int scan) {
        IntPtr here = OpenInputDesktop(0, false, 0x100), away = CreateDesktop("NekoDeskAway", IntPtr.Zero, IntPtr.Zero, 0, 0x10000000, IntPtr.Zero);
        bool went = false;
        var thread = new Thread(() => {
            went = SetThreadDesktop(away) && SwitchDesktop(away);
            Thread.Sleep(100);
            try { Press(scan, false); } catch { went = false; }
            Thread.Sleep(100);
            SwitchDesktop(here);
        });
        thread.Start(); thread.Join();
        CloseDesktop(away); CloseDesktop(here);
        return went;
    }
    [StructLayout(LayoutKind.Sequential)] struct Bar { public int Size; public IntPtr Window; public uint Message, Edge; public Rect Place; public IntPtr State; }
    [DllImport("shell32.dll")] static extern IntPtr SHAppBarMessage(uint message, ref Bar bar);
    public static void HideTaskbar(bool hide) { // by itself, as in the settings of Windows
        var bar = new Bar { Size = Marshal.SizeOf<Bar>(), Window = FindWindow("Shell_TrayWnd", null), State = (IntPtr)(hide ? 1 : 0) };
        SHAppBarMessage(10, ref bar);
    }
    public static void Button(uint flags) {
        var i = new Input { Type = 0 };
        i.What.Mouse = new Mouse { Flags = flags };
        SendInput(1, new[] { i }, Marshal.SizeOf<Input>());
    }
}
'@
[void][Win]::SetProcessDPIAware()
# Where things are in the window, 0..1 from the top left, with one cat as on the first launch: the cat whether it sits or lies,
# the lower front of each key, where no paw or letter comes, and all that can be seen.
$motion = Get-Content (Join-Path $PSScriptRoot '../../assets/motion.json') -Raw | ConvertFrom-Json
$board = $motion.boards[0]
function Place($picture, $at) {
    $image = [System.Drawing.Image]::FromFile((Resolve-Path (Join-Path $PSScriptRoot "../../assets/$($motion.pictures[$picture]).png")))
    $w, $h = $board.scene
    [pscustomobject]@{ Left = $at[0] / $w; Top = $at[1] / $h; Right = ($at[0] + $image.Width) / $w; Bottom = ($at[1] + $image.Height) / $h }
    $image.Dispose()
}
$rest = $motion.cats.cheese.rest
$sitting = $motion.cels[$rest[0]]; $lying = $motion.cels[$rest[0] + $rest[1] - 1]
$seat = $motion.places[0]; $own = $motion.places[[array]::IndexOf($motion.from_left, 'cheese')] # the pictures are placed for its seat among all three
function Moved($at) { ($at[0] + $seat[0] - $own[0]), ($at[1] + $seat[1] - $own[1]) }
$cat = Place $lying[1] (Moved $lying[2])
$faceX = ($cat.Left + $cat.Right) / 2; $faceY = ($cat.Top + $cat.Bottom) / 2
$fronts = $motion.keys[0..2] | ForEach-Object {
    $cap = Place $_.cap $_.at
    $wide = $cap.Right - $cap.Left; $high = $cap.Bottom - $cap.Top
    [pscustomobject]@{ X = $cap.Left + $wide * 0.35; Y = $cap.Top + $high * 0.8; W = $wide * 0.3; H = $high * 0.15 }
}
$seen = @($cat, (Place $sitting[1] (Moved $sitting[2])), (Place $board.base[0] $board.base[1]))
$seenLeft = ($seen.Left | Measure-Object -Minimum).Minimum; $seenTop = ($seen.Top | Measure-Object -Minimum).Minimum
$seenRight = ($seen.Right | Measure-Object -Maximum).Maximum; $seenBottom = ($seen.Bottom | Measure-Object -Maximum).Maximum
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
$r = CatsAt
$w = $r.Right - $r.Left; $h = $r.Bottom - $r.Top
function WatchLines([string[]]$what, [switch]$Whole, [string]$Place) { # the keys of the cats, or all there is, or somewhere else; our own window keeps working meanwhile
    $info = [System.Diagnostics.ProcessStartInfo]@{ FileName = $watcher; RedirectStandardOutput = $true; CreateNoWindow = $true }
    $parts = $Place ? $Place : $Whole ? "$($r.Left),$($r.Top),$w,$h" : (($fronts | ForEach-Object { "$($r.Left + [int]($w * $_.X)),$($r.Top + [int]($h * $_.Y)),$([int]($w * $_.W)),$([int]($h * $_.H))" }) -join ';')
    @($parts) + $what | ForEach-Object { $info.ArgumentList.Add("$_") }
    $p = [System.Diagnostics.Process]::Start($info)
    $said = $p.StandardOutput.ReadToEndAsync()
    while (-not $p.HasExited) { Wait 0.05 }
    if ($p.ExitCode) { throw "watch.exe stopped with $($p.ExitCode)" }
    $said.Result.Trim() -split "`r?`n"
}
function Watch([string[]]$what, [switch]$Whole) { WatchLines $what -Whole:$Whole | ForEach-Object { [double]$_ } }
function Answers([string]$who, [string]$Place) { # twenty presses, the ms until each
    $measured = Read-Answers @(WatchLines (@('answers') + $scans * 5) -Place $Place); $script:sent += 20
    Write-Host "     $who, ms (median, worst): $(Median $measured.Ms), $(($measured.Ms | Measure-Object -Maximum).Maximum), every one of them: $($measured.Ms -join ' ')"
    $measured
}
function Refreshes([string]$who, [string]$Place) { # twenty more, the refreshes of the screen and the ms until each
    $lines = @(WatchLines (@('refreshes') + $scans * 5) -Place $Place); $script:sent += 20
    Write-Host "     $who, <ms> <refreshes> <why> | <ms from the key>:<refreshes in one>:<dot>:<pictures by the window manager>:<refreshes by the window manager>:<ms to receive>:<ms to read>, for each it told of"
    $lines | ForEach-Object { Write-Host "       $_" }
    Read-Refreshes $lines
}
function Asked([string]$name, $verdict) { if ($null -eq $verdict.Ok) { Write-Host "     $name : $($verdict.Says)" } else { Check $name $verdict.Ok $verdict.Says } }
Wait 2
$scans = 0x10, 0x31, 0x26, 0x1E
# Within two refreshes of the screen: that is what is asked for. In ms it is 33.4 where the screen has 60 of them a second.
$counted = Refreshes 'the keys'
Asked 'every press moves its key within two refreshes' (Judge-Refreshes $counted)
Asked 'the same presses in ms (median), at 60 refreshes a second' (Judge-At60 $counted $counted.Ms)
$timed = Answers 'the keys, without the dot'
Check 'presses answered' (-not $timed.Problem) ($timed.Problem ? $timed.Problem : '20 of 20')
Asked 'delay ms without the dot (median), at 60 refreshes a second' ($timed.Problem ? (Verdict $false "NOT MEASURED: $($timed.Problem)") : (Judge-At60 $counted $timed.Ms))
# The paw sets out before the key goes down, so something of the cat moves a frame earlier.
$moves = @(Watch (@('answers') + $scans * 5) -Whole); $sent += 20
$first = @($moves | Where-Object { $_ -ge 0 } | Sort-Object)
Write-Host "     every one of them, ms: $($moves -join ' ')"
Check 'the cat answers every press' ($first.Count -eq 20) "$($first.Count) of 20"
if ($first) { Write-Host "     until the cat moves, ms (median, worst): $($first[[int][Math]::Floor($first.Count / 2)]), $($first[-1])" }
# What of that is this computer: the same of a window that only changes its colour, at once in one half and with the next frame in the other.
$other = Start-Process $plainWindow 600, 200 -PassThru; Wait 1
[void](Answers 'a plain window, at once' '600,200,60,60')
Asked 'no more than 3 ms behind a plain window that changes with the next frame (medians)' (Judge-Behind $timed (Answers 'a plain window, with the next frame' '660,200,60,60'))
[void](Refreshes 'a plain window, with the next frame' '660,200,60,60')
[void][Win]::PostMessage((Find 'NekoDeskPlain'), 0x10, 0, 0); [void]$other.WaitForExit(5000)
$form.Activate(); $plain.Select(); Wait 0.5
foreach ($rate in 1, 5, 15) {
    $pressed, $last, $changes = Watch (@('typing', $rate, 5) + $scans); $sent += $pressed; $changes = @($changes)
    $gap = 0; for ($i = 1; $i -lt $changes.Count; $i++) { $gap = [Math]::Max($gap, $changes[$i] - $changes[$i - 1]) }
    Write-Host "     typing $rate a second: $([int]($changes.Count / 5)) different pictures a second, longest pause $([int]$gap) ms"
    Check "the keys change at least once for each press, $rate a second" ($pressed -and $changes.Count -ge $pressed) "$($changes.Count) for $pressed"
    Check "still again within half a second of the last of $rate a second" ($changes[-1] - $last -le 500) "$([int]($changes[-1] - $last)) ms"
}
$pressed, $last, $changes = Watch (@('typing', 15, 5) + $scans) -Whole; $sent += $pressed
$whole = @($changes | Where-Object { $_ -ge 1000 -and $_ -lt 5000 }) # the whole cat moves all the time by then
Write-Host "     all of the cat, typing 15 a second: $([int]($whole.Count / 4)) different pictures a second"

# A key that comes up where no app is told, as on the lock screen.
function KeysNow {
    $size = [System.Drawing.Size]::new([int]($w * $fronts[0].W), [int]($h * $fronts[0].H))
    $picture = [System.Drawing.Bitmap]::new($size.Width, $size.Height * $fronts.Count)
    $g = [System.Drawing.Graphics]::FromImage($picture)
    foreach ($i in 0..($fronts.Count - 1)) { $g.CopyFromScreen($r.Left + [int]($w * $fronts[$i].X), $r.Top + [int]($h * $fronts[$i].Y), 0, $size.Height * $i, $size) }
    $bytes = [System.IO.MemoryStream]::new()
    $picture.Save($bytes, [System.Drawing.Imaging.ImageFormat]::Bmp)
    $g.Dispose(); $picture.Dispose()
    [Convert]::ToHexString([System.Security.Cryptography.SHA256]::HashData($bytes.ToArray()))
}
Wait 3 # it sits by then
$resting = KeysNow
[Win]::Press(0x1E, $true); $sent++; Wait 0.25
$pressing = KeysNow
if ([Win]::LetGoElsewhere(0x1E)) {
    Wait 0.4
    Write-Host "     right after coming back it is $((KeysNow) -eq $pressing ? 'still down: nobody told' : 'up')"
    Wait 3
    Check 'a key let go on another desktop comes up' ($pressing -ne $resting -and (KeysNow) -eq $resting) "down looked different: $($pressing -ne $resting)"
} else { [Win]::Press(0x1E, $false); Write-Host '     another desktop: not tried, it did not open' }
$form.Activate(); $plain.Select(); Wait 0.5

$secret.Select(); Wait 1
Strike @(0x02..0x0B) 6
Shot '3-password'
Check 'password field is filled' ($secret.Text.Length -eq 10) $secret.Text.Length
$plain.Select(); Wait 1
Strike @(0x1E, 0x1F, 0x20) 5; $sent += 3
Wait 11 # saved every ten seconds
Check "presses counted, all but the password ($sent)" ((Saved 'dayCount') -eq $sent) (Saved 'dayCount')

# Mouse: through the empty corner, not through a cat; dragging; the menu.
$catX = $r.Left + [int]($w * $faceX); $catY = $r.Top + [int]($h * $faceY)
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

# The switches in the menu: the letters, opening at login, sound on a machine without speakers, letting clicks through.
$r = CatsAt; $catX = $r.Left + [int]($w * $faceX); $catY = $r.Top + [int]($h * $faceY)
function Flip([int]$item) { Click $catX $catY -Right; Pick $item; Wait 0.3 } # places in the menu, separators included
function AtLogin { (Get-ItemProperty 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -ErrorAction SilentlyContinue).'Neko Desk' }
Flip 3; $off = Saved 'letters'; Flip 3
Check 'letters off and on' ($off -eq 0 -and (Saved 'letters') -eq 1) "$off, $(Saved 'letters')"
Flip 7; $entry = AtLogin; Flip 7
Check 'opens at login, and no more' ($entry -eq "`"$folder\Neko Desk.exe`"" -and $null -eq (AtLogin)) $entry
Flip 6; $form.Activate(); $plain.Select(); Strike @(0x1E, 0x1F) 5
Check 'sound without speakers' ((Saved 'sound') -eq 1 -and -not $app.HasExited) (Saved 'sound')
Flip 4
$clicks = 0; Click $catX $catY
Check 'every click passes through when told to' ($clicks -eq 1) $clicks

# Full screen hides them, leaving it brings them back.
$form.FormBorderStyle = 'None'; $form.WindowState = 'Normal'; $form.WindowState = 'Maximized'; $form.Activate(); Wait 2.5
Check 'hidden over full screen' (-not [Win]::IsWindowVisible((Cats))) ([Win]::IsWindowVisible((Cats)))
$form.FormBorderStyle = 'Sizable'; $form.WindowState = 'Normal'; Wait 2.5
Check 'back after full screen' ([Win]::IsWindowVisible((Cats))) ([Win]::IsWindowVisible((Cats)))
$form.WindowState = 'Maximized'
[Win]::HideTaskbar($true); $form.WindowState = 'Normal'; $form.WindowState = 'Maximized'; $form.Activate(); Wait 2.5
$all = [System.Windows.Forms.Screen]::PrimaryScreen
Check 'stays over a large window with the taskbar out of its way' ([Win]::IsWindowVisible((Cats))) "$($form.Bounds) on $($all.Bounds), $($all.WorkingArea) of it free"
[Win]::HideTaskbar($false); Wait 1
Stop-Neko
Remove-ItemProperty $key clickThrough, sound

# Menus and windows in three languages, with the cat in the middle, where the windows open.
$s = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
Set-ItemProperty $key placeX ([int]($s.Width / 2)); Set-ItemProperty $key placeY ([int]($s.Height * 0.65))
foreach ($lang in 'ko', 'en', 'ja') {
    Start-Neko '--lang', $lang
    $r = CatsAt; $catX = $r.Left + [int]($w * $faceX); $catY = $r.Top + [int]($h * $faceY)
    Click $catX $catY -Right
    Shot "$lang-menu"
    foreach ($item in @(9, 'today'), @(10, 'phone'), @(13, 'about')) { # places in the menu, separators included
        Pick $item[0]
        Wait 1.5
        Shot "$lang-$($item[1])"
        $panel = Find 'NekoDeskPanel'
        Check "$lang $($item[1]) opens" ($panel -ne 0) $panel
        $top = [Win]::GetAncestor([Win]::WindowFromPoint([Win+Point]@{ X = $catX; Y = $catY }), 2)
        Check "$lang $($item[1]) is above the cats" ($top -eq $panel) $top
        [void][Win]::PostMessage($panel, 0x10, 0, 0); Wait 0.3
        if ($item[1] -ne 'about') { Click $catX $catY -Right }
    }
    Stop-Neko
}

# A saved place that is off every screen.
Set-ItemProperty $key placeX -5000; Set-ItemProperty $key placeY 9000
$before = Saved 'dayCount'
Start-Neko
$form.Activate(); $plain.Select(); Strike @(0x1E, 0x1F) 5
$r = CatsAt
$left = $r.Left + $w * $seenLeft; $top = $r.Top + $h * $seenTop; $right = $r.Left + $w * $seenRight; $bottom = $r.Top + $h * $seenBottom
Check 'comes back onto the screen' ($left -ge $s.Left - 1 -and $top -ge $s.Top - 1 -and $right -le $s.Right + 1 -and $bottom -le $s.Bottom + 1) "$left, $top to $right, $bottom on $s"
Shot '5-off-screen-place'
Stop-Neko
Check 'counts right from the start, next to a password' ((Saved 'dayCount') - $before -eq 2) "$before, then $(Saved 'dayCount')"

# The same app made to answer one frame late: what is asked of the keys above has to notice it.
Remove-ItemProperty $key placeX, placeY
Copy-Item $lateProgram $folder
$app = Start-Process "$folder\late.exe" -PassThru; Wait 4
$form.Activate(); $plain.Select(); Wait 0.5
$r = CatsAt
Asked 'an app that is a frame late is noticed' (Judge-Late (Refreshes 'an app that is a frame late, the keys'))
[void](Answers 'an app that is a frame late, the keys, without the dot')
Stop-Neko
exit $failed
