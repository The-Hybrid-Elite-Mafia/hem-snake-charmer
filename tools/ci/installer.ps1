# CI: builds the one Setup.exe, then installs, updates and removes it on the clean robot PC and looks at what changed.
$ErrorActionPreference = 'Stop'
$root = Resolve-Path "$PSScriptRoot\..\.."
$ver = (Get-Content "$root\VERSION" -Raw).Trim()
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { choco install innosetup -y --no-progress | Out-Null }
& $iscc /Q "/DAppVersion=$ver" "/DBin=$root\build\Release" "/DBundle=$root\build\VST3\Release\HEM Snake Charmer.vst3" "/DVst3License=$root\build\_deps\vst3sdk-src\LICENSE.txt" `
    "/DAsioLicense=$root\asiosdk\sdk\LICENSE.txt" "/DStbLicense=$root\build\_deps\hybridcore-src\external\stb\LICENSE" "$root\installer\SnakeCharmer.iss"
if ($LASTEXITCODE -ne 0) { Write-Host "Inno Setup failed ($LASTEXITCODE)"; exit 1 }
$setup = "$root\installer\output\HEM-Snake-Charmer-Setup.exe"
$app = "$env:ProgramFiles\Hybrid Elite Mafia\HEM Snake Charmer"
$vstDir = "$env:CommonProgramFiles\VST3"
$vst = "$vstDir\HEM Snake Charmer.vst3"
$icon = Join-Path ([Environment]::GetFolderPath('CommonDesktopDirectory')) 'HEM Snake Charmer.lnk'
$settings = "$env:APPDATA\HEM Snake Charmer\settings.txt"
$script:bad = 0
function Check([bool]$ok, [string]$what) { if ($ok) { Write-Host "  PASS  $what" } else { Write-Host "  FAIL  $what"; $script:bad++ } }
function Go([string]$exe) { (Start-Process $exe -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART' -Wait -PassThru).ExitCode }
function Hashes([string]$d) { Get-ChildItem $d -Recurse -File | Sort-Object FullName | ForEach-Object { $_.FullName.Substring($d.Length) + (Get-FileHash $_.FullName).Hash } }

New-Item -ItemType Directory -Force "$vstDir\Somebody Else.vst3" | Out-Null
'not ours' | Set-Content "$vstDir\Somebody Else.vst3\file.txt"
Check ((Go $setup) -eq 0) 'installs'
Check (Test-Path "$app\HEM Snake Charmer.exe") 'standalone is there'
Check ($null -eq (Compare-Object (Hashes $vst) (Hashes "$root\build\VST3\Release\HEM Snake Charmer.vst3"))) 'installed VST3 is the tested one, byte for byte'
Check (Test-Path $icon) 'desktop icon'
Check ((Get-ChildItem "$app\licenses").Count -eq 6) 'license files'
$n = @(Get-ItemProperty 'HKLM:\Software\Microsoft\Windows\CurrentVersion\Uninstall\*' | Where-Object { $_.PSObject.Properties['DisplayName'] -and $_.DisplayName -eq 'HEM Snake Charmer' }).Count
Check ($n -eq 1) 'listed once in Windows Apps, with its own uninstall'
Copy-Item "$root\build\Release\*.dll" $app   # software OpenGL for the robot only
New-Item -ItemType Directory -Force (Split-Path $settings) | Out-Null
"HEM-SNAKE-CHARMER`nversion=1`nthreshold=-7`n" | Set-Content $settings -NoNewline
$p = Start-Process "$app\HEM Snake Charmer.exe" -ArgumentList '--exit-after', '4' -PassThru
Check ($p.WaitForExit(60000) -and $p.ExitCode -eq 0) 'installed standalone opens and closes'
Get-ChildItem "$root\build\Release\*.dll" | ForEach-Object { Remove-Item (Join-Path $app $_.Name) }
Check ((Go $setup) -eq 0) 'installs again over itself (update)'
Check ((Get-Content $settings -Raw) -match 'threshold=-7') 'update keeps the remembered knobs'
Check ((Go "$app\unins000.exe") -eq 0) 'uninstalls'
Start-Sleep 3
Check (-not (Test-Path $app) -and -not (Test-Path $vst) -and -not (Test-Path $icon)) 'program, VST3 and icon are gone'
Check ((Test-Path "$vstDir\Somebody Else.vst3\file.txt") -and (Test-Path $settings)) 'other plugins and the remembered knobs were not touched'
Write-Host ("INSTALLER: {0} failed. {1:N1} MB, SHA-256 {2}" -f $script:bad, ((Get-Item $setup).Length / 1MB), (Get-FileHash $setup).Hash)
exit $script:bad
