# CI: on a clean robot PC that never built anything: installs, opens, updates and removes the real Setup.exe, and looks at the whole PC in between.
param([Parameter(Mandatory)][string]$Setup, [Parameter(Mandatory)][string]$Kit, [Parameter(Mandatory)][string]$Pictures)
$ErrorActionPreference = 'Stop'
$lists = Join-Path (Get-Location) 'lists'
New-Item -ItemType Directory -Force $Pictures, $lists | Out-Null
$Setup = "$(Resolve-Path $Setup)"; $Kit = "$(Resolve-Path $Kit)"; $Pictures = "$(Resolve-Path $Pictures)"
$app = "$env:ProgramFiles\Hybrid Elite Mafia\HEM Snake Charmer"; $exe = "$app\HEM Snake Charmer.exe"
$vstDir = "$env:CommonProgramFiles\VST3"; $vst = "$vstDir\HEM Snake Charmer.vst3"
$desk = [Environment]::GetFolderPath('CommonDesktopDirectory'); $menu = [Environment]::GetFolderPath('CommonPrograms')
$icon = "$desk\HEM Snake Charmer.lnk"; $menuIcon = "$menu\HEM Snake Charmer.lnk"
$setDir = "$env:APPDATA\HEM Snake Charmer"; $settings = "$setDir\settings.txt"
$unKey = 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*'
$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  PASS  $what" } else { Write-Host "  FAIL  $what"; $script:bad++ } }
function Go([string]$f) { $p = Start-Process $f -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru; $null = $p.Handle; if ($p.WaitForExit(120000)) { $p.ExitCode } else { $p.Kill(); 999 } }
function Hashes([string]$d) { Get-ChildItem $d -Recurse -File | Sort-Object FullName | ForEach-Object { $_.FullName.Substring($d.Length) + '|' + (Get-FileHash $_.FullName).Hash } }
function Entry { @(Get-ItemProperty $unKey | Where-Object { $_.PSObject.Properties['DisplayName'] -and $_.DisplayName -eq 'HEM Snake Charmer' }) }
function List([string]$n) { python "$PSScriptRoot\pc.py" take "$lists\$n"; if ($LASTEXITCODE) { $script:bad++ } }
function Compare-PC([string]$a, [string]$b, [string[]]$allow, [string]$title) {
    $allow | Set-Content "$lists\allowed.txt" -Encoding utf8
    python "$PSScriptRoot\pc.py" compare "$lists\$a" "$lists\$b" "$lists\idle1" "$lists\idle2" "$lists\allowed.txt" $title; if ($LASTEXITCODE) { $script:bad++ }
}
function Mesa([bool]$on) { Get-ChildItem "$Kit\mesa\*.dll" | ForEach-Object { if ($on) { Copy-Item $_ $app } else { Remove-Item (Join-Path $app $_.Name) } } }   # software graphics: the robot has no graphics card
function Is-Tested { (@(Compare-Object @(Hashes $vst) @(Get-Content "$Kit\vst3.txt")).Count -eq 0) -and ("HEM Snake Charmer.exe|$((Get-FileHash $exe).Hash)" -eq (Get-Content "$Kit\exe.txt")) }

Write-Host '== A clean PC, with other things already on it'
Check (-not (Test-Path $app) -and -not (Test-Path $vst) -and -not (Test-Path $setDir) -and (Entry).Count -eq 0) 'nothing of Snake Charmer is here yet'
$others = "$vstDir\Somebody Else.vst3\file.txt", "$env:ProgramFiles\Hybrid Elite Mafia\Another HEM App\app.txt", "$env:APPDATA\Another HEM App\settings.txt", "$env:PUBLIC\Desktop\My song.txt", "$env:USERPROFILE\Documents\Projects\song.txt"
foreach ($o in $others) { New-Item -ItemType Directory -Force (Split-Path $o) | Out-Null; "not ours: $o" | Set-Content $o }
$otherHash = $others | ForEach-Object { (Get-FileHash $_).Hash }
# a fresh Windows is still finishing its first sign-in: wait until it is done, so its own work is not mistaken for ours
$ready = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\AppReadiness\*\Queue\*'; $t0 = Get-Date
while (@(Get-Item $ready -ErrorAction SilentlyContinue).Count -gt 1 -and ((Get-Date) - $t0).TotalMinutes -lt 8) { Start-Sleep 5 }
Write-Host ("  Windows settled after {0:N0} s, {1} first sign-in jobs left" -f ((Get-Date) - $t0).TotalSeconds, @(Get-Item $ready -ErrorAction SilentlyContinue).Count)
List 'idle1'; Start-Sleep 45; List 'idle2'

Write-Host '== Install'
Check ((Go $Setup) -eq 0) 'installs'
List 'installed'
$key = 'HKEY_LOCAL_MACHINE\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\{B4B7E0D3-52C8-4E0F-9C57-3D0A7C1E8F26}_is1'
Compare-PC 'idle2' 'installed' @($app, $vst, $icon, $menuIcon, $key) 'after installing'
Check (Is-Tested) 'standalone and VST3 are the tested ones, byte for byte'
$l = (New-Object -ComObject WScript.Shell).CreateShortcut($icon)
Check ((Test-Path $icon) -and $l.TargetPath -eq $exe) 'desktop icon points to the standalone'
Check ((Get-ChildItem "$app\licenses").Count -eq 5 -and (Test-Path "$app\fonts\OFL.txt")) 'license files: ours, third-party list, both Steinberg SDKs, stb, and the font license'
$e = Entry
Check ($e.Count -eq 1 -and $e[0].DisplayVersion -eq '0.9.0' -and (Test-Path $e[0].UninstallString.Trim('"'))) 'in the Windows app list once, with its own uninstall'

