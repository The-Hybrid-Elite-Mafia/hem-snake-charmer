# CI: runs the real standalone. The robot has no sound card, so a make-believe ASIO driver stands in for one.
param([Parameter(Mandatory)][string]$Bin, [Parameter(Mandatory)][string]$Pictures, [string]$Name = 'HEM Snake Charmer')
$ErrorActionPreference = 'Stop'
$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  PASS  $what" } else { Write-Host "  FAIL  $what"; $script:bad++ } }
$exe = Join-Path $Bin "$Name.exe"
$dll = Join-Path $Bin 'TestAsioDriver.dll'
$settings = Join-Path $env:APPDATA "$Name\settings.txt"
$rec = Join-Path $env:RUNNER_TEMP 'asio-record'
New-Item -ItemType Directory -Force $rec, $Pictures | Out-Null
$env:HSC_ASIO_RECORD = $rec
function Run([int]$seconds, [string]$picture) {
    $p = Start-Process $exe -ArgumentList '--exit-after', $seconds, '--picture', "`"$(Join-Path $Pictures $picture)`"" -PassThru
    if (-not $p.WaitForExit(90000)) { $p.Kill(); return 999 }
    return $p.ExitCode
}
function Get-Setting([string]$k) { ((Get-Content $settings) | Where-Object { $_ -like "$k=*" }) -replace "^$k=", '' }

Write-Host '== First start, no saved settings'
Start-Process regsvr32 -ArgumentList '/s', "`"$dll`"" -Wait
Remove-Item $settings -ErrorAction SilentlyContinue
$code = Run 4 'standalone_first_start.png'
Check ($code -eq 0) "opened, ran and closed by itself (exit code $code)"
Check ((Test-Path $settings) -and (Get-Setting 'audio.kind') -eq 'asio' -and (Get-Setting 'audio.device') -eq 'HEM Test ASIO') 'found the ASIO driver by itself'
Check ((Get-Setting 'mix') -eq '100' -and (Get-Setting 'threshold') -eq '0' -and (Get-Setting 'cutoff') -eq '2500' -and (Get-Setting 'bypass') -eq '0') 'knobs at their starts'

Write-Host '== Remembers its last positions, plays through ASIO'
$want = "HEM-SNAKE-CHARMER`nversion=1`ncutoff=3100.5`nthreshold=-14.25`nlisten=0`ninput=2.5`noutput=-1.5`nbypass=0`nmatch=0`npan=-12`nwidth=35`nmix=90`naudio.kind=asio`naudio.device=HEM Test ASIO`naudio.input=`naudio.in_first=0`naudio.in_stereo=1`naudio.out_first=0`naudio.live=1`n"
[IO.File]::WriteAllText($settings, $want)
Remove-Item "$rec\*" -ErrorAction SilentlyContinue
$code = Run 8 'standalone_asio.png'
Check ($code -eq 0) "ran and closed by itself (exit code $code)"
Check ([IO.File]::ReadAllText($settings) -eq $want) 'every knob and the audio choice are the same after closing'
& (Join-Path $Bin 'asio_check.exe') $rec $settings | ForEach-Object { Write-Host $_ }
if ($LASTEXITCODE -ne 0) { $script:bad++ }

Write-Host '== The ASIO driver is gone (interface unplugged)'
Start-Process regsvr32 -ArgumentList '/u', '/s', "`"$dll`"" -Wait
$code = Run 4 'standalone_no_asio.png'
Check ($code -eq 0) "still opens and closes cleanly (exit code $code)"
Check ((Get-Setting 'threshold') -eq '-14.25') 'knobs kept'
Check ((Get-Setting 'audio.device') -eq 'HEM Test ASIO') 'and it still remembers which interface was his'
Remove-Item $settings -ErrorAction SilentlyContinue
Write-Host "STANDALONE: $script:bad failed"
exit $script:bad
