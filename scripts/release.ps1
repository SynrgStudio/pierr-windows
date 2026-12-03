# Builds the installer and publishes it as a GitHub release of SynrgStudio/pierr-android (tag
# windows-v<version>), where the in-app updater looks for Pierr-<version>.msi. The release is never
# marked "latest": the Android app's updater and the page's download button read the latest release.
# Also tags this repo v<version>.
#   .\scripts\release.ps1 -NotesFile notes.md     # or -Notes "What changed"; -Draft to review first
param([string]$Notes, [string]$NotesFile, [switch]$Draft)
$root = Split-Path -Parent $PSScriptRoot
Set-Location $root
$ErrorActionPreference = 'Continue'

$version = (Select-String -Path "$root\CMakeLists.txt" -Pattern 'project\(Pierr VERSION ([\d.]+)').Matches[0].Groups[1].Value
if (-not $version) { throw 'Version not found in CMakeLists.txt.' }
$tag = "windows-v$version"
if (git status --porcelain) { throw 'There are uncommitted changes: commit before publishing.' }
gh release view $tag -R SynrgStudio/pierr-android *> $null
if ($LASTEXITCODE -eq 0) { throw "Release ${tag} already exists: bump the version first." }

& (Join-Path $PSScriptRoot 'package.ps1')
if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw 'Packaging failed.' }
$msi = Join-Path $root "dist\Pierr-$version.msi"
if (-not (Test-Path $msi)) { throw "$msi was not built." }
$sha = (Get-FileHash $msi -Algorithm SHA256).Hash.ToLower()

$body = if ($NotesFile) { Get-Content $NotesFile -Raw -Encoding UTF8 } elseif ($Notes) { $Notes } else { "Pierr for Windows $version" }
$body += "`n`n---`nWindows 10 or 11, 64-bit. Installs for your user, no admin prompt. The installer isn't signed, so SmartScreen may ask before it runs.`n`nSource: https://github.com/SynrgStudio/pierr-windows`n`nSHA-256: ``$sha``"
$notesPath = Join-Path $env:TEMP "pierr-windows-release-$version.md"
[IO.File]::WriteAllText($notesPath, $body, (New-Object Text.UTF8Encoding $false))

git tag -a "v$version" -m "Pierr for Windows $version"
git push origin "v$version" 2>&1 | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Could not push tag v$version." }
$ghArgs = @('release', 'create', $tag, $msi, '-R', 'SynrgStudio/pierr-android', '--target', 'main', '--latest=false',
    '--title', "Pierr for Windows $version", '--notes-file', $notesPath)
if ($Draft) { $ghArgs += '--draft' }
& gh @ghArgs
if ($LASTEXITCODE -ne 0) { throw 'Could not create the release.' }
Remove-Item $notesPath
