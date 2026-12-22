# Build an offline copy for your own machine. Public release jobs never run this.
[CmdletBinding()]
param()
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$dist = Join-Path $root 'dist'
$source = Join-Path $dist 'LightControlRoom-portable.zip'
$zip = Join-Path $dist 'LightControlRoom-offline-local.zip'
$stage = Join-Path $root ("build\offline-" + [guid]::NewGuid())
if (!(Test-Path -LiteralPath $source)) { throw 'Run packaging\build.ps1 first.' }
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    Expand-Archive -LiteralPath $source -DestinationPath $stage
    $setup = Join-Path $stage 'Install-OpenRGB.ps1'
    if ((Get-FileHash $setup).Hash -ne (Get-FileHash (Join-Path $PSScriptRoot 'Install-OpenRGB.ps1')).Hash) {
        throw 'Rebuild the portable ZIP with the current setup script'
    }
    & $setup
    $backend = Join-Path $stage 'OpenRGB\OpenRGB.exe'
    if ((Get-FileHash -LiteralPath $backend).Hash -ne 'E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E') {
        throw 'Unexpected backend'
    }
    $files = @('LightControlRoom.exe','THIRD_PARTY.md','OpenRGB') | ForEach-Object { Join-Path $stage $_ }
    Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
    $check = Join-Path $stage 'check'
    Expand-Archive -LiteralPath $zip -DestinationPath $check
    foreach ($file in Get-ChildItem -LiteralPath (Join-Path $check 'OpenRGB') -File -Recurse) {
        $original = Join-Path $stage $file.FullName.Substring($check.Length + 1)
        if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $original).Hash) {
            throw "Offline archive mismatch for $($file.Name)"
        }
    }
    if ((Get-ChildItem -LiteralPath (Join-Path $check 'OpenRGB') -File -Recurse -Force).Count -lt 22 -or
        (Get-FileHash (Join-Path $check 'LightControlRoom.exe')).Hash -ne (Get-FileHash (Join-Path $dist 'LightControlRoom.exe')).Hash) {
        throw 'Offline archive is incomplete'
    }
    Get-FileHash -LiteralPath $zip
} finally {
    if ((Split-Path $stage -Parent) -eq (Join-Path $root 'build')) {
        Remove-Item -LiteralPath $stage -Recurse -Force
    }
}
