# Downloads what Pierr builds and runs with, pinned and checksum-checked:
# - libmpv (shinchiro's mpv-winbuild-cmake build) into deps/mpv: the DLL, its headers, and an MSVC
#   import library made from the DLL's exports;
# - rqbit 9.1.0 (the same librqbit as the Android app), the torrent engine, into deps/rqbit.
# - libarchive, built from source by build-archive.ps1 (run at the end).
# Not in git: run it on a fresh checkout.
#   .\scripts\fetch-deps.ps1
. (Join-Path $PSScriptRoot 'env.ps1')
$root = Split-Path -Parent $PSScriptRoot
$target = Join-Path $root 'deps\mpv'
New-Item -ItemType Directory -Force "$target\include\mpv" | Out-Null

$tag = '20261111'
$name = 'mpv-dev-x86_64-20261111-git-bcde6b93cc.7z'
$sha256 = '273c079b11ea5575822f972756f4c9a71149a5c10130353abeb8586738938452'
$work = Join-Path ([IO.Path]::GetTempPath()) "pierr-libmpv-$tag"
New-Item -ItemType Directory -Force $work | Out-Null
$archive = Join-Path $work $name
if (-not (Test-Path $archive)) {
    Invoke-WebRequest "https://github.com/shinchiro/mpv-winbuild-cmake/releases/download/$tag/$name" -OutFile $archive
}
if ((Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $sha256) {
    Remove-Item $archive
    throw "Checksum mismatch for $name"
}
$sevenZip = Join-Path $env:ProgramFiles '7-Zip\7z.exe'
if (Test-Path $sevenZip) { & $sevenZip x -y "-o$work\x" $archive | Out-Null } else { New-Item -ItemType Directory -Force "$work\x" | Out-Null; tar -xf $archive -C "$work\x" }
Copy-Item "$work\x\include\mpv\*.h" "$target\include\mpv" -Force
Copy-Item "$work\x\libmpv-2.dll" $target -Force

# The archive's import library is MinGW's: make an MSVC one from the DLL's exports.
$exports = dumpbin /nologo /exports "$target\libmpv-2.dll" |
    Where-Object { $_ -match '^\s+\d+\s+[0-9A-F]+\s+[0-9A-F]{8}\s+(mpv_\w+)' } |
    ForEach-Object { $Matches[1] }
if (-not $exports) { throw 'No mpv_* exports found in libmpv-2.dll' }
Set-Content "$work\mpv.def" (@('LIBRARY libmpv-2', 'EXPORTS') + $exports) -Encoding ascii
lib /nologo /def:"$work\mpv.def" /machine:x64 /out:"$target\mpv.lib" | Out-Null
if ($LASTEXITCODE -ne 0) { throw 'lib.exe failed' }
Remove-Item -Recurse -Force $work
"libmpv ($tag, $($exports.Count) functions) -> $target"

# rqbit
$rqbitDir = Join-Path $root 'deps\rqbit'
New-Item -ItemType Directory -Force $rqbitDir | Out-Null
$rqbit = Join-Path $rqbitDir 'rqbit.exe'
$rqbitSha = '9fb0c0dbe63ea7ca04611039e0244e570d115e79d3a0d4ac2bba22b9d80f3cbc'
if (-not (Test-Path $rqbit) -or (Get-FileHash $rqbit -Algorithm SHA256).Hash.ToLowerInvariant() -ne $rqbitSha) {
    Invoke-WebRequest 'https://github.com/ikatson/rqbit/releases/download/v9.1.0/rqbit.exe' -OutFile $rqbit
    if ((Get-FileHash $rqbit -Algorithm SHA256).Hash.ToLowerInvariant() -ne $rqbitSha) {
        Remove-Item $rqbit
        throw 'Checksum mismatch for rqbit.exe'
    }
}
"rqbit.exe (9.1.0) -> $rqbitDir"

& (Join-Path $PSScriptRoot 'build-archive.ps1')
