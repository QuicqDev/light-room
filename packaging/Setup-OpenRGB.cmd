@echo off
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -NonInteractive -ExecutionPolicy Bypass -File "%~dp0Install-OpenRGB.ps1"
if errorlevel 1 (
  echo Setup failed. Check your connection and folder permissions. See THIRD_PARTY.md.
  pause
  exit /b 1
)
echo OpenRGB is ready. Start LightControlRoom.exe.
pause
