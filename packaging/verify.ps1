# Inspect and extract only. Never install the MSI or run either application.
$ErrorActionPreference = 'Stop'
Set-Location "$PSScriptRoot\.."
$msi = (Resolve-Path dist\LightControlRoom.msi).Path
$installer = New-Object -ComObject WindowsInstaller.Installer
$db = $installer.OpenDatabase($msi, 0)
$view = $db.OpenView('SELECT * FROM CustomAction')
$view.Execute()
$commands = @{}
while ($row = $view.Fetch()) {
    if ($row.StringData(1) -match '^Set(Fetch|Undo|Remove)Backend$') {
        $commands[$row.StringData(1)] = $row.StringData(4)
    }
}
$runner = '"[System64Folder]WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "[#BackendScript]" -Owner [ProductCode]'
if ($commands.SetFetchBackend -ne ($runner + ' -SharedRoot "[ProgramFiles64Folder]OpenRGB"') -or $commands.SetUndoBackend -ne "$runner -Remove" -or
    $commands.SetRemoveBackend -ne "$runner -Remove") { throw 'Unexpected MSI setup command' }

$testRoot = Join-Path $PWD "build\package test $([guid]::NewGuid())"
$target = Join-Path $testRoot 'msi'
$portable = Join-Path $testRoot 'portable'
New-Item -ItemType Directory -Path $testRoot | Out-Null
try {
    # Read resources and exercise only the pure decision methods with a mock runner.
    $setup = [Reflection.Assembly]::Load([IO.File]::ReadAllBytes((Resolve-Path dist\LightControlRoom-Setup.exe)))
    foreach ($source in 'dist\LightControlRoom.msi','build\PawnIO_setup.exe') {
        $stream = $setup.GetManifestResourceStream((Split-Path $source -Leaf))
        try {
            if ((Get-FileHash -InputStream $stream).Hash -ne (Get-FileHash $source).Hash) {
                throw "Embedded resource mismatch for $source"
            }
        } finally { $stream.Dispose() }
    }
    $type = $setup.GetType('Setup', $true)
    if (!$type::HasDriver('2.2.0.0',1,3) -or !$type::HasDriver('2.1.0',1,3) -or
        $type::HasDriver('2.2.0',1,4) -or $type::HasDriver('',0,4) -or $type::HasDriver('2.2.0',0,3)) {
        throw 'PawnIO detection failed'
    }
    $calls = [Collections.Generic.List[string]]::new()
    $mock = [Func[string,string,int]]{
        param($file,$arguments)
        $calls.Add("$file $arguments")
        return 0
    }
    $expected = 'LightControlRoom.msi /passive /norestart'
    if ($type::Install($false,$mock) -ne 0 -or ($calls -join ',') -ne $expected) { throw 'Existing driver not skipped' }
    $calls.Clear()
    if ($type::Install($true,$mock) -ne 0 -or ($calls -join ',') -ne "$expected,PawnIO_setup.exe -install -silent") {
        throw 'Unexpected clean install plan'
    }
    if ($type::Install($true,[Func[string,string,int]]{ return 3010 }) -ne 3010) { throw 'Lost restart request' }
    $calls.Clear()
    try {
        $type::Install($true,[Func[string,string,int]]{ param($file,$arguments) $calls.Add($file); return 1603 })
        throw 'MSI error ignored'
    } catch {
        if ($_.Exception.Message -notmatch 'Windows Installer returned 1603' -or
            ($calls -join ',') -ne 'LightControlRoom.msi') { throw }
    }
    $process = Start-Process msiexec.exe -ArgumentList "/a `"$msi`" /qn TARGETDIR=`"$target`"" -Wait -PassThru -WindowStyle Hidden
    if ($process.ExitCode) { throw "MSI extraction failed $($process.ExitCode)" }
    Expand-Archive dist\LightControlRoom-portable.zip $portable
    foreach ($source in 'dist\LightControlRoom.exe','packaging\Install-OpenRGB.ps1','THIRD_PARTY.md','packaging\Setup-OpenRGB.cmd') {
        $name = Split-Path $source -Leaf
        $hash = (Get-FileHash $source).Hash
        if ((Get-FileHash (Join-Path $portable $name)).Hash -ne $hash) { throw "Portable ZIP mismatch for $name" }
        if ($name -eq 'Setup-OpenRGB.cmd') { continue }
        $files = @(Get-ChildItem $target -Recurse -Filter $name)
        if ($files.Count -ne 1 -or (Get-FileHash $files[0].FullName).Hash -ne $hash) { throw "MSI mismatch for $name" }
    }
    if ((Get-ChildItem $portable -Recurse -File -Force).Count -ne 4 -or
        (Get-ChildItem $target -Recurse -File -Force | Where-Object Extension -ne '.msi' | Measure-Object).Count -ne 3) {
        throw 'Unexpected files in release packages'
    }
    $script = Join-Path $portable 'Install-OpenRGB.ps1'
    $arguments = @('-NoProfile','-NonInteractive','-ExecutionPolicy','Bypass','-File',$script,'-Owner','test')
    & powershell.exe @arguments
    if ($LASTEXITCODE) { throw 'Upstream download or verification failed' }
    $backend = Join-Path $portable 'OpenRGB'
    if ((Get-FileHash "$backend\OpenRGB.exe").Hash -ne 'E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E') {
        throw 'Backend differs from the supported build'
    }
    $shared = Join-Path $testRoot 'shared OpenRGB'
    Copy-Item -LiteralPath $backend -Destination $shared -Recurse
    & powershell.exe @arguments -Remove
    if ($LASTEXITCODE -or (Test-Path $backend)) { throw 'Backend cleanup failed' }
    & powershell.exe @arguments -SharedRoot $shared
    if ($LASTEXITCODE -or (Test-Path $backend)) { throw 'Compatible shared installation not reused' }
    & powershell.exe @arguments -SharedRoot $shared -Remove
    if ($LASTEXITCODE -or !(Test-Path "$shared\OpenRGB.exe")) { throw 'Shared installation removed' }
    Set-Content "$shared\Qt6Core.dll" 'mock mismatch'
    & powershell.exe @arguments -SharedRoot $shared
    if ($LASTEXITCODE -or !(Test-Path "$backend\OpenRGB.exe") -or
        (Get-Content "$shared\Qt6Core.dll") -ne 'mock mismatch') { throw 'Shared mismatch fallback failed' }
} finally {
    if ((Split-Path $testRoot -Parent) -eq (Resolve-Path build).Path) {
        Remove-Item -LiteralPath $testRoot -Recurse -Force
    }
}
