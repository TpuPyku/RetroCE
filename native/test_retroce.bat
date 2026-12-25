@echo off
rem Builds and runs test_retroce.exe (rcontrols.cpp, rbind.cpp, rpad.cpp, rlib.cpp, VestaCore vpadhid.cpp, vpad.cpp on the PC, VS2005 x86) in obj\;
rem exit code: the failed checks. "build": only builds (the mutator runs it). COVER=1: /Od /Zi (OpenCppCoverage).
setlocal
set OPT=/O2
if "%COVER%"=="1" set OPT=/Od /Zi
if "%VS8%"=="" set VS8=C:\Program Files (x86)\Microsoft Visual Studio 8
set VC=%VS8%\VC
set PATH=%VS8%\Common7\IDE;%VC%\bin;%PATH%
cd /d "%~dp0"
set CORE=%~dp0..\..\VestaCore
if not exist "%CORE%\vpadhid.h" set CORE=%~dp0..\core
if not exist obj\test mkdir obj\test
"%VC%\bin\cl.exe" /nologo %OPT% /W3 /MT /TP test_retroce.cpp rcontrols.cpp rbind.cpp rpad.cpp rlib.cpp "%CORE%\vjson.cpp" "%CORE%\vpadhid.cpp" "%CORE%\vpad.cpp" /Foobj\test\ ^
  /Fdobj\test\ /I"%CORE%" /Feobj\test\test_retroce.exe /DWIN32 /DUNICODE /D_UNICODE /D_CRT_SECURE_NO_WARNINGS ^
  /I"%VC%\include" /I"%VC%\PlatformSDK\Include" ^
  /link /LIBPATH:"%VC%\lib" /LIBPATH:"%VC%\PlatformSDK\Lib" kernel32.lib >obj\test\build_retroce.log || (type obj\test\build_retroce.log & exit /b 1)
if "%1"=="build" exit /b 0
obj\test\test_retroce.exe
