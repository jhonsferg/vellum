# SPDX-License-Identifier: MIT
<#
.SYNOPSIS
  Takes the Windows pictures of docs\images\windows: vellum's real window, title bar included.
.DESCRIPTION
  Run from PowerShell 7 with a windows-dev build (it needs the scripting commands):
    pwsh -File scripts\windows\screenshots.ps1
  The documents of docs\demo are copied to a temporary folder mounted as a drive, so that no
  user name shows, and each picture uses a fresh configuration. Only vellum's window is captured.
  Look at every picture before committing: the dialog lists the drives of the machine.
.PARAMETER Drive
  A free drive letter.
#>
[CmdletBinding()]
param(
    [string]$Exe = 'build\windows-dev\src\app\vellum.exe',
    [string]$Drive = 'V:'
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$exePath = (Resolve-Path (Join-Path $root $Exe)).Path
$out = Join-Path $root 'docs\images\windows'
if (Test-Path "$Drive\") { throw "$Drive is in use: choose another with -Drive" }

Add-Type -AssemblyName System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class Win {
  [StructLayout(LayoutKind.Sequential)] public struct Rect { public int L, T, R, B; }
  [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr v);
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out Rect r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h, int a, out Rect r, int n);
}
'@
[Win]::SetProcessDpiAwarenessContext([IntPtr]-4) | Out-Null  # real pixels

# Saves the window without the invisible borders Windows adds around it.
function Save-Window([IntPtr]$window, [string]$path) {
    $all = New-Object Win+Rect; $seen = New-Object Win+Rect
    [Win]::GetWindowRect($window, [ref]$all) | Out-Null
    [Win]::DwmGetWindowAttribute($window, 9, [ref]$seen, 16) | Out-Null
    $full = New-Object Drawing.Bitmap ($all.R - $all.L), ($all.B - $all.T)
    $graphics = [Drawing.Graphics]::FromImage($full)
    $dc = $graphics.GetHdc()
    [Win]::PrintWindow($window, $dc, 2) | Out-Null
    $graphics.ReleaseHdc($dc)
    $area = New-Object Drawing.Rectangle ($seen.L - $all.L), ($seen.T - $all.T), ($seen.R - $seen.L), ($seen.B - $seen.T)
    $cut = $full.Clone($area, $full.PixelFormat)
    $cut.Save($path)
    $cut.Dispose(); $graphics.Dispose(); $full.Dispose()
}

# name, theme, steps before the capture
$pictures = @(
    @{ Name = 'window'; Theme = 'oscuro'; Steps = @('key ctrl+shift+o') }
    @{ Name = 'window-light'; Theme = 'claro'; Steps = @('key f8') }
    @{ Name = 'drives'; Theme = 'oscuro'; Steps = @('key ctrl+o', 'click 344 196') }
)

$work = Join-Path ([IO.Path]::GetTempPath()) "vellum-windows-shots-$PID"
New-Item -ItemType Directory -Force "$work\notes", $out | Out-Null
Copy-Item "$root\docs\demo\*" "$work\notes" -Recurse
subst $Drive "$work\notes"
$saved = $env:APPDATA, $env:LOCALAPPDATA, $env:VELLUM_SCRIPT
try {
    foreach ($picture in $pictures) {
        $config = "$work\$($picture.Name)"
        New-Item -ItemType Directory -Force "$config\vellum" | Out-Null
        Set-Content "$config\vellum\config" "idioma = en`ntema = $($picture.Theme)`n"
        # The idle moves keep the script alive while the window is captured.
        $steps = @('resize 1280 800') + $picture.Steps + @('move 1270 790') * 100
        Set-Content "$config\script.txt" $steps
        $env:APPDATA = $config; $env:LOCALAPPDATA = $config; $env:VELLUM_SCRIPT = "$config\script.txt"
        $app = Start-Process $exePath -ArgumentList "$Drive\welcome.md" -PassThru -RedirectStandardOutput "$config\log.txt"
        try {
            Start-Sleep -Seconds 5
            $app.Refresh()
            Save-Window $app.MainWindowHandle "$out\$($picture.Name).png"
            Write-Host "ok  $($picture.Name)"
        } finally {
            if (-not $app.HasExited) { $app.Kill(); $app.WaitForExit() }
        }
    }
} finally {
    $env:APPDATA, $env:LOCALAPPDATA, $env:VELLUM_SCRIPT = $saved
    subst $Drive /d
    Remove-Item $work -Recurse -Force
}
