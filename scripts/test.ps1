# Builds and runs the unit tests (tests\*Test.cpp, Qt Test), after build.ps1 has configured the build.
#   .\scripts\test.ps1
. (Join-Path $PSScriptRoot 'env.ps1')
$ErrorActionPreference = 'Continue'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build\release'
$tests = Get-ChildItem "$root\tests\*Test.cpp" | ForEach-Object { $_.BaseName }
cmake --build $build --target $tests
if ($LASTEXITCODE -ne 0) { throw 'test build failed' }
$failed = 0
foreach ($test in $tests) {
    # Written to a file and shown: QtTest's console output doesn't always reach PowerShell.
    $log = Join-Path $build "$test.txt"
    & (Join-Path $build "$test.exe") -o "$log,txt"
    if ($LASTEXITCODE -ne 0) { $failed++ }
    Get-Content $log | Where-Object { $_ -notmatch '^(PASS|Config|\*{9})' }
}
if ($failed) { "$failed test program(s) failed"; exit 1 }
"All tests passed"
