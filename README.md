# <img src="assets/logo.svg" width="40" height="40" alt=""> Light Control Room

[![Windows CI](https://github.com/QuicqDev/light-room/actions/workflows/windows.yml/badge.svg?branch=main)](https://github.com/QuicqDev/light-room/actions/workflows/windows.yml)
[![Latest release](https://img.shields.io/github/v/release/QuicqDev/light-room?label=version)](https://github.com/QuicqDev/light-room/releases/latest)
· [Download for Windows x64](https://github.com/QuicqDev/light-room/releases/latest)

Set lighting on a Gigabyte GPU, motherboard headers and two Corsair RAM sticks from a small native Windows app. Pick colors independently, apply a scene across devices, or turn just the RAM off. OpenRGB runs briefly for each operation. The app stays available in the Windows notification area without polling the hardware or rendering effects in the background.

## Check compatibility first

This is a hardware-specific build. The detector list and OpenRGB executable are pinned to the following setup.

| Device | Supported target | Control |
| --- | --- | --- |
| GPU | Gigabyte GeForce RTX 4070 Ti SUPER AERO OC | Direct color and onboard effects |
| Motherboard | Gigabyte Z790 UD AX | Lighting headers together |
| Memory | Two Corsair Dominator Platinum RGB DDR5 modules (CMT) | 24 individual LED colors and hardware effects |

Fan speeds and NZXT lighting stay with their existing controllers. The app cannot count fans attached to a header.

## Install

1. Download **LightControlRoom.msi** for a machine-wide installation with a Start menu shortcut, or **LightControlRoom.exe** to run directly. Check the release notes for signing status. Compare the download with **SHA256SUMS.txt** using PowerShell, for example `Get-FileHash .\LightControlRoom.msi`.
2. Install the matching [OpenRGB](https://openrgb.org/releases.html) Windows x64 distribution with its DLLs and modules in `C:\Program Files\OpenRGB`. The app checks the system Program Files directory first and falls back to `F:\Programs\openrgb`. Neither download bundles OpenRGB or drivers.
3. For RAM control, install [PawnIO](https://pawnio.eu/) and approve the Windows administrator prompt when applying a memory change. **Restart as admin** also allows an elevated scan and repeated edits.
4. Exit SignalRGB, OpenRGB, RGB Fusion and iCUE before using the app. NZXT CAM can stay open. Click **Scan devices** to check detection.

The required OpenRGB version is **1.1 build 8e16de2**. Check the executable itself with `Get-FileHash "$env:ProgramFiles\OpenRGB\OpenRGB.exe"`. Other builds will be rejected even if their version labels match.

```text
E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E
```

## Set the lights

- **Turn off just the RAM** by selecting only **Memory**, choosing **Off**, then clicking **Apply**. This clears any animated mode and sends black to both modules individually in Direct mode. Both sticks were visually confirmed off on the target machine.
- **Use a scene** by selecting the device cards you want and choosing Glacier, Sunset, Aurora, Rainbow or Lights off. The ring, hex field, presets and sliders edit all selected devices. The ring shows the first selection and the dots show individual colors.
- **Mix colors** by editing one group at a time, then selecting the desired groups together before applying. For two-color RAM effects, choose the secondary shade, click **Set second color**, then pick the primary shade. Rainbow effects supply their own colors. Flashing effects can produce rapid flashes.
- **Apply** keeps the window open. **Apply and exit** closes after success. A successful apply merges selected devices into the saved scene. To exclude a group from future restores, deselect it and choose **Scenes > Restore only selected devices**.

## Customize the RAM

Open the menu under **Memory** and choose **Custom LEDs**. Set a separate static color for each of the 12 LEDs on each stick, or use **Fill**, **Copy**, **Mirror** or **Static spectrum**. Click **Use preview** and then **Apply**. Reopen **Edit 24 LEDs** to revise the layout. The numbers follow OpenRGB device and LED order, which can differ from physical left and right.

For motion, try **Ocean** (blue and teal Color Wave), **Embers** (warm Color Pulse), Rain, Visor or Sequential. The pinned [Corsair driver](https://gitlab.com/CalcProgrammer1/OpenRGB/-/blob/8e16de2/Controllers/CorsairDRAMController/RGBController_CorsairDRAM.cpp) does not expose iCUE Water or Stack animations. The custom LED editor sends a still pattern using Direct mode.

## Taskbar, tray and startup

The taskbar shows the bulb icon while the window is visible. Closing or minimizing the standard window hides it in the notification area. Look under **Show hidden icons** if Windows puts it in the overflow. Click the bulb to reopen, or right-click and choose **Exit** to quit. **Apply and exit** also quits after a successful apply. Elevated windows exit on close.


Enable **Sign-in + wake** to start the tray at sign-in and restore your saved scene after sign-in or resume. Windows runs a per-user startup entry and a Task Scheduler task triggered by Power-Troubleshooter event 1. Recovery waits five seconds and retries failed groups once after three seconds. RAM requires administrator approval each time. Direct colors can reset after power loss.

Open the app to see the last sign-in and wake command results. A successful result means the commands completed. Check the LEDs separately. **Disable recovery and exit the tray before moving or uninstalling the app** so the startup entry and wake task are removed. Preferences remain under `HKCU\Software\LightControlRoom`.

## Build and test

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

## Package and release

Run `pwsh -File .\packaging\build.ps1 -Version 0.2.0` to compile, self-test, download checksum-pinned WiX 3.14.1 and produce the EXE, MSI and checksums in `dist\`.

[Windows CI](.github/workflows/windows.yml) builds and tests every push to `main`, including every merge. It also runs on pull requests and manual dispatches. CI extracts the MSI and checks that the installed executable matches the standalone EXE byte for byte.

To publish a release, push a version tag such as `v0.2.1` on the intended commit. Use three numeric components within Windows Installer version limits. The tag triggers a fresh build and tests. The release job verifies the checksums and publishes the EXE, MSI and checksums to GitHub Releases.

### Publisher signing

Tag builds support [Microsoft Artifact Signing](https://github.com/Azure/artifact-signing-action) using Azure OIDC. The release workflow signs the tested EXE before WiX packages it, then signs the MSI. When enabled, either an invalid signature or a missing timestamp blocks publication. Pull requests and branch builds produce unsigned test artifacts.

1. Set up a validated **Public Trust** certificate profile. Grant the Azure identity the Artifact Signing Certificate Profile Signer role scoped to that profile.
2. Configure GitHub OIDC federation for the release tag on this repository, for example `repo:QuicqDev/light-room:ref:refs/tags/v0.2.0`. Restrict the identity to authorized release tags. Do not grant access to pull request subjects.
3. Define the GitHub Actions repository variables `AZURE_CLIENT_ID`, `AZURE_TENANT_ID`, `AZURE_SUBSCRIPTION_ID`, `SIGNING_ENDPOINT`, `SIGNING_ACCOUNT` and `SIGNING_PROFILE`. Set `WINDOWS_SIGNING` to `enabled` once the identity is ready. Without this opt-in, release notes mark downloads unsigned.

Windows checks publisher trust and [SmartScreen reputation](https://learn.microsoft.com/windows/apps/package-and-deploy/smartscreen-reputation) separately. Even a valid signature can leave a reputation prompt on a new download. RAM access still requires administrator approval.
