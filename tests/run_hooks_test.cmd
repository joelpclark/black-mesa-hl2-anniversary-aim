@echo off
rem Checks that every patch installs and uninstalls cleanly on the real game files, without running the game.
rem usage: tests\run_hooks_test.cmd "<Black Mesa>\bms\bin"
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

if not exist build\hooks mkdir build\hooks
rem The reticle is only installed when its settings file is there, in ..\cfg next to the program.
if not exist build\cfg mkdir build\cfg
copy /y package\bms\cfg\hl2aim_reticle.cfg build\cfg\ >nul || exit /b 1
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /Fobuild\hooks\ /Febuild\hooks\hooks_test.exe tests\hooks_test.cpp ^
   src\camera_fix.cpp src\aim_assist.cpp src\bullet_bend.cpp src\target_size.cpp src\aim_limit.cpp src\aim_mode.cpp src\object_targets.cpp src\play_log.cpp src\multiplayer.cpp src\settings_file.cpp src\player_state.cpp src\reticle.cpp src\netvars.cpp src\scan.cpp src\log.cpp ^
   /link /MACHINE:X86 user32.lib || exit /b 1
build\hooks\hooks_test.exe %1
