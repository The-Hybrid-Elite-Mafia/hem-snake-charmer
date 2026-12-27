# CI: runs a program, prints its output and publishes it as notices readable through the GitHub API.
param([Parameter(Mandatory)][string]$Title, [Parameter(Mandatory)][string]$Exe, [string[]]$ArgList = @(), [switch]$Build)
$ErrorActionPreference = 'Continue'
function Publish([string]$t, [string]$text) {
    $e = $text.Replace('%', '%25').Replace("`r", '').Replace("`n", '%0A')
    Write-Host "::notice title=$($t.Replace(':', '%3A').Replace(',', '%2C'))::$e"
}
if (-not (Get-Command $Exe -ErrorAction SilentlyContinue)) { Publish "$Title FAILED" "$Exe does not exist"; exit 1 }
$out = & $Exe @ArgList 2>&1 | ForEach-Object { "$_" }
$code = $LASTEXITCODE; if ($null -eq $code) { $code = 0 }
$out | ForEach-Object { Write-Host $_ }
if ($Build) {
    $strip = { ($_ -replace '\s*\[[^\]]*\.vcxproj.*\]\s*$', '').Trim() }
    $err  = $out | Where-Object { $_ -match '(error [A-Z]+\d+|CMake Error)' } | ForEach-Object $strip | Sort-Object -Unique | Select-Object -First 40
    $warn = $out | Where-Object { $_ -match ': warning [A-Z]+\d+' } | ForEach-Object $strip | Sort-Object -Unique
    $lines = @("errors: $(@($err).Count), warnings: $(@($warn).Count)") + $err + ($warn | Select-Object -First 25)
    if ($code -ne 0) { $lines += '--- end of output ---'; $lines += $out | Select-Object -Last 25 }
} else { $lines = $out }
$part = 1; $buf = ''
foreach ($l in $lines) {
    if ($buf.Length + $l.Length -gt 3500) { if ($part -le 9) { Publish "$Title exit $code part $part" $buf }; $part++; $buf = '' }
    $buf += "$l`n"
}
if ($part -gt 10) { $part = 10 }
Publish "$Title exit $code part $part" $buf
exit $code
