# CI: builds the one Setup.exe, and packs the kit the second, clean robot PC tests it with.
$ErrorActionPreference = 'Stop'
$root = "$(Resolve-Path "$PSScriptRoot\..\..")"
$ver = (Get-Content "$root\VERSION" -Raw).Trim()
$bin = "$root\build\Release"; $bundle = "$root\build\VST3\Release\HEM Snake Charmer.vst3"; $kit = "$root\kit"
$iscc = "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe"
if (-not (Test-Path $iscc)) { choco install innosetup -y --no-progress | Out-Null }
New-Item -ItemType Directory -Force $kit | Out-Null
function Build([string]$v, [string]$dir, [string]$name) {
    & $iscc /Q "/O$dir" "/F$name" "/DAppVersion=$v" "/DBin=$bin" "/DBundle=$bundle" "/DVst3License=$root\build\_deps\vst3sdk-src\LICENSE.txt" `
        "/DAsioLicense=$root\asiosdk\sdk\LICENSE.txt" "/DStbLicense=$root\build\_deps\hybridcore-src\external\stb\LICENSE" "$root\installer\SnakeCharmer.iss"
    if ($LASTEXITCODE -ne 0) { Write-Host "FAIL  Inno Setup ($LASTEXITCODE)"; exit 1 }
}
Build $ver "$root\installer\output" 'HEM-Snake-Charmer-Setup'
Build '0.8.9' $kit 'older'      # a pretend older version, only to test updating over it

& $iscc /Q "/O$kit" "$root\tools\ci\blank.iss"
if ($LASTEXITCODE -ne 0) { Write-Host 'FAIL  blank installer'; exit 1 }

# Needs nothing that is not part of Windows 10/11
$bad = 0
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath
$dumpbin = (Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe" | Select-Object -Last 1).FullName
foreach ($f in "$bin\HEM Snake Charmer.exe", "$bundle\Contents\x86_64-win\HEM Snake Charmer.vst3") {
    $d = @(& $dumpbin /nologo /dependents $f | Where-Object { $_ -match '^\s+(\S+\.dll)\s*$' } | ForEach-Object { $_.Trim() })
    $extra = @($d | Where-Object { $_ -match '^(vcruntime|msvcp|ucrtbase|concrt|mfc)' -or ($_ -notmatch '^api-ms-win' -and -not (Test-Path "$env:SystemRoot\System32\$_")) })
    if ($d.Count -gt 3 -and $extra.Count -eq 0) { Write-Host "  PASS  $(Split-Path $f -Leaf) needs only Windows' own files: $($d -join ', ')" } else { Write-Host "  FAIL  $f needs: $($extra -join ', ') ($($d.Count) read)"; $bad++ }
}
function Hashes([string]$d) { Get-ChildItem $d -Recurse -File | Sort-Object FullName | ForEach-Object { $_.FullName.Substring($d.Length) + '|' + (Get-FileHash $_.FullName).Hash } }
Hashes $bundle | Set-Content "$kit\vst3.txt"
"HEM Snake Charmer.exe|$((Get-FileHash "$bin\HEM Snake Charmer.exe").Hash)" | Set-Content "$kit\exe.txt"
Copy-Item "$bin\plugin_tests.exe" $kit
New-Item -ItemType Directory -Force "$kit\mesa" | Out-Null
Get-ChildItem "$bin\*.dll" | Where-Object Name -ne 'TestAsioDriver.dll' | Copy-Item -Destination "$kit\mesa"
Copy-Item (Get-ChildItem "$root\build" -Recurse -Filter validator.exe | Where-Object FullName -match '\\Release\\' | Select-Object -First 1).FullName $kit
$s = "$root\installer\output\HEM-Snake-Charmer-Setup.exe"
Write-Host "SETUP: $((Get-Item $s).Length) bytes, SHA-256 $((Get-FileHash $s).Hash)"
exit $bad
