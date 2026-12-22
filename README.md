<p align="center">
  <img src="assets/logo.svg" width="84" height="84" alt="">
</p>
<h1 align="center">Light Control Room</h1>
<p align="center">Control your GPU, case lighting and 24 RAM LEDs from the Windows tray.</p>
<p align="center">
  <a href="https://github.com/QuicqDev/light-room/releases/latest"><img alt="Download for Windows x64" src="https://img.shields.io/badge/Download-Windows%20x64-087F73?style=flat-square&amp;logo=github&amp;logoColor=white"></a>
  <a href="https://github.com/QuicqDev/light-room/actions/workflows/windows.yml"><img alt="Windows CI" src="https://img.shields.io/github/actions/workflow/status/QuicqDev/light-room/windows.yml?branch=main&amp;style=flat-square&amp;label=Windows%20CI"></a>
  <a href="https://github.com/QuicqDev/light-room/releases/latest"><img alt="Latest version" src="https://img.shields.io/github/v/release/QuicqDev/light-room?style=flat-square&amp;label=version&amp;color=5865D8"></a>
</p>

> [!IMPORTANT]
> **Lighting requires OpenRGB 1.1 build `8e16de2`.** The app opens without it, but scanning and applying colors won’t work. RAM control also requires PawnIO. Both are separate downloads.

## Supported hardware

| Device | What you can control |
| --- | --- |
| Gigabyte GeForce RTX 4070 Ti SUPER AERO OC | GPU color and onboard effects |
| Gigabyte Z790 UD AX | Motherboard lighting headers as one group |
| Two Corsair Dominator Platinum RGB DDR5 modules (CMT) | 12 LEDs per stick and onboard effects |

This build targets these specific controllers. Fan speeds and NZXT lighting stay with their existing software.

## Quick start

