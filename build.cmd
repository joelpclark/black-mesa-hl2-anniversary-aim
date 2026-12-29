@echo off
rem Builds build\hl2aim.dll (32-bit, like Black Mesa), stages build\package\bms and zips it as build\hl2aim.zip.
setlocal
cd /d "%~dp0"

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
  echo vswhere.exe not found. Install Visual Studio 2022 Build Tools with the C++ workload.
  exit /b 1
)
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
  echo No Visual Studio C++ tools found.
  exit /b 1
)
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul || exit /b 1

if not exist build mkdir build
cl /nologo /std:c++17 /O2 /MT /W4 /EHsc /LD /Fobuild\ /Febuild\hl2aim.dll ^
   src\plugin.cpp src\camera_fix.cpp src\aim_assist.cpp src\bullet_bend.cpp src\target_size.cpp src\aim_limit.cpp src\aim_mode.cpp src\object_targets.cpp src\user_config.cpp src\multiplayer.cpp src\play_log.cpp src\settings_file.cpp src\player_state.cpp src\beeps.cpp src\reticle.cpp src\netvars.cpp src\scan.cpp src\log.cpp ^
   /link /MACHINE:X86 user32.lib || exit /b 1

if not exist build\package\bms\addons mkdir build\package\bms\addons
copy /y build\hl2aim.dll build\package\bms\addons\ >nul
copy /y package\bms\addons\hl2aim.vdf build\package\bms\addons\ >nul
if not exist build\package\bms\cfg mkdir build\package\bms\cfg
copy /y package\bms\cfg\hl2aim.cfg build\package\bms\cfg\ >nul
copy /y package\bms\cfg\hl2aim_reticle.cfg build\package\bms\cfg\ >nul
copy /y package\bms\cfg\hl2aim_beeps.cfg build\package\bms\cfg\ >nul
rem Windows' own tar: PowerShell's Compress-Archive writes backslashes, which unpack wrongly on Linux.
"%SystemRoot%\System32\tar.exe" -a -c -f build\hl2aim.zip -C build\package bms || exit /b 1
echo.
echo Built build\hl2aim.dll and build\hl2aim.zip
echo Install: unpack build\hl2aim.zip into the "Black Mesa" folder
