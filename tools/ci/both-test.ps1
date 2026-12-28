# CI, on a clean robot PC: HEM Snake Charmer and HEM Snake Charmer 3D installed together. Removing either one leaves the other whole and working.
param([Parameter(Mandatory)][string]$Got, [Parameter(Mandatory)][string]$Pictures)
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Force $Pictures | Out-Null
$Got = "$(Resolve-Path $Got)"; $Pictures = "$(Resolve-Path $Pictures)"
$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  PASS  $what" } else { Write-Host "  FAIL  $what"; $script:bad++ } }
function Go([string]$f) { $p = Start-Process $f -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -PassThru; $null = $p.Handle; if ($p.WaitForExit(120000)) { $p.ExitCode } else { $p.Kill(); 999 } }
function Hashes([string]$d) { Get-ChildItem $d -Recurse -File | Sort-Object FullName | ForEach-Object { $_.FullName.Substring($d.Length) + '|' + (Get-FileHash $_.FullName).Hash } }
function Product([string]$name, [string]$kit, [string]$from) {
    [pscustomobject]@{ Name = $name; Kit = "$Got\$kit"; Setup = "$Got\$from\$($name.Replace(' ', '-'))-Setup.exe"
        App = "$env:ProgramFiles\Hybrid Elite Mafia\$name"; Vst = "$env:CommonProgramFiles\VST3\$name.vst3"; Settings = "$env:APPDATA\$name\settings.txt"
        Icon = "$([Environment]::GetFolderPath('CommonDesktopDirectory'))\$name.lnk"; MenuIcon = "$([Environment]::GetFolderPath('CommonPrograms'))\$name.lnk" }
}
$old = Product 'HEM Snake Charmer' 'kit' 'original'; $new = Product 'HEM Snake Charmer 3D' 'kit3' 'HEM-Snake-Charmer-3D-Setup'
function Entry($p) { @(Get-ItemProperty 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*' | Where-Object { $_.PSObject.Properties['DisplayName'] -and $_.DisplayName -eq $p.Name }).Count }
function Gone($p) { foreach ($i in 1..20) { if (-not (Test-Path $p.App)) { break }; Start-Sleep -Milliseconds 500 }; -not ((Test-Path $p.App) -or (Test-Path $p.Vst) -or (Test-Path $p.Icon) -or (Test-Path $p.MenuIcon) -or (Entry $p)) }
function State($p) { (@(Hashes $p.App) + @(Hashes $p.Vst) + (Get-FileHash $p.Icon).Hash + (Get-FileHash $p.MenuIcon).Hash + (Get-FileHash $p.Settings).Hash + (Entry $p)) -join "`n" }
function Open($p, [string]$picture) {   # software graphics files only while it runs: the robot has no graphics card
    $dlls = Get-ChildItem "$($p.Kit)\mesa\*.dll"
    $dlls | Copy-Item -Destination $p.App
    $r = Start-Process "$($p.App)\$($p.Name).exe" -ArgumentList '--exit-after', '4', '--picture', "`"$Pictures\$picture`"" -PassThru; $null = $r.Handle
    $ok = $r.WaitForExit(60000) -and $r.ExitCode -eq 0
    $dlls | ForEach-Object { Remove-Item (Join-Path $p.App $_.Name) }
    $ok
}
function Works($p, [string]$when) {
    Check (@(Compare-Object @(Hashes $p.Vst) @(Get-Content "$($p.Kit)\vst3.txt")).Count -eq 0) "$when, $($p.Name): VST3 is byte for byte the tested one"
    $before = [IO.File]::ReadAllText($p.Settings)
    Check (Open $p "$($when.Replace(' ', '_'))_$($p.Name.Replace(' ', '_')).png") "$when, $($p.Name): opens and closes"
    Check ([IO.File]::ReadAllText($p.Settings) -match [regex]::Match($before, 'threshold=\S+').Value) "$when, $($p.Name): its remembered Threshold is still there"
    Copy-Item "$($p.Kit)\mesa\*.dll" $p.Kit
    $out = & "$($p.Kit)\plugin_tests.exe" $p.Vst 2>&1 | ForEach-Object { "$_" }; $code = $LASTEXITCODE
    $out | Where-Object { $_ -match 'FAIL' } | ForEach-Object { Write-Host "      $_" }
    Check ($code -eq 0) "$when, $($p.Name): plugin tests on the installed VST3, sound and window"
}

Write-Host '== Install both'
Check ((Go $old.Setup) -eq 0 -and (Open $old 'first_old.png')) 'the original installs and opens'
$was = State $old
Check ((Go $new.Setup) -eq 0) '3D installs next to it'
Check ((State $old) -eq $was) 'installing 3D changed nothing of the original: files, icons, settings, list entry'
Check ((Entry $old) -eq 1 -and (Entry $new) -eq 1) 'two entries in the Windows app list'
Check (Open $new 'first_new.png') '3D opens'
Check ((State $old) -eq $was) 'running 3D changed nothing of the original'
foreach ($x in @($old, -5), @($new, -15)) { [IO.File]::WriteAllText($x[0].Settings, ([IO.File]::ReadAllText($x[0].Settings) -replace 'threshold=[-\d.]+', "threshold=$($x[1])")) }
Works $old 'both installed'; Works $new 'both installed'

Write-Host '== Update 3D from an older version, with the original there'
$was = State $old
Check ((Go "$($new.Kit)\older.exe") -eq 0 -and (Go $new.Setup) -eq 0 -and (Entry $new) -eq 1) '3D updates, listed once'
Check ([IO.File]::ReadAllText($new.Settings) -match 'threshold=-15\s') '3D kept its knobs'
Check ((State $old) -eq $was) 'the original is untouched by the update'
Works $new 'after the update'

Write-Host '== Remove the 3D one'
$was = State $old
Check ((Go "$($new.App)\unins000.exe") -eq 0 -and (Gone $new)) 'HEM Snake Charmer 3D is gone'
Check ((State $old) -eq $was) 'every file, icon, setting and list entry of the original is untouched'
Works $old 'after removing 3D'

Write-Host '== Install 3D again, then remove the original'
Check ((Go $new.Setup) -eq 0) '3D installs again'
Check ([IO.File]::ReadAllText($new.Settings) -match 'threshold=-15\s') 'and still has its own knobs'
$was = State $new
Check ((Go "$($old.App)\unins000.exe") -eq 0 -and (Gone $old)) 'HEM Snake Charmer is gone'
Check ((State $new) -eq $was) 'every file, icon, setting and list entry of the 3D one is untouched'
Works $new 'after removing the original'
Write-Host "BOTH: $script:bad failed"
exit $script:bad
