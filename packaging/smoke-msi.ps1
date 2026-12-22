# Only the app MSI on a disposable runner. The PawnIO installer is never invoked.
$ErrorActionPreference = 'Stop'
if ($env:GITHUB_ACTIONS -ne 'true' -or $env:RUNNER_ENVIRONMENT -ne 'github-hosted' -or
    $env:RUNNER_OS -ne 'Windows' -or $env:GITHUB_EVENT_NAME -ne 'push') {
    throw 'This installation test requires a GitHub-hosted Windows push job.'
}
$msi = (Resolve-Path "$PSScriptRoot\..\dist\LightControlRoom.msi").Path
$install = Join-Path $env:ProgramFiles 'Light Control Room'
if (Test-Path -LiteralPath $install) { throw 'Expected a clean runner' }

function Invoke-MsiCheck([string]$Operation) {
    $log = Join-Path $env:RUNNER_TEMP "lcr-msi-$Operation.log"
    $argsLine = "/$Operation `"$msi`" /qn /norestart /L*v `"$log`""
    $p = Start-Process -FilePath "$env:SystemRoot\System32\msiexec.exe" -ArgumentList $argsLine -WindowStyle Hidden -PassThru -Wait
    if ($p.ExitCode -ne 0) {
        Select-String -LiteralPath $log -Pattern 'Return value 3|WixQuietExec|error 1722' -Context 4,1 |
            Select-Object -Last 20 | Out-String | Write-Host
        throw "MSI /$Operation returned $($p.ExitCode)"
    }
}

Invoke-MsiCheck i
try {
    $app = Join-Path $install 'LightControlRoom.exe'
    if ((Get-FileHash -LiteralPath $app).Hash -ne (Get-FileHash "$PSScriptRoot\..\dist\LightControlRoom.exe").Hash) {
        throw 'Installed EXE does not match the checked build'
    }
    $backend = Join-Path $install 'OpenRGB\OpenRGB.exe'
    if ((Get-FileHash -LiteralPath $backend).Hash -ne 'E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E') {
        throw 'MSI did not provision the supported OpenRGB runtime'
    }
    $test = Start-Process $app -ArgumentList /selftest -Wait -PassThru -WindowStyle Hidden
    if ($test.ExitCode) { throw "Installed self-test failed with $($test.ExitCode)" }
    Write-Host 'Clean install, backend provisioning and installed self-test passed.'
} finally {
    Invoke-MsiCheck x
}
if ((Test-Path -LiteralPath $app) -or (Test-Path -LiteralPath $backend)) { throw 'Uninstall left installed executables' }
Write-Host 'Uninstall passed.'
