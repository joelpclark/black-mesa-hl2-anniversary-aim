@echo off
rem Builds and runs the offline tests (tests\rules_test.cpp) with the same compiler as build.cmd.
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

if not exist build\tests mkdir build\tests
cl /nologo /std:c++17 /O2 /W4 /EHsc /Fobuild\tests\ /Febuild\tests\rules_test.exe tests\rules_test.cpp || exit /b 1
build\tests\rules_test.exe research\measurements
