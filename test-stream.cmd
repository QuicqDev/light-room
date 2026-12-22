@echo off
setlocal
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
cd /d "%~dp0"
for /f "usebackq tokens=*" %%i in (`vswhere.exe -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build\stream-test mkdir build\stream-test
pushd build\stream-test || exit /b 1
cl /nologo /EHsc /std:c++17 /O1 /MT /W4 /DUNICODE /D_UNICODE ..\..\stream_test.cpp || exit /b 1
.\stream_test.exe || exit /b 1
cl /nologo /EHsc /std:c++17 /O1 /MT /W4 /DUNICODE /D_UNICODE ..\..\preview_test.cpp user32.lib gdi32.lib || exit /b 1
.\preview_test.exe
set "RESULT=%errorlevel%"
popd
exit /b %RESULT%
