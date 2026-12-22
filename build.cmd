@echo off
setlocal
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set "APPVER=%~1"
if not defined APPVER set "APPVER=0.0.0"
rc /nologo /d "LCR_VERSION=%APPVER:.=,%,0" /d "LCR_VERSION_TEXT=\"%APPVER%\"" app.rc || exit /b 1
cl /nologo /EHsc /std:c++17 /O1 /MT /W4 /DUNICODE /D_UNICODE main.cpp app.res comctl32.lib dwmapi.lib user32.lib gdi32.lib shell32.lib comdlg32.lib bcrypt.lib advapi32.lib /link /SUBSYSTEM:WINDOWS /OUT:LightControlRoom.exe /MANIFEST:EMBED "/MANIFESTDEPENDENCY:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'"
exit /b %errorlevel%
