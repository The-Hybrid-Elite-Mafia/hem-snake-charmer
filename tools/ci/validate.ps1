# CI: Steinberg's own validator on the finished plugin.
param([string]$BuildDir = 'build', [string]$Name = 'HEM Snake Charmer')
$v = Get-ChildItem $BuildDir -Recurse -Filter validator.exe | Where-Object FullName -match '\\Release\\' | Select-Object -First 1
$b = Get-ChildItem $BuildDir -Recurse -Directory -Filter "$Name.vst3" | Where-Object FullName -match '\\Release\\' | Select-Object -First 1
if (-not $v -or -not $b) { Write-Host 'validator or plugin missing'; exit 1 }
$out = & $v.FullName $b.FullName 2>&1 | ForEach-Object { "$_" }
$code = $LASTEXITCODE
$out | Where-Object { $_ -match 'Failed|ERROR|Warning|Result|name =|vendor =|version =|subCategories' } | ForEach-Object { Write-Host $_ }
Write-Host "VALIDATOR: $(($out | Select-String -SimpleMatch '[Succeeded]').Count) tests succeeded, $(($out | Select-String -SimpleMatch '[Failed]').Count) failed, exit code $code"
exit $code
