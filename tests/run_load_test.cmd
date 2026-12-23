@echo off
rem Loads the built plugin outside the game and checks its log and config step. Run build.cmd first.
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

if not exist build\load\bms\addons mkdir build\load\bms\addons
if not exist build\load\bms\cfg mkdir build\load\bms\cfg
copy /y build\package\bms\addons\hl2aim.dll build\load\bms\addons\ >nul || exit /b 1
copy /y build\package\bms\cfg\hl2aim.cfg build\load\bms\cfg\ >nul || exit /b 1
copy /y build\package\bms\cfg\hl2aim_reticle.cfg build\load\bms\cfg\ >nul || exit /b 1
copy /y build\package\bms\cfg\hl2aim_beeps.cfg build\load\bms\cfg\ >nul || exit /b 1
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /Fobuild\load\ /Febuild\load\load_test.exe tests\load_test.cpp ^
   /link /MACHINE:X86 || exit /b 1
build\load\load_test.exe "%CD%\build\load\bms"
