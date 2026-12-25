# SPDX-License-Identifier: MIT
<#
.SYNOPSIS
  Prepares a Windows machine and builds vellum: checks the tools, loads the Visual
  Studio environment, builds Skia once, then configures, builds and tests.
.DESCRIPTION
  Run from the repository, in PowerShell:
    powershell -ExecutionPolicy Bypass -File scripts\windows\bootstrap.ps1 -CheckOnly
  Nothing is installed unless -InstallTools is given. See docs\building.md and
  .claude\WINDOWS.md.
.PARAMETER CheckOnly
  Only report which tools are present or missing.
.PARAMETER InstallTools
  Install the missing tools with winget, and clone vcpkg into %USERPROFILE%\vcpkg.
.PARAMETER Preset
  CMake preset: windows-dev (default) or windows-release.
.PARAMETER SkipTests
  Do not run the tests.
#>
[CmdletBinding()]
param(
    [switch]$CheckOnly,
    [switch]$InstallTools,
    [ValidateSet('windows-dev', 'windows-release')]
    [string]$Preset = 'windows-dev',
    [switch]$SkipTests
)

$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location $root

function Step($text) { Write-Host "`n== $text" -ForegroundColor Cyan }

# Native programs do not stop the script by themselves.
function Run($program) {
    & $program @args
    if ($LASTEXITCODE -ne 0) { throw "$program failed with exit code $LASTEXITCODE" }
}

function Update-PathFromRegistry {
    $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' +
        [Environment]::GetEnvironmentVariable('Path', 'User') + ';' + $env:Path
}

function Test-Python {
    # On a fresh Windows `python` is a Store alias that only writes an error, which
    # must not stop the script.
    $ErrorActionPreference = 'Continue'
    (Get-Command python -ErrorAction SilentlyContinue) -and
        ("$(& python --version 2>&1)" -match 'Python 3')
}