Write-Host '== Open'
Mesa $true
Start-Process $icon
$p = $null; foreach ($i in 1..40) { $p = Get-Process 'HEM Snake Charmer' -ErrorAction SilentlyContinue | Where-Object MainWindowHandle -ne 0; if ($p) { break }; Start-Sleep -Milliseconds 500 }
Check ($null -ne $p) 'the desktop icon opens the window'
$un = "$app\unins000.exe"
if ($p) {
    $code = Go $un
    Check ($code -ne 0 -and (Test-Path $exe) -and (Test-Path $vst) -and -not $p.HasExited) "uninstall while it is open: refuses and leaves everything in place (exit code $code)"
    $null = $p.CloseMainWindow(); Check ($p.WaitForExit(30000)) 'closes with the X'
}
Check (Test-Path $settings) 'remembers its knobs in its own settings file'
$p = Start-Process $exe -ArgumentList '--exit-after', '4', '--picture', "`"$Pictures\installed_standalone.png`"" -PassThru; $null = $p.Handle
Check ($p.WaitForExit(60000) -and $p.ExitCode -eq 0) 'opens again and closes by itself'
Mesa $false
$out = & "$Kit\validator.exe" $vst 2>&1 | ForEach-Object { "$_" }; $code = $LASTEXITCODE
$ok = ($out | Select-String -SimpleMatch '[Succeeded]').Count; $no = ($out | Select-String -SimpleMatch '[Failed]').Count
Check ($code -eq 0 -and $no -eq 0 -and $ok -ge 47) "Steinberg's validator on the installed VST3: $ok passed, $no failed"
Copy-Item "$Kit\mesa\*.dll" $Kit
$out = & "$Kit\plugin_tests.exe" $vst "$Pictures\installed_plugin.png" 2>&1 | ForEach-Object { "$_" }; $code = $LASTEXITCODE
$out | Where-Object { $_ -match 'FAIL|^PLUGIN' } | ForEach-Object { Write-Host "      $_" }
Check ($code -eq 0) 'plugin tests on the installed VST3, window included'

Write-Host '== Uninstall'
Check ((Go $un) -eq 0) 'uninstalls'
foreach ($i in 1..20) { if (-not (Test-Path $app)) { break }; Start-Sleep -Milliseconds 500 }
List 'removed'
Compare-PC 'idle2' 'removed' @($setDir) 'after uninstalling'
Check (-not (Test-Path $app) -and -not (Test-Path $vst) -and -not (Test-Path $icon) -and -not (Test-Path $menuIcon) -and (Entry).Count -eq 0) 'program, VST3, icons and list entry are gone'

Write-Host '== Update over the top of an older version, while it is open'
Check ((Go "$Kit\older.exe") -eq 0 -and (Entry)[0].DisplayVersion -eq '0.8.9') 'older version installed'
foreach ($f in "$app\art\sheet.png", "$vst\Contents\Resources\art\panel.jpg") { Add-Content $f 'older' }     # so the update has something to replace
Check (-not (Is-Tested)) 'its files differ from the new ones'
[IO.File]::WriteAllText($settings, ([IO.File]::ReadAllText($settings) -replace 'threshold=[-\d.]+', 'threshold=-7'))
Mesa $true
$p = Start-Process $exe -PassThru; $null = $p.Handle; Start-Sleep 5
Check (-not $p.HasExited) 'it is open'
Check ((Go $Setup) -eq 0) 'updates'
Check ($p.WaitForExit(5000)) 'the open window was closed properly for the update'
Mesa $false
$e = Entry
Check ($e.Count -eq 1 -and $e[0].DisplayVersion -eq '0.9.0') 'still listed only once, now 0.9.0'
Check ((Is-Tested) -and (Get-Item "$app\art\sheet.png").Length -eq (Get-Item "$vst\Contents\Resources\art\sheet.png").Length) 'every file was replaced with the new one'
Check ([IO.File]::ReadAllText($settings) -match 'threshold=-7\s') 'the update keeps the remembered knobs'
Mesa $true
$p = Start-Process $exe -ArgumentList '--exit-after', '4' -PassThru; $null = $p.Handle
Check ($p.WaitForExit(60000) -and $p.ExitCode -eq 0) 'the updated version opens and closes'
Mesa $false
Check ((Go $un) -eq 0) 'uninstalls'
foreach ($i in 1..20) { if (-not (Test-Path $app)) { break }; Start-Sleep -Milliseconds 500 }
List 'end'
Compare-PC 'idle2' 'end' @($setDir) 'after update and uninstall'
$now = $others | ForEach-Object { if (Test-Path $_) { (Get-FileHash $_).Hash } else { 'gone' } }
Check (($now -join ',') -eq ($otherHash -join ',')) 'the other plugin, the other HEM app with its settings, the desktop file and the song are untouched'
Check ((Get-ChildItem $setDir).Count -eq 1) "left behind on purpose: $settings"
Write-Host ("INSTALLER: {0} failed. {1} bytes, SHA-256 {2}" -f $script:bad, (Get-Item $Setup).Length, (Get-FileHash $Setup).Hash)
exit $script:bad
