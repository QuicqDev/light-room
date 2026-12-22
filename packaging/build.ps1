param([string]$Version = '0.0.0',
      [ValidateSet('All','Compile','Package','Checksums')][string]$Stage = 'All')
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
if ($Version -notmatch '^(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,2})\.(0|[1-9][0-9]{0,4})$' -or
    [version]$Version -gt [version]'255.255.65535' -or ([version]$Version).Minor -gt 255 -or ([version]$Version).Build -gt 65535) {
    throw 'Use an MSI version in the range 0.0.0 through 255.255.65535'
}
New-Item -ItemType Directory -Force build,dist | Out-Null
if ($Stage -in 'All','Compile') {
    & .\build.cmd $Version
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    Copy-Item LightControlRoom.exe dist -Force
    $test = Start-Process .\dist\LightControlRoom.exe -ArgumentList /selftest -Wait -PassThru -WindowStyle Hidden
    if ($test.ExitCode -ne 0) { throw "Self-test failed with code $($test.ExitCode)" }
}
if ($Stage -in 'All','Package') {
    if (!(Test-Path build\wix.zip)) {
        Invoke-WebRequest https://github.com/wixtoolset/wix3/releases/download/wix3141rtm/wix314-binaries.zip -OutFile build\wix.zip
    }
    if ((Get-FileHash build\wix.zip).Hash -ne '6AC824E1642D6F7277D0ED7EA09411A508F6116BA6FAE0AA5F2C7DAA2FF43D31') {
        throw 'Unexpected WiX download checksum'
    }
    Expand-Archive build\wix.zip build\wix -Force
    & .\build\wix\candle.exe -nologo "-dVersion=$Version" -out build\Product.wixobj packaging\Product.wxs
    if ($LASTEXITCODE) { throw 'WiX compile failed' }
    & .\build\wix\light.exe -nologo -spdb -out dist\LightControlRoom.msi build\Product.wixobj
    if ($LASTEXITCODE) { throw 'MSI link failed' }
}
if ($Stage -in 'All','Checksums') {
    Get-FileHash dist\LightControlRoom.exe,dist\LightControlRoom.msi | ForEach-Object {
        "$($_.Hash.ToLowerInvariant())  $(Split-Path $_.Path -Leaf)"
    } | Set-Content dist\SHA256SUMS.txt -Encoding ascii
}
