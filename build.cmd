@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER (
  for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%i\VC\Auxiliary\Build\vcvars64.bat"
)
if not defined VSCMD_VER exit /b 1
if not exist bin mkdir bin
set "options=/nologo /std:c++20 /utf-8 /DUNICODE /D_UNICODE /D_WIN32_WINNT=0x0A00 /EHsc /W4 /O1 /MT /Gy /Gw /Zc:__cplusplus /permissive- /Fobin\"
set "libs=windowsapp.lib user32.lib advapi32.lib gdi32.lib gdiplus.lib shell32.lib ole32.lib comctl32.lib"
if "%1"=="scan" (
  cl %options% /DDIAGNOSTIC radio.cpp scan_test.cpp /Febin\scan_test.exe /link %libs% /OPT:REF /OPT:ICF
  exit /b
)
if "%1"=="test" (
  cl %options% tests.cpp /Febin\tests.exe /link %libs% /SUBSYSTEM:CONSOLE
  if errorlevel 1 exit /b 1
  bin\tests.exe
  exit /b
)
rc /nologo /fo bin\app.res app.rc || exit /b 1
cl %options% /GL /Brepro app.cpp radio.cpp bin\app.res /Febin\BSControl.exe /link %libs% /SUBSYSTEM:WINDOWS /Brepro /LTCG /OPT:REF /OPT:ICF
exit /b
