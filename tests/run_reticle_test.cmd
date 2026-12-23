@echo off
rem Compares the mod's reticle with HL2's own fonts, read from your HL2 folder.
rem usage: tests\run_reticle_test.cmd "<Half-Life 2 folder>"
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

if not exist build\reticle mkdir build\reticle
cl /nologo /std:c++17 /O2 /W4 /EHsc /DNOMINMAX /Fobuild\reticle\ /Febuild\reticle\reticle_test.exe tests\reticle_test.cpp ^
   /link gdi32.lib || exit /b 1
build\reticle\reticle_test.exe %1 build\reticle\compare.bmp
