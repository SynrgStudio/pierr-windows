# Builds libarchive (with zlib and liblzma) from pinned, checksum-checked sources into deps/archive,
# as static libraries: the comic reader opens CBZ, CBR (RAR 4 and 5) and CB7 with it. Nobody
# publishes Windows builds of it. fetch-deps.ps1 and build.ps1 run it when deps/archive is missing.
#   .\scripts\build-archive.ps1
# Paths go to CMake with forward slashes: libarchive's CMake reads backslashes as escapes.
. (Join-Path $PSScriptRoot 'env.ps1')
$root = Split-Path -Parent $PSScriptRoot
$prefix = (Join-Path $root 'deps\archive') -replace '\\', '/'
$work = Join-Path ([IO.Path]::GetTempPath()) 'pierr-archive'
New-Item -ItemType Directory -Force $work | Out-Null

$sources = @(
    @{ Name = 'zlib-1.3.2'; Url = 'https://github.com/madler/zlib/releases/download/v1.3.2/zlib-1.3.2.tar.gz'; Sha = 'bb329a0a2cd0274d05519d61c667c062e06990d72e125ee2dfa8de64f0119d16' },
    @{ Name = 'xz-5.8.4'; Url = 'https://github.com/tukaani-project/xz/releases/download/v5.8.4/xz-5.8.4.tar.gz'; Sha = '0014c7886930454fe8bd4228665b51af55eeae560ea135c9c4cd33f55b2591d9' },
    @{ Name = 'libarchive-3.8.11'; Url = 'https://github.com/libarchive/libarchive/releases/download/v3.8.11/libarchive-3.8.11.tar.gz'; Sha = '900fe9fc7237c2b04f090f3c3648de8fe597525771f5035016537ce2d667d12b' }
)
foreach ($s in $sources) {
    $archive = Join-Path $work "$($s.Name).tar.gz"
    if (-not (Test-Path $archive)) { Invoke-WebRequest $s.Url -OutFile $archive }
    if ((Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $s.Sha) {
        Remove-Item $archive
        throw "Checksum mismatch for $($s.Name)"
    }
    $src = Join-Path $work $s.Name
    if (Test-Path $src) { Remove-Item -Recurse -Force $src }
    tar -xzf $archive -C $work
}

function Build-Cmake([string]$name, [string[]]$options) {
    # CMake warns on stderr; only its exit code matters.
    $ErrorActionPreference = 'Continue'
    $build = Join-Path $work "$name-build"
    if (Test-Path $build) { Remove-Item -Recurse -Force $build }
    cmake -S (Join-Path $work $name) -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" `
        -DCMAKE_POLICY_DEFAULT_CMP0091=NEW -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreadedDLL @options | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Configuring $name failed" }
    cmake --build $build --target install | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Building $name failed" }
}

if (Test-Path $prefix) { Remove-Item -Recurse -Force $prefix }
Build-Cmake 'zlib-1.3.2' @('-DZLIB_BUILD_TESTING=OFF', '-DZLIB_BUILD_SHARED=OFF', '-DZLIB_BUILD_STATIC=ON')
Build-Cmake 'xz-5.8.4' @('-DBUILD_SHARED_LIBS=OFF', '-DXZ_TOOL_XZ=OFF', '-DXZ_TOOL_XZDEC=OFF', '-DXZ_TOOL_LZMADEC=OFF',
    '-DXZ_TOOL_LZMAINFO=OFF', '-DXZ_TOOL_SCRIPTS=OFF', '-DXZ_DOC=OFF', '-DXZ_NLS=OFF', '-DBUILD_TESTING=OFF')
$zlib = Get-ChildItem "$prefix/lib" -Filter 'z*.lib' | Select-Object -First 1
if (-not $zlib) { throw 'zlib did not install a library' }
Build-Cmake 'libarchive-3.8.11' @('-DBUILD_SHARED_LIBS=OFF', '-DENABLE_TEST=OFF', '-DENABLE_TAR=OFF', '-DENABLE_CPIO=OFF',
    '-DENABLE_CAT=OFF', '-DENABLE_UNZIP=OFF', '-DENABLE_OPENSSL=OFF', '-DENABLE_MBEDTLS=OFF', '-DENABLE_NETTLE=OFF',
    '-DENABLE_LIBB2=OFF', '-DENABLE_LZ4=OFF', '-DENABLE_LZO=OFF', '-DENABLE_ZSTD=OFF', '-DENABLE_BZip2=OFF',
    '-DENABLE_LIBXML2=OFF', '-DENABLE_EXPAT=OFF', '-DENABLE_WIN32_XMLLITE=OFF', '-DENABLE_PCREPOSIX=OFF',
    '-DENABLE_PCRE2POSIX=OFF', '-DENABLE_ICONV=OFF', '-DENABLE_ACL=OFF', '-DENABLE_XATTR=OFF',
    "-DZLIB_ROOT=$prefix", "-DZLIB_LIBRARY=$($zlib.FullName -replace '\\', '/')", "-DZLIB_INCLUDE_DIR=$prefix/include",
    "-DLIBLZMA_INCLUDE_DIR=$prefix/include", "-DLIBLZMA_LIBRARY=$prefix/lib/lzma.lib", '-DCMAKE_C_FLAGS=/DLZMA_API_STATIC')
Remove-Item -Recurse -Force $work
Get-ChildItem "$prefix/lib" -Filter '*.lib' | ForEach-Object { "$($_.Name) ($([math]::Round($_.Length / 1KB)) KB)" }
"libarchive 3.8.11 (zlib 1.3.2, xz 5.8.4) -> $prefix"
