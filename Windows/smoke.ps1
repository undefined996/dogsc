# Run on an unlocked Windows desktop with FFmpeg on PATH.
# Records the primary display for about 5 seconds. Close private windows first.
$ErrorActionPreference = 'Stop'
$null = Get-Command ffprobe, ffmpeg
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class DogSCTest {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr w, IntPtr l);
}
'@
$videos = [Environment]::GetFolderPath('MyVideos')
$exe = Join-Path $PSScriptRoot 'DogSC.exe'
if (!(Test-Path $exe)) { $exe = Join-Path $PSScriptRoot '../.build/windows/DogSC.exe' }
$app = Start-Process $exe -PassThru
if (!$app.WaitForInputIdle(10000)) { throw 'Window not ready' }
$hwnd = $app.MainWindowHandle
if ($hwnd -eq [IntPtr]::Zero) { throw 'Missing main window' }
$start = Get-Date
function Invoke-RecordButton {
    if (![DogSCTest]::PostMessage($hwnd, 0x111, [IntPtr]1, [IntPtr]0)) { throw 'Button failed' }
}
Invoke-RecordButton
Start-Sleep -Seconds 5
Invoke-RecordButton
Start-Sleep -Seconds 3
$file = Get-ChildItem $videos -Filter 'DogSC-*.mp4' | Where-Object CreationTime -ge $start |
    Sort-Object CreationTime -Descending | Select-Object -First 1
if (!$file) { throw 'No new recording' }
$metadata = ffprobe -v error -show_streams -show_format -of json $file.FullName | ConvertFrom-Json
if ($LASTEXITCODE -or $metadata.streams[0].codec_name -ne 'h264' -or [double]$metadata.format.duration -lt 2) {
    throw 'Invalid H.264 or duration'
}
ffmpeg -v error -xerror -i $file.FullName -f null -
if ($LASTEXITCODE) { throw 'Decode failed' }
$app.CloseMainWindow() | Out-Null
Write-Output "Decoded $($file.FullName). Check orientation, pointer and zoom visually."
