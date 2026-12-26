# What check.ps1 asks of the delays that watch.exe has measured. Whatever is missing, unanswered or in doubt is a Problem, and with
# one nothing passes: not the app, and not the late one either, that has to be noticed for being late.
$presses = 20
function Number([string]$word) { # NaN for whatever is none
    $value = 0.0
    if ([double]::TryParse($word, [Globalization.NumberStyles]::Float, [cultureinfo]::InvariantCulture, [ref]$value)) { $value } else { [double]::NaN }
}
function Positive([double]$value) { [double]::IsFinite($value) -and $value -gt 0 }
function Median([double[]]$values) { if (-not $values) { return [double]::NaN }; ($values | Sort-Object)[[int][Math]::Floor($values.Count / 2)] }

function Read-Answers([string[]]$lines) { # of `watch.exe answers`
    $ms = @($lines | ForEach-Object { Number $_ })
    $good = @($ms | Where-Object { Positive $_ }).Count
    [pscustomobject]@{ Ms = $ms; Problem = $ms.Count -ne $presses ? "$($ms.Count) lines for $presses presses" : $good -ne $presses ? "$good of $presses answered" : '' }
}
function Read-Refreshes([string[]]$lines) { # of `watch.exe refreshes`
    $ms = @(); $refreshes = @(); $each = @(); $problems = @()
    foreach ($line in $lines) {
        $words = $line.Trim() -split ' '
        if ($words[0] -eq 'each') { $each += Number $words[1]; continue }
        $ms += Number $words[0]; $refreshes += Number $words[1]
        if (-not (Positive $ms[-1]) -or -not (Positive $refreshes[-1]) -or $refreshes[-1] % 1) { $problems += "press $($ms.Count): $line" }
    }
    if ($ms.Count -ne $presses) { $problems += "$($ms.Count) pairs for $presses presses" }
    if ($each.Count -ne 1 -or -not (Positive $each[0]) -or $each[0] -lt 4 -or $each[0] -gt 100) { $problems += "no such time from one refresh to the next: $($each -join ', ')" }
    [pscustomobject]@{ Ms = $ms; Refreshes = $refreshes; Each = $each.Count ? $each[0] : [double]::NaN; Problem = $problems.Count ? "$($problems.Count) in doubt, first $($problems[0])" : '' }
}

# Each gives what to say and whether that is good; $null where it is not asked for.
function Verdict($ok, [string]$says) { [pscustomobject]@{ Ok = $ok; Says = $says } }
function Judge-Refreshes($measured) { # every press within two refreshes
    if ($measured.Problem) { return Verdict $false "NOT MEASURED: $($measured.Problem)" }
    $within = @($measured.Refreshes | Where-Object { $_ -le 2 }).Count
    Verdict ($within -eq $presses) "$within of $presses within two"
}
function Judge-Late($measured) { # the app that is a frame late is noticed: half of its presses or more take longer
    if ($measured.Problem) { return Verdict $false "NOT MEASURED: $($measured.Problem)" }
    $over = @($measured.Refreshes | Where-Object { $_ -gt 2 }).Count
    Verdict ($over -ge 10) "$over of $presses over two"
}
function Judge-At60($measured, [double[]]$ms) { # two refreshes in ms, for a screen that has 60 a second
    if ($measured.Problem) { return Verdict $false "NOT MEASURED: $($measured.Problem)" }
    if ([Math]::Abs($measured.Each - 1000 / 60) -gt 1.5) { return Verdict $null "not asked for, a refresh takes $($measured.Each) ms; the median is $(Median $ms) ms" }
    Verdict ((Median $ms) -le 33.4) "$(Median $ms) ms, a refresh takes $($measured.Each) ms"
}
function Judge-Behind($app, $plain) { # medians, no more than 3 ms apart
    foreach ($one in $app, $plain) { if ($one.Problem) { return Verdict $false "NOT MEASURED: $($one.Problem)" } }
    Verdict ([Math]::Round((Median $app.Ms) - (Median $plain.Ms), 3) -le 3) "$(Median $app.Ms) ms, the plain window $(Median $plain.Ms) ms"
}
