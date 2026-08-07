Add-Type -AssemblyName System.Windows.Forms
Add-Type -AssemblyName System.Drawing

$exe = Join-Path $PSScriptRoot "build\bin\compositor\compositor.exe"
$out = Join-Path $PSScriptRoot "img\preview.png"
$work = Split-Path $exe
if (-not (Test-Path $exe)) { throw "Build the hero first under $PSScriptRoot\build" }

$ini = Join-Path $work "data\user\workspaces\imgui.ini"
Remove-Item $ini -Force -ErrorAction SilentlyContinue

$proc = Start-Process -FilePath $exe -WorkingDirectory $work -PassThru
$deadline = (Get-Date).AddSeconds(20)
$hwnd = [IntPtr]::Zero
while ((Get-Date) -lt $deadline) {
	Start-Sleep -Milliseconds 400
	if ($proc.HasExited) { throw "compositor exited early: $($proc.ExitCode)" }
	$p = Get-Process -Id $proc.Id -ErrorAction SilentlyContinue
	if ($p -and $p.MainWindowHandle -ne [IntPtr]::Zero) {
		$hwnd = $p.MainWindowHandle
		break
	}
}
if ($hwnd -eq [IntPtr]::Zero) { throw "No main window" }
Start-Sleep -Seconds 1

$cs = @"
using System;
using System.Runtime.InteropServices;
public static class Win32ShotCo {
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hWnd, out RECT lpRect);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hWnd, IntPtr hdcBlt, uint nFlags);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr hWnd);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left; public int Top; public int Right; public int Bottom; }
}
"@
Add-Type -TypeDefinition $cs
[void][Win32ShotCo]::SetForegroundWindow($hwnd)
Start-Sleep -Milliseconds 300
$rect = New-Object Win32ShotCo+RECT
[void][Win32ShotCo]::GetWindowRect($hwnd, [ref]$rect)
$w = $rect.Right - $rect.Left
$h = $rect.Bottom - $rect.Top
$bmp = New-Object System.Drawing.Bitmap $w, $h
$g = [System.Drawing.Graphics]::FromImage($bmp)
$hdc = $g.GetHdc()
$ok = [Win32ShotCo]::PrintWindow($hwnd, $hdc, 2)
$g.ReleaseHdc($hdc)
$g.Dispose()
if (-not $ok) {
	$g2 = [System.Drawing.Graphics]::FromImage($bmp)
	$g2.CopyFromScreen($rect.Left, $rect.Top, 0, 0, (New-Object System.Drawing.Size($w, $h)))
	$g2.Dispose()
}
New-Item -ItemType Directory -Path (Split-Path $out) -Force | Out-Null
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
$bmp.Dispose()
Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue
Write-Output "Saved $out ($w x $h)"