function Find-VisualStudio {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (-not (Test-Path $vswhere)) { return $null }
    & $vswhere -latest -products * -property installationPath `
        -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64
}

function Find-Patch {
    $candidates = @("$env:ProgramFiles\Git\usr\bin\patch.exe")
    $git = Get-Command git -ErrorAction SilentlyContinue
    if ($git) { $candidates += Join-Path (Split-Path (Split-Path $git.Source)) 'usr\bin\patch.exe' }
    $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
}

function Find-Vcpkg {
    $candidates = @($env:VCPKG_ROOT, $env:VCPKG_INSTALLATION_ROOT, "$env:USERPROFILE\vcpkg", 'C:\vcpkg')
    $candidates | Where-Object { $_ -and (Test-Path (Join-Path $_ 'vcpkg.exe')) } |
        Select-Object -First 1
}

# name, how to detect it, winget package
$tools = @(
    @{ Name = 'git'; Test = { Get-Command git -ErrorAction SilentlyContinue }; Id = 'Git.Git' }
    @{ Name = 'python'; Test = { Test-Python }; Id = 'Python.Python.3.12' }
    @{ Name = 'cmake'; Test = { Get-Command cmake -ErrorAction SilentlyContinue }; Id = 'Kitware.CMake' }
    @{ Name = 'ninja'; Test = { Get-Command ninja -ErrorAction SilentlyContinue }; Id = 'Ninja-build.Ninja' }
    # Skia's Windows arguments expect LLVM in this folder (cmake/skia/args.windows.gn.in).
    @{ Name = 'LLVM (clang-cl)'; Test = { Test-Path "$env:ProgramFiles\LLVM\bin\clang-cl.exe" }; Id = 'LLVM.LLVM' }
    @{ Name = 'Visual Studio C++ tools'; Test = { Find-VisualStudio }; Id = 'Microsoft.VisualStudio.2022.BuildTools' }
    @{ Name = 'win_bison and win_flex'; Test = { Get-Command win_bison -ErrorAction SilentlyContinue }; Id = 'WinFlexBison.win_flex_bison' }
)

Step 'Checking tools'
Update-PathFromRegistry
$missing = @()
foreach ($tool in $tools) {
    if (& $tool.Test) { Write-Host "  ok       $($tool.Name)" }
    else { Write-Host "  MISSING  $($tool.Name)  (winget install $($tool.Id))"; $missing += $tool }
}
$vcpkg = Find-Vcpkg
if ($vcpkg) { Write-Host "  ok       vcpkg ($vcpkg)" } else { Write-Host '  MISSING  vcpkg' }

if ($InstallTools) {
    Step 'Installing what is missing'
    foreach ($tool in $missing) {
        $extra = @()
        if ($tool.Id -eq 'Microsoft.VisualStudio.2022.BuildTools') {
            $extra = @('--override', '--passive --wait --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended')
        }
        Run winget install --exact --id $tool.Id --accept-package-agreements --accept-source-agreements @extra
    }
    Update-PathFromRegistry
    if (-not (Find-Vcpkg)) {
        Run git clone https://github.com/microsoft/vcpkg.git "$env:USERPROFILE\vcpkg"
        Run "$env:USERPROFILE\vcpkg\bootstrap-vcpkg.bat" -disableMetrics
    }
    $vcpkg = Find-Vcpkg
    $missing = @($tools | Where-Object { -not (& $_.Test) })
}

if ($CheckOnly) { exit ([int]($missing.Count -gt 0 -or -not $vcpkg)) }
if ($missing.Count -gt 0 -or -not $vcpkg) {
    throw 'Tools are missing. Run again with -InstallTools, then open a new terminal if one is still not found.'
}
$patch = Find-Patch
if (-not $patch) { throw 'patch.exe not found: it comes with Git for Windows (usr\bin).' }

Step 'Loading the Visual Studio environment'
$vcvars = Join-Path (Find-VisualStudio) 'VC\Auxiliary\Build\vcvars64.bat'
cmd /c "`"$vcvars`" >nul && set" | ForEach-Object {
    if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
}
$env:Path = "$env:ProgramFiles\LLVM\bin;$env:Path"
# winget puts links to win_bison and win_flex on PATH, and through a link win_bison
# does not find its data folder: use the folder of the package.
$bison = (Get-Command win_bison).Source
if ($bison -like '*\WinGet\Links\*') {
    $packages = Join-Path (Split-Path (Split-Path $bison)) 'Packages'
    $real = Get-ChildItem "$packages\WinFlexBison*" -Recurse -Filter win_bison.exe |
        Select-Object -First 1
    if ($real) { $env:Path = "$($real.DirectoryName);$env:Path" }
}
$env:VCPKG_ROOT = $vcpkg
# Skia has paths longer than Windows allows by default. Only for this run.
$env:GIT_CONFIG_COUNT = '1'
$env:GIT_CONFIG_KEY_0 = 'core.longpaths'
$env:GIT_CONFIG_VALUE_0 = 'true'

Step 'Submodules'
Run git submodule update --init --recursive

Step 'Skia (the first time takes long and about 10 GB of disk)'
if (Test-Path 'third_party\skia\out\release\skia.lib') { Write-Host '  already built' }
else {
    Run python scripts\skia\fetch_skia.py
    Run python scripts\skia\build_skia.py --config release
}

Step "Configuring ($Preset)"
Run cmake --preset $Preset "-DPATCH_PROGRAM=$($patch -replace '\\', '/')"

Step 'Building'
# CTest reads the test names, some with accents, with the console code page.
chcp 65001 | Out-Null
Run cmake --build --preset $Preset

if (-not $SkipTests -and $Preset -eq 'windows-dev') {
    Step 'Tests'
    Run ctest --preset $Preset
    Step 'Application scripts'
    Run python .claude\testing\run_app_scripts.py --exe "build\$Preset\src\app\vellum.exe"
}

Step 'Done'
Write-Host "  build\$Preset\src\app\vellum.exe"
