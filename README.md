# Light Control Room

[![Windows build](https://github.com/QuicqDev/light-room/actions/workflows/windows.yml/badge.svg)](https://github.com/QuicqDev/light-room/actions/workflows/windows.yml) · [Download for Windows x64](https://github.com/QuicqDev/light-room/releases/latest)

Set lighting on a Gigabyte GPU, motherboard headers and two Corsair RAM sticks from a small native Windows app. Pick colors independently, apply a scene across devices, or turn just the RAM off. OpenRGB runs briefly for each operation. The app exits after automatic restores, so there is no tray icon or background renderer.

## Check compatibility first

This is a hardware-specific build. The detector list and OpenRGB executable are pinned to the following setup.

| Device | Supported target | Control |
| --- | --- | --- |
| GPU | Gigabyte GeForce RTX 4070 Ti SUPER AERO OC | Direct color and onboard effects |
| Motherboard | Gigabyte Z790 UD AX | Lighting headers together |
| Memory | Two Corsair Dominator Platinum RGB DDR5 modules (CMT) | Direct color and hardware effects |

Fan speeds and NZXT lighting stay with their existing controllers. The app cannot count fans attached to a header.

## Install

1. Download **LightControlRoom.msi** for a machine-wide installation with a Start menu shortcut, or **LightControlRoom.exe** to run directly. Both are unsigned. Compare the download with **SHA256SUMS.txt** using PowerShell, for example `Get-FileHash .\LightControlRoom.msi`.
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

## Sign-in and wake

Enable **Sign-in + wake** to restore your saved scene after sign-in or resume. Windows runs a per-user startup entry and a Task Scheduler task triggered by Power-Troubleshooter event 1. Recovery waits five seconds and retries failed groups once after three seconds. RAM requires administrator approval each time. Direct colors can reset after power loss.

Open the app to see the last sign-in and wake command results. A successful result means the commands completed. Check the LEDs separately. **Disable recovery before moving or uninstalling the app** so the startup entry and wake task are removed. Preferences remain under `HKCU\Software\LightControlRoom`.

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

Run `pwsh -File .\packaging\build.ps1 -Version 0.1.0` to compile, self-test, download checksum-pinned WiX 3.14.1 and produce the EXE, MSI and checksums in `dist\`.

[Windows CI](.github/workflows/windows.yml) builds and tests pull requests, pushes to main and manual runs. It extracts the MSI and checks that the installed executable matches the standalone EXE byte for byte. To publish a release, push a new tag such as `v0.1.1` on the intended commit. Use three numeric components within Windows Installer version limits. The release job verifies the checksums and publishes the same artifacts to GitHub Releases.
