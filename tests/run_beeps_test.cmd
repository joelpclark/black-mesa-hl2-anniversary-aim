@echo off
rem Checks when the low ammo beep plays, with a stand-in for the game.
setlocal
cd /d "%~dp0.."

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
  echo No Visual Studio C++ tools found.
  exit /b 1
)
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1

rem The program looks for its settings in ..\cfg, like the plugin does.
if not exist build\beeps\bin mkdir build\beeps\bin
if not exist build\beeps\cfg mkdir build\beeps\cfg
copy /y package\bms\cfg\hl2aim_beeps.cfg build\beeps\cfg\ >nul || exit /b 1
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /Fobuild\beeps\ /Febuild\beeps\bin\beeps_test.exe tests\beeps_test.cpp ^
   src\beeps.cpp src\settings_file.cpp src\log.cpp /link /MACHINE:X86 user32.lib || exit /b 1
build\beeps\bin\beeps_test.exe "%CD%\build\beeps\cfg\hl2aim_beeps.cfg"
