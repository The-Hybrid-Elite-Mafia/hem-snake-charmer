# CI: Windows' own speaking voice says words full of S, for the tests. Never shipped, never stored in the repository.
param([Parameter(Mandatory)][string]$Out)
Add-Type -AssemblyName System.Speech
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(48000, [System.Speech.AudioFormat.AudioBitsPerSample]::Sixteen, [System.Speech.AudioFormat.AudioChannel]::Mono)
$s.SetOutputToWaveFile($Out, $f)
$s.Speak('She sells sea shells by the sea shore. Six silver snakes hiss across the stage. This is Steven, on the microphone, singing strong songs.')
$s.Dispose()
Write-Host "voice: $((Get-Item $Out).Length) bytes"
if ((Get-Item $Out).Length -lt 200000) { exit 1 }
