# Builds Pierr (Release) into build\release and makes it runnable in place: Qt's DLLs, QML
# modules and plugins next to pierr.exe (windeployqt), and libmpv.
#   .\scripts\build.ps1            # then: build\release\pierr.exe
#   .\scripts\build.ps1 -Clean
param([switch]$Clean)
. (Join-Path $PSScriptRoot 'env.ps1')
# The tools write warnings to stderr: their exit codes say whether they failed.
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build\release'
if (-not (Test-Path "$root\deps\mpv\mpv.lib") -or -not (Test-Path "$root\deps\rqbit\rqbit.exe")) { & (Join-Path $PSScriptRoot 'fetch-deps.ps1') }
if (-not (Test-Path "$root\deps\archive\lib\archive.lib")) { & (Join-Path $PSScriptRoot 'build-archive.ps1') }
if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }

cmake -S $root -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$QtDir" | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'cmake configure failed' }
cmake --build $build
if ($LASTEXITCODE -ne 0) { throw 'build failed' }

$exe = Join-Path $build 'pierr.exe'
# Qt's DLLs, plugins and the QML modules the QML imports (a few seconds; new imports need it).
windeployqt --release --qmldir "$root\qml" --no-translations --no-system-d3d-compiler --no-opengl-sw $exe | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'windeployqt failed' }
$mpvDll = Join-Path $build 'libmpv-2.dll'
if (-not (Test-Path $mpvDll) -or (Get-Item "$root\deps\mpv\libmpv-2.dll").LastWriteTime -gt (Get-Item $mpvDll).LastWriteTime) {
    Copy-Item "$root\deps\mpv\libmpv-2.dll" $build -Force
}

Copy-Item "$root\deps\rqbit\rqbit.exe" $build -Force
"Built $exe"
