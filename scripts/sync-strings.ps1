# Copies the interface text from the Android app (its res/ is the one source, in English, Spanish
# and Portuguese) into strings/. Run it when the Android text changes; strings/ is committed.
#   .\scripts\sync-strings.ps1 [-Android ..\harbor-android]
param([string]$Android = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'harbor-android'))
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$target = Join-Path $root 'strings'

# Pierr for Windows' own text: these files stay as they are.
$own = 'strings_reader.xml', 'strings_desktop.xml'
# Android text written for the phone: the desktop has its own (in strings_desktop.xml).
$desktopOwn = '<string name="(settings_stremio_subtitle|settings_password_note|settings_backup_failed|stats_time|continue_empty_text|settings_handoff_note|stats_note|streams_download_offline|devices_this_one|settings_receive_downloads_hint)">'
# Android escapes ' " @ ? with a backslash.
$escape = '\\([''"@?])'

foreach ($folder in 'values', 'values-es', 'values-pt') {
    # Read first: nothing is removed when the Android checkout is missing.
    $files = @(Get-ChildItem (Join-Path $Android "app\src\main\res\$folder") -Filter 'strings_*.xml')
    if (-not $files) { throw "No strings in $Android\app\src\main\res\$folder" }
    $out = Join-Path $target $folder
    if (Test-Path $out) { Get-ChildItem $out -Filter 'strings_*.xml' | Where-Object Name -notin $own | Remove-Item -Force }
    New-Item -ItemType Directory -Force $out | Out-Null
    foreach ($file in $files) {
        $lines = Get-Content $file.FullName -Encoding utf8 |
            Where-Object { $_ -notmatch $desktopOwn } |
            ForEach-Object { $_ -replace $escape, '$1' }
        [IO.File]::WriteAllLines((Join-Path $out $file.Name), [string[]]$lines, [Text.UTF8Encoding]::new($false))
    }
    "$folder : $($files.Count) files"
}
