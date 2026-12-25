# The Korean input method for real: which letter floats up while it writes Hangul and while it writes English, and that
# asking leaves a syllable in the making alone. It adds Korean to this Windows, so it is for a machine that is thrown away.
#   tests/win/hangul.ps1 build/win/Release/letters.exe out
param([string]$Letters, [string]$Out)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type -Namespace '' -Name Key -MemberDefinition '[DllImport("user32.dll")] public static extern void keybd_event(byte key, byte scan, uint flags, IntPtr extra);'
New-Item -ItemType Directory -Force $Out | Out-Null
$failed = 0
function Check([string]$name, [bool]$ok, $value) {
    Write-Host ($ok ? 'ok  ' : 'FAIL') $name ':' $value
    if (-not $ok) { $script:failed++ }
}
function Wait([double]$seconds) { # while our own window keeps working
    $end = [DateTime]::Now.AddSeconds($seconds)
    while ([DateTime]::Now -lt $end) { [System.Windows.Forms.Application]::DoEvents(); Start-Sleep -Milliseconds 5 }
}
function Press([byte]$key, [byte]$scan) {
    [Key]::keybd_event($key, $scan, 0, 0); Wait 0.05
    [Key]::keybd_event($key, $scan, 2, 0); Wait 0.2
}
function Now { # what the key G types now, asked from another program while this window keeps answering
    $info = [System.Diagnostics.ProcessStartInfo]@{ FileName = (Resolve-Path $Letters); Arguments = '--now'; RedirectStandardOutput = $true; CreateNoWindow = $true; StandardOutputEncoding = [System.Text.Encoding]::UTF8 }
    $p = [System.Diagnostics.Process]::Start($info)
    while (-not $p.HasExited) { Wait 0.02 }
    $p.StandardOutput.ReadToEnd().Trim()
}

# The input method itself, without the rest of the language: Install-Language fetches speech, handwriting and more for half an hour.
$method = "$env:windir\System32\IME\IMEKR\imkrtip.dll"
if (-not (Test-Path $method)) {
    $adding = Start-Job { Add-WindowsCapability -Online -Name 'Language.Basic~~~ko-KR~0.0.1.0' }
    if (Wait-Job $adding -Timeout 480) { Receive-Job $adding | Out-Host }
}
if (-not (Test-Path $method)) { Write-Host '     not tried: this Windows has no Korean input method and did not get one in time'; exit 0 }
Set-WinUserLanguageList ko-KR -Force
Get-WinUserLanguageList | Out-Host

$form = [System.Windows.Forms.Form]@{ Text = 'Typing'; WindowState = 'Maximized' }
$box = [System.Windows.Forms.TextBox]@{ Left = 40; Top = 40; Width = 400; Font = [System.Drawing.Font]::new('Malgun Gothic', 24) }
$form.Controls.Add($box)
$form.Show(); $form.Activate(); $box.Select(); Wait 2
[System.Windows.Forms.InputLanguage]::CurrentInputLanguage = [System.Windows.Forms.InputLanguage]::InstalledInputLanguages | Where-Object { $_.Culture.Name -eq 'ko-KR' } | Select-Object -First 1
Wait 1
Write-Host "     $([System.Windows.Forms.InputLanguage]::CurrentInputLanguage.LayoutName), mode $($box.ImeMode)"

$first = Now
Press 0x47 0x22
Check 'before the Hangul key' ($first -eq ($box.Text -eq 'g' ? 'G' : 'ㅎ')) "shows $first, typed $($box.Text)"
Press 0x15 0x72 # the Hangul key
$second = Now
Check 'the Hangul key changes the letter' ((@($first, $second) | Sort-Object) -join '' -eq 'Gㅎ') "$first, then $second"
if ($second -eq 'G') { Press 0x15 0x72 }
$box.Text = ''; Wait 0.3
Press 0x47 0x22; [void](Now); Press 0x4B 0x25; [void](Now); Press 0x53 0x1F; Wait 0.3
Check 'a syllable in the making is left alone' ($box.Text -eq '한') $box.Text
$b = [System.Windows.Forms.SystemInformation]::VirtualScreen
$picture = [System.Drawing.Bitmap]::new($b.Width, $b.Height)
[System.Drawing.Graphics]::FromImage($picture).CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
$picture.Save((Join-Path (Resolve-Path $Out) 'hangul.png'))
exit $failed
