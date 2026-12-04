# Builds the installer: dist\Pierr-<version>.msi (the name the in-app updater looks for on a release).
# Stages only what the app needs to run (build\stage), adds the Visual C++ runtime beside it, and
# packs it with WiX 5 (a dotnet tool in C:\Qt\buildtools\wix; installed on first use).
#   .\scripts\package.ps1
param([switch]$SkipBuild)
$root = Split-Path -Parent $PSScriptRoot
if (-not $SkipBuild) { & (Join-Path $PSScriptRoot 'build.ps1') }
. (Join-Path $PSScriptRoot 'env.ps1')
$ErrorActionPreference = 'Stop'

$version = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'project\(Pierr VERSION ([\d.]+)').Matches[0].Groups[1].Value
$release = Join-Path $root 'build\release'
$stage = Join-Path $root 'build\stage'
if (Test-Path $stage) { Remove-Item -Recurse -Force $stage }
New-Item -ItemType Directory $stage | Out-Null

# The program and what it needs, gathered afresh by windeployqt (not copied from build\release,
# which keeps whatever older builds left there). Left out: QML debugging and touch input plugins,
# Direct3D's shader compilers (Pierr draws with OpenGL) and the VC++ installer (its DLLs go in
# directly below).
Copy-Item "$release\pierr.exe", "$release\libmpv-2.dll", "$release\rqbit.exe" $stage
windeployqt --release --qmldir "$root\qml" --no-translations --no-system-d3d-compiler --no-system-dxc-compiler `
    --no-opengl-sw --no-compiler-runtime --skip-plugin-types qmltooling,generic "$stage\pierr.exe" | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }
# The Visual C++ runtime next to the program: works on a PC that never installed it.
$crt = Join-Path $env:VCToolsRedistDir 'x64\Microsoft.VC143.CRT'
Copy-Item "$crt\*.dll" $stage
# The license and where the source and the bundled components come from (libmpv's build is GPL).
Copy-Item "$root\LICENSE" "$stage\LICENSE.txt"
Copy-Item "$root\installer\NOTICE.txt" $stage

$wix = 'C:\Qt\buildtools\wix\wix.exe'
if (-not (Test-Path $wix)) { dotnet tool install wix --version 5.0.2 --tool-path (Split-Path $wix) | Out-Null }
# The Util extension (closing a running Pierr), into WiX's per-user extension cache on first use.
if (-not ((& $wix extension list -g) -match 'WixToolset\.Util\.wixext 5\.0\.2')) { & $wix extension add -g WixToolset.Util.wixext/5.0.2 | Out-Null }
$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force $dist | Out-Null
$msi = Join-Path $dist "Pierr-$version.msi"
& $wix build "$root\installer\Pierr.wxs" -arch x64 -ext WixToolset.Util.wixext -d "Version=$version" -d "Stage=$stage" -d "Resources=$root\resources" -o $msi
if ($LASTEXITCODE -ne 0) { throw 'wix build failed' }
Remove-Item "$dist\*.wixpdb" -ErrorAction SilentlyContinue
$hash = (Get-FileHash $msi -Algorithm SHA256).Hash.ToLower()
"Built $msi ($([math]::Round((Get-Item $msi).Length / 1MB, 1)) MB, sha256 $hash)"
