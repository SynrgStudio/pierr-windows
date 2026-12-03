# Copies the interface text from the Android app (its res/ is the one source, in English, Spanish
# and Portuguese) and the desktop's own text into strings/. Run it when the Android text changes;
# strings/ is committed.
#   .\scripts\sync-strings.ps1 [-Android ..\harbor-android]
param([string]$Android = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'harbor-android'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = Join-Path $root 'strings'

# Android text written for the phone: the desktop has its own (in strings_desktop.xml).
$desktopOwn = '<string name="(settings_stremio_subtitle|settings_password_note|settings_backup_failed|stats_time|continue_empty_text)">'
# Android escapes ' " @ ? with a backslash.
$escape = '\\([''"@?])'

foreach ($folder in 'values', 'values-es', 'values-pt') {
    $out = Join-Path $target $folder
    # strings_reader.xml is Pierr's own (the reader): it stays.
    if (Test-Path $out) { Get-ChildItem $out -Filter 'strings_*.xml' | Where-Object Name -ne 'strings_reader.xml' | Remove-Item -Force }
    New-Item -ItemType Directory -Force $out | Out-Null
    $files = @(Get-ChildItem (Join-Path $Android "app\src\main\res\$folder") -Filter 'strings_*.xml') +
        @(Get-Item (Join-Path $Android "desktop\src\main\composeResources\$folder\strings_desktop.xml"))
    foreach ($file in $files) {
        $lines = Get-Content $file.FullName -Encoding utf8 |
            Where-Object { $file.Name -eq 'strings_desktop.xml' -or $_ -notmatch $desktopOwn } |
            ForEach-Object { $_ -replace $escape, '$1' }
        [IO.File]::WriteAllLines((Join-Path $out $file.Name), [string[]]$lines, [Text.UTF8Encoding]::new($false))
    }
    "$folder : $($files.Count) files"
}
