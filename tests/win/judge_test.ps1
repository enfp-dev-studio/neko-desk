# Checks judge.ps1 with made-up measurements: nothing that is missing, unanswered or in doubt may pass, or count as a late app noticed.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'judge.ps1')
$failed = 0
function Expect([string]$what, $verdict, $ok) {
    $right = $null -eq $ok ? $null -eq $verdict.Ok : $verdict.Ok -is [bool] -and $verdict.Ok -eq $ok
    Write-Host ($right ? 'ok  ' : 'FAIL') $what ':' $verdict.Says
    if (-not $right) { $script:failed++ }
}
function Lines([int[]]$refreshes, [string]$each = 'each 16.67', [double]$ms = 25) { @($refreshes | ForEach-Object { "$ms $_ ok | 0.0:1:1:0:0" }) + @($each | Where-Object { $_ }) }
$two = @(2) * 20; $three = @(3) * 20
$none = @(@('-1.0 0 no answer |') * 20) + 'each 16.67'
$bad = [ordered]@{
    'no answer at all' = $none
    'nothing at all' = @()
    'one press missing' = Lines (@(3) * 19)
    'one press too many' = Lines (@(3) * 21)
    'one without an answer' = @(Lines (@(3) * 19) '') + '-1.0 0 no answer |' + 'each 16.67'
    'one in doubt' = @(Lines (@(3) * 19) '') + '41.0 0 the dot stood still |' + 'each 16.67'
    'one that is no number' = @(Lines (@(3) * 19) '') + 'NaN 3 ok |' + 'each 16.67'
    'one endless' = @(Lines (@(3) * 19) '') + 'Infinity 3 ok |' + 'each 16.67'
    'no time of a refresh' = Lines $three ''
    'two times of a refresh' = @(Lines $three) + 'each 16.67'
    'a refresh that takes no time' = Lines $three 'each 0'
    'a refresh of -1' = Lines $three 'each -1.00'
    'a refresh that takes for ever' = Lines $three 'each 400'
}
foreach ($name in $bad.Keys) {
    $measured = Read-Refreshes $bad[$name]
    Expect "$name, the app" (Judge-Refreshes $measured) $false
    Expect "$name, the late one" (Judge-Late $measured) $false
    Expect "$name, in ms" (Judge-At60 $measured $measured.Ms) $false
}
Expect 'two each' (Judge-Refreshes (Read-Refreshes (Lines $two))) $true
Expect 'one of three' (Judge-Refreshes (Read-Refreshes (Lines (@(2) * 19 + 3)))) $false
Expect 'an app on time is not late' (Judge-Late (Read-Refreshes (Lines $two))) $false
Expect 'nine late ones' (Judge-Late (Read-Refreshes (Lines (@(2) * 11 + @(3) * 9)))) $false
Expect 'ten late ones' (Judge-Late (Read-Refreshes (Lines (@(2) * 10 + @(3) * 10)))) $true
foreach ($case in @(33.4, 16.67, $true), @(33.5, 16.67, $false), @(33.5, 15.2, $false), @(47.7, 24.4, $null)) {
    $measured = Read-Refreshes (Lines $two "each $($case[1])" $case[0])
    Expect "median $($case[0]) ms, a refresh in $($case[1]) ms" (Judge-At60 $measured $measured.Ms) $case[2]
}
function Answers([double]$ms, [int]$n = 20) { Read-Answers (@("$ms") * $n) }
Expect '3 ms behind' (Judge-Behind (Answers 35.8) (Answers 32.8)) $true
Expect '3.1 ms behind' (Judge-Behind (Answers 35.9) (Answers 32.8)) $false
Expect 'the plain window never answers' (Judge-Behind (Answers 32) (Answers -1)) $false
Expect 'the app never answers' (Judge-Behind (Answers -1) (Answers 32)) $false
Expect 'neither answers' (Judge-Behind (Answers -1) (Answers -1)) $false
Expect 'the plain window misses one' (Judge-Behind (Answers 32) (Answers 32 19)) $false
Expect 'one press of the app is not answered' (Judge-Behind (Read-Answers (@('32') * 19 + '-1.0')) (Answers 32)) $false
Write-Host ($failed ? "$failed failed" : 'all passed')
exit $failed
