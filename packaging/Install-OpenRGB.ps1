# Download only from upstream. No backend or driver is executed here.
param([string]$SharedRoot, [switch]$Remove, [string]$Owner = 'portable')
$ErrorActionPreference = 'Stop'
$destination = [IO.Path]::Combine($PSScriptRoot, 'OpenRGB')
$marker = [IO.Path]::Combine($destination, '.light-control-room')
$url = 'https://codeberg.org/OpenRGB/OpenRGB/releases/download/release_1.1/OpenRGB_1.1_Windows_64_8e16de2.zip'
$archiveHash = '63291726C6FC84EB479EF2EE752E97E1187F6CE9C49FD27EEE40DED588A8172A'
# Relative paths and SHA-256 from that archive. Never take deletion paths from disk.
$files = @{
    'dxcompiler.dll' = '6EC587D1952778A41A5A90647B39D0C86958E7DABF87FA1CF2B14408BFE1E8DE'
    'dxil.dll' = 'A0CFAF3E930894E9B5D48EFCACAED6ACE5C645BAD3C4E99B4A23C9831A078120'
    'hidapi-hotplug.dll' = '263A662B014A7082871BB3E46F4D3C4790D7ED253768DCD585264FD598892DFB'
    'LedsValve.bin' = '1C1809281AE6F3E3C5B362F1536C0E6706013E6E33BFBA66CAD74636E61436D6'
    'libusb-1.0.dll' = 'A8C91F0FF68FB7802A9F4416728F0EEB4D99AF4CEAA4EF7DFE9374E76E375018'
    'LpcIO.bin' = 'B3896A1CAB0D808FCA31FE2EBCAE045D59DAC690DA87B17C858BB8DA357EB45E'
    'OpenRGB.exe' = 'E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E'
    'PawnIOLib.dll' = 'C6E7C2F54643EF9CB51B9A3EC7B0EFC9E204803C206F33014E39F281546EA9B4'
    'Qt6Core.dll' = '8632F4A9F57355680F1B0DE5013EB4657B1038B0CEDC7C0534DB827F73162014'
    'Qt6Core5Compat.dll' = '0D949A077144CFE2FECD4A030A3A6FBF0D651501E1B39BBDAAA11F56C74C25A2'
    'Qt6Gui.dll' = '1C6AB7A785ADE7A8964F67CCE21E6099B1209301498726019189EA0023E6F24C'
    'Qt6OpenGL.dll' = 'BFB1BE764C0E9D75682319B14D8BA0493D89A52D1680E1CC914525EA1AD944FB'
    'Qt6Widgets.dll' = 'BAF97DFDB7FE72A14E1675F37B21CC8634C7EC26CC9082F4883AA7492292A1DB'
    'SmbusI801.bin' = 'A0F7D066E7EFDA28C0E754C1F52DBD8DC280D388BA8575B514A80CB67490530C'
    'SmbusIntelSkylakeIMC.bin' = '2E2D6C1E541FDFE598AA8DF4D334E11C491C8A84F23E8256DD18119DD420DBD2'
    'SmbusNCT6793.bin' = 'DB068C6A87C0066EBFB7F691D88422FEE8AF350898E7A7F0DB100FD6632BAB17'
    'SmbusPIIX4.bin' = '91F9B4B1C39E3D399CE48477A89D8F6BD3E58A2241064A4DAEC3A1513DFF56E5'
    'imageformats\qgif.dll' = '9CB2A7645576E72DB54F957E9431B6145DAF55BB83F4879CC01F864D4AF96621'
    'imageformats\qico.dll' = '41038802DAF3A01D4701F88E2C7730C41A9E7E63FA8C985E2EF4A9A9370B2D6E'
    'imageformats\qjpeg.dll' = 'C6D100F40B051A1750CDA26C46B66694B8854EAE01DE45A0D4510B779B5EA88D'
    'platforms\qwindows.dll' = 'D858A41E1617052F113442EA755696BC6DBE8030E64266E3FF3DC27FDDEA6BEF'
    'styles\qmodernwindowsstyle.dll' = '518118BBE1EBA484B431A5EFF1A212A1FFE8B92305DB18A3476A6A6217A78C9F'
}

function Test-RegularPath([string]$Path) {
    return (Test-Path -LiteralPath $Path) -and
        !([IO.File]::GetAttributes($Path) -band [IO.FileAttributes]::ReparsePoint)
}

function Test-BackendFile([string]$Root, [string]$Relative) {
    $path = [IO.Path]::Combine($Root, $Relative)
    return (Test-RegularPath ([IO.Path]::GetDirectoryName($path))) -and
        (Test-RegularPath $path) -and (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -eq $files[$Relative]
}

if ($Remove) {
    if (!(Test-RegularPath $destination) -or !(Test-RegularPath $marker) -or
        [IO.File]::ReadAllText($marker) -ne $Owner) { return }
    foreach ($file in $files.Keys) {
        if (Test-BackendFile $destination $file) {
            [IO.File]::Delete([IO.Path]::Combine($destination, $file))
        }
    }
    [IO.File]::Delete($marker)
    foreach ($name in 'imageformats','platforms','styles','') {
        $dir = [IO.Path]::Combine($destination, $name)
        if ((Test-RegularPath $dir) -and ![IO.Directory]::GetFileSystemEntries($dir).Length) {
            [IO.Directory]::Delete($dir)
        }
    }
    return
}

if (Test-Path -LiteralPath $destination) {
    if (!(Test-RegularPath $destination)) { throw 'OpenRGB cannot be a link.' }
    foreach ($file in $files.Keys) {
        if (!(Test-BackendFile $destination $file)) {
            throw "Unexpected or missing $file. Move the existing OpenRGB folder aside and retry."
        }
    }
    Write-Output 'Verified existing OpenRGB 1.1.'
    return
}

# MSI only. Never mark, modify or remove a shared installation.
if ($SharedRoot -and (Test-RegularPath $SharedRoot)) {
    $compatible = $true
    foreach ($file in $files.Keys) {
        if (!(Test-BackendFile $SharedRoot $file)) { $compatible = $false; break }
    }
    if ($compatible) {
        Write-Output 'Verified shared OpenRGB 1.1.'
        return
    }
}

# Stage on the same volume under the destination parent. Publish only after verification.
$stage = [IO.Path]::Combine($PSScriptRoot, [IO.Path]::GetRandomFileName())
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $zip = [IO.Path]::Combine($stage, 'download.zip')
    Write-Output 'Downloading OpenRGB 1.1 Windows x64 from Codeberg (22 MB)...'
    [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12
    $ProgressPreference = 'SilentlyContinue'
    Invoke-WebRequest -UseBasicParsing -Uri $url -OutFile $zip -TimeoutSec 120
    if ((Get-FileHash -LiteralPath $zip -Algorithm SHA256).Hash -ne $archiveHash) {
        throw 'Unexpected OpenRGB archive SHA-256. Nothing was installed.'
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    [IO.Compression.ZipFile]::ExtractToDirectory($zip, $stage)
    $payload = [IO.Path]::Combine($stage, 'OpenRGB Windows 64-bit')
    if ([IO.Directory]::GetFiles($payload, '*', 'AllDirectories').Length -ne $files.Count) {
        throw 'Unexpected OpenRGB archive contents.'
    }
    foreach ($file in $files.Keys) {
        if (!(Test-BackendFile $payload $file)) { throw "Verification failed for $file" }
    }
    [IO.File]::WriteAllText([IO.Path]::Combine($payload, '.light-control-room'), $Owner)
    [IO.Directory]::Move($payload, $destination)
} finally {
    [IO.Directory]::Delete($stage, $true)
}