1. **[Download the latest release](https://github.com/QuicqDev/light-room/releases/latest).** Choose the **MSI** for a Start menu shortcut or the **EXE** to run directly.
2. **Set up [OpenRGB](https://openrgb.org/releases.html).** Place the matching Windows x64 distribution, including its DLLs and modules, in `C:\Program Files\OpenRGB`. For RAM, install [PawnIO](https://pawnio.eu/) too.
3. **Scan devices.** Exit OpenRGB, SignalRGB, RGB Fusion and iCUE first. NZXT CAM can stay open. Use **Restart as admin** to detect RAM.
4. **Pick a scene.** Select the device cards you want, choose **Glacier**, **Sunset**, **Aurora**, **Rainbow** or **Lights off**, then click **Apply**.

<details>
<summary>Verify downloads and troubleshoot OpenRGB detection</summary>

Check the release notes for signing status. Compare the first hash below with `SHA256SUMS.txt` from the release. The second checks OpenRGB itself.

```powershell
Get-FileHash .\LightControlRoom.msi
Get-FileHash "$env:ProgramFiles\OpenRGB\OpenRGB.exe"
```

The app checks Program Files first, then `F:\Programs\openrgb`. It rejects other OpenRGB builds even if their version labels match. The expected SHA-256 is

```text
E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E
```

OpenRGB runs briefly for each operation. Keep its own interface closed so both apps don’t try to control the same devices.

</details>

## Make it yours

**Turn off just the RAM**<br>
Select only **Memory** → **Off** → **Apply**. This switches both sticks to static black and leaves the other devices alone.

**Paint individual LEDs**<br>
Choose **Memory → Custom LEDs**. Set each color individually or use **Fill**, **Copy**, **Mirror** or **Static spectrum**. Choose **Use preview → Apply**. Reopen **Edit 24 LEDs** to make changes. LED numbering follows OpenRGB order, which may differ from physical left and right.

**Add motion**<br>
Try **Ocean** for a blue and teal wave or **Embers** for a warm pulse. For two-color effects, pick the secondary shade, click **Set second color**, then pick the primary shade. The custom LED editor creates static patterns. The [Corsair controller](https://gitlab.com/CalcProgrammer1/OpenRGB/-/blob/8e16de2/Controllers/CorsairDRAMController/RGBController_CorsairDRAM.cpp) doesn’t expose Water or Stack. Flashing effects can produce rapid flashes.

**Mix device colors**<br>
The ring, hex field and sliders edit all selected devices. Edit one group at a time, then select the groups together and click **Apply**. The ring shows the first selection and the dots show individual colors.

## Tray and startup

Close or minimize the window to keep the bulb in the Windows notification area. Check **Show hidden icons** if needed. Click the bulb to reopen or right-click → **Exit** to quit. **Apply and exit** quits after a successful apply. Elevated windows exit on close.

Enable **Sign-in + wake** to start the tray at sign-in and restore saved lighting after login or resume. Windows asks for administrator approval each time RAM is restored. The idle tray doesn’t poll the hardware.

<details>
<summary>Saved scenes, recovery and uninstalling</summary>

A successful apply merges the selected groups into the saved scene. To exclude a group, deselect it and choose **Scenes → Restore only selected devices**.

Recovery uses a per-user Run entry and a scheduled task for Power-Troubleshooter event 1. It waits five seconds and retries failed groups once after three seconds. The app shows the last command results. Check the LEDs separately, especially after power loss.

**Disable recovery and exit the tray before moving or uninstalling the app.** This removes the startup entry and wake task. Preferences remain under `HKCU\Software\LightControlRoom`.

</details>

## Development

<details>
<summary>Build, test and use the command line</summary>

Install Visual Studio 2019 or 2022 Build Tools with Desktop development with C++ and the Windows SDK. From PowerShell in the repository root, run

```powershell
.\build.cmd
(Start-Process .\LightControlRoom.exe -ArgumentList /selftest -Wait -PassThru).ExitCode
```

The self-test returns zero on success. It exercises the hidden UI, detector configuration, command generation and simulated writes without requiring hardware or OpenRGB. Use `/scan` for real detection without changing colors.

| Argument | Behavior |
| --- | --- |
| `/scan` | Returns a bitmask of detected devices. GPU = 1, board = 2, both DIMMs = 4. |
| `/enable`, `/disable` | Register or remove sign-in and wake recovery. |
| `/startup-status` | Returns zero if the Run entry matches this executable. |
| `/restore`, `/wake` | Apply the saved scene and update the corresponding result. Failures use the device bits above or 16 for a general error. |

</details>

<details>
<summary>Package, release and sign Windows builds</summary>


Run `pwsh -File .\packaging\build.ps1 -Version 0.2.0` to compile, self-test, download checksum-pinned WiX 3.14.1 and produce the EXE, MSI and checksums in `dist\`.

[Windows CI](.github/workflows/windows.yml) builds and tests every push to `main`, including every merge. It also runs on pull requests and manual dispatches. CI extracts the MSI and checks that the installed executable matches the standalone EXE byte for byte.

To publish a release, push a version tag such as `v0.2.1` on the intended commit. Use three numeric components within Windows Installer version limits. The tag triggers a fresh build and tests. The release job verifies the checksums and publishes the EXE, MSI and checksums to GitHub Releases.

### Publisher signing

Tag builds support [Microsoft Artifact Signing](https://github.com/Azure/artifact-signing-action) using Azure OIDC. The release workflow signs the tested EXE before WiX packages it, then signs the MSI. When enabled, either an invalid signature or a missing timestamp blocks publication. Pull requests and branch builds produce unsigned test artifacts.

1. Set up a validated **Public Trust** certificate profile. Grant the Azure identity the Artifact Signing Certificate Profile Signer role scoped to that profile.
2. Configure GitHub OIDC federation for the release tag on this repository, for example `repo:QuicqDev/light-room:ref:refs/tags/v0.2.0`. Restrict the identity to authorized release tags. Do not grant access to pull request subjects.
3. Define the GitHub Actions repository variables `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`, `SIGNING_ENDPOINT`, `SIGNING_ACCOUNT` and `SIGNING_PROFILE`. Set `WINDOWS_SIGNING` to `enabled` once the identity is ready. Without this opt-in, release notes mark downloads unsigned.

Windows checks publisher trust and [SmartScreen reputation](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation) separately. Even a valid signature can leave a reputation prompt on a new download. RAM access still requires administrator approval.

</details>
