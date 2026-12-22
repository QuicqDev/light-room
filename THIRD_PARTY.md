# OpenRGB setup and third-party software

**LightControlRoom-Setup.exe** embeds the app MSI and the unmodified
[official PawnIO 2.2.0 installer](https://github.com/namazso/PawnIO.Setup/releases/tag/2.2.0).
Setup requires Windows x64, .NET Framework 4.5 or later and administrator approval.
After confirmation it installs the app first. If it finds PawnIO 2.1 or later
registered with a non-disabled kernel service, it skips driver setup.
Otherwise it runs the signed installer with `-install -silent` and keeps the
default administrator restriction. If that fails, the app remains installed.
Restart Windows if prompted. Removing the app leaves PawnIO and shared OpenRGB
in place. A registered service does not guarantee working hardware.

PawnIO Setup copyright 2026 namazso. The installer states “This installer
can be redistributed unmodified.” See the [maintainer's guidance](https://github.com/a1ive/nwinfo/issues/86).
The build checks the namazso.eu Authenticode signature and SHA-256
`1F519A22E47187F70A1379A48CA604981C4FCF694F4E65B734AAA74A9FBA3032`.
This permission covers the intact installer. Do not distribute extracted drivers.

## OpenRGB provisioning

OpenRGB, its libraries and modules come
directly from [OpenRGB's official release](https://openrgb.org/releases.html).
The MSI checks the app's OpenRGB folder first, then `%ProgramFiles%\OpenRGB`.
It reuses a copy matching all 22 file hashes. If the shared copy is missing
or incompatible, Windows Installer needs network access to Codeberg under
its service account to download a private copy. For portable use, extract the whole ZIP to
a writable folder, then run **Setup-OpenRGB.cmd** once. Windows PowerShell 5.1
is required. The script runs with a process-only execution policy and makes
no permanent policy changes. It does not start OpenRGB or install the PawnIO
driver. With the standalone MSI, ZIP or app EXE, obtain [PawnIO](https://pawnio.eu/) separately for RAM support.

If setup fails, check network access and PowerShell policy. A pre-existing
OpenRGB folder with missing or mismatched files must be moved aside first.
For offline setup, transfer the verified [upstream ZIP](https://codeberg.org/OpenRGB/OpenRGB/releases/download/release_1.1/OpenRGB_1.1_Windows_64_8e16de2.zip)
and extract its inner directory as OpenRGB beside LightControlRoom.exe in the
portable folder. Run Setup-OpenRGB.cmd to verify all 22 files without downloading.
Keep this folder private to trusted users. Remove the portable folder to uninstall.

## Provenance

- OpenRGB 1.1 Windows x64, copyright OpenRGB contributors.
  [Source](https://codeberg.org/OpenRGB/OpenRGB/src/commit/8e16de27858cf2be6af54a33ce003df74cb9fd3e)
  and [GPL version 2 license](https://codeberg.org/OpenRGB/OpenRGB/src/commit/8e16de27858cf2be6af54a33ce003df74cb9fd3e/LICENSE).
- ZIP SHA-256 `63291726C6FC84EB479EF2EE752E97E1187F6CE9C49FD27EEE40DED588A8172A`
- OpenRGB.exe SHA-256 `E26AE71162795A8ABCFB90C05C1572A00BA06CA63B886ACA57392A0138963B1E`

## Redistribution boundary

Do not repackage a
populated OpenRGB directory. The upstream ZIP has no license files. The
OpenRGB source archive includes prebuilt PawnIOLib and six module binaries.
It does not provide complete corresponding source and notices for the entire
Windows payload. Before mirroring binaries, review [GPL v2 section 3](https://www.gnu.org/licenses/old-licenses/gpl-2.0.en.html#section3)
and arrange corresponding source, build instructions and notices for the
actual builds, including applicable dependencies. A source link alone is
insufficient for this release process.

Other upstream components identified from the archive include
[Qt 6.8.3 and plugins](https://www.qt.io/licensing/open-source-lgpl-obligations),
[hidapi-hotplug 0.15.0](https://codeberg.org/OpenRGB/hidapi-hotplug/releases/tag/hidapi-hotplug-0.15.0),
[libusb 1.0.27](https://github.com/libusb/libusb/tree/v1.0.27),
PawnIOLib and its modules, and Microsoft dxcompiler.dll and dxil.dll
10.0.19041.5609. Redistribution rights for these exact Microsoft and PawnIO
binaries have not been established here. This inventory is not a license grant.
