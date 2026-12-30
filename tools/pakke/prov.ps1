# Unpacks the Windows zip and starts it without anything from the build environment.
#   pwsh tools/pakke/prov.ps1 build/pakke/NordCAM-0.1.0-windows.zip picture.png
param([string]$zip, [string]$picture)
$ErrorActionPreference = 'Stop'
$work = Join-Path ([IO.Path]::GetTempPath()) ([Guid]::NewGuid())
Expand-Archive $zip $work
$exe = (Get-ChildItem "$work/NordCAM-*/nordcam.exe").FullName
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
Get-ChildItem env: | Where-Object Name -match '^(CONDA|MAMBA|QT|CSF)' | ForEach-Object { Remove-Item "env:$($_.Name)" }
$p = Start-Process $exe -PassThru
Start-Sleep 12
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$screen = [Windows.Forms.Screen]::PrimaryScreen.Bounds
$image = New-Object Drawing.Bitmap $screen.Width, $screen.Height
[Drawing.Graphics]::FromImage($image).CopyFromScreen($screen.Location, [Drawing.Point]::Empty, $screen.Size)
New-Item -ItemType Directory -Force (Split-Path $picture) | Out-Null
$image.Save([IO.Path]::GetFullPath($picture, (Get-Location).Path))
if ($p.HasExited) { throw "The program stopped with code $($p.ExitCode)" }
$p.Refresh()
"Window: '$($p.MainWindowTitle)'"
$outside = $p.Modules | Where-Object { -not $_.FileName.StartsWith((Split-Path $exe)) -and $_.FileName -notlike "$env:SystemRoot*" }
$outside | ForEach-Object { $_.FileName }
Stop-Process $p
if ($outside) { throw 'It uses libraries that are not in the zip' }
