# Puts the build tools on PATH for this PowerShell session: MSVC (Visual Studio 2022's
# vcvars64), Qt, and CMake + Ninja (from the venv next to Qt). Dot-source it:
#   . .\scripts\env.ps1
# Qt is installed with aqtinstall (see docs/DEVELOPMENT.md).
$ErrorActionPreference = 'Stop'
$script:QtDir = if ($env:PIERR_QT) { $env:PIERR_QT } else { 'C:\Qt\6.10.3\msvc2022_64' }
$tools = 'C:\Qt\buildtools\Scripts'

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    if (-not $vs) { throw 'Visual Studio with the C++ tools (x64) is not installed' }
    $vcvars = Join-Path $vs 'VC\Auxiliary\Build\vcvars64.bat'
    # Run vcvars in cmd and copy the environment it leaves (vcvars looks for vswhere on PATH).
    $env:PATH = "$(Split-Path $vswhere);$env:PATH"
    cmd /c "`"$vcvars`" >nul 2>nul && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($Matches[1])" -Value $Matches[2] }
    }
}
# The build folder: with PIERR_BUILD_DIR set (a Dev Drive on this PC), build\ is a junction to it, so
# build\release\pierr.exe and the other paths in the docs work either way. Without it, build\ is a
# plain folder in the repository.
if (-not $env:PIERR_BUILD_DIR) { $env:PIERR_BUILD_DIR = [Environment]::GetEnvironmentVariable('PIERR_BUILD_DIR', 'User') }
$buildLink = Join-Path (Split-Path -Parent $PSScriptRoot) 'build'
if ($env:PIERR_BUILD_DIR) {
    New-Item -ItemType Directory -Force $env:PIERR_BUILD_DIR | Out-Null
    $existing = Get-Item -LiteralPath $buildLink -Force -ErrorAction SilentlyContinue
    if (-not $existing) { New-Item -ItemType Junction -Path $buildLink -Target $env:PIERR_BUILD_DIR | Out-Null }
    elseif ($existing.LinkType -ne 'Junction') { Write-Warning "build\ is a plain folder, so PIERR_BUILD_DIR is not used: delete build\ to move it." }
}
foreach ($dir in @("$QtDir\bin", $tools)) {
    if (-not (Test-Path $dir)) { throw "Missing $dir (see docs/DEVELOPMENT.md)" }
    if (($env:PATH -split ';') -notcontains $dir) { $env:PATH = "$dir;$env:PATH" }
}
