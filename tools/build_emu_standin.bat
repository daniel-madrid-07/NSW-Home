@echo off
rem Builds tools\emu_standin.cpp into build\emu_standin.exe (the stand-in emulator of tools\emu_standin_test.ps1)
setlocal
set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if not exist "%VCVARS%" echo vcvars64.bat not found& exit /b 1
call "%VCVARS%" >nul
if errorlevel 1 exit /b 1
cd /d "%~dp0.."
if not exist build\emu_standin mkdir build\emu_standin
cl /nologo /std:c++17 /O2 /EHsc /W4 /utf-8 /DUNICODE /D_UNICODE /DNOMINMAX /Fobuild\emu_standin\ /Febuild\emu_standin.exe tools\emu_standin.cpp /link /SUBSYSTEM:WINDOWS /ENTRY:wmainCRTStartup user32.lib gdi32.lib
exit /b %errorlevel%
