@echo off
rem Builds RetroCE with Visual Studio 2005 into ..\RetroCE: RetroCE.exe (Windows CE, ARMv4), VestaPad.dll (the USB
rem gamepad's driver, CE only) and RetroCEPC.exe (desktop), then runs the tests. The NES core (nes\, QuickNES, C++)
rem and nesrun.cpp; the window's side; the driver. On the unit: a VestaHome add-on in
rem \ResidentFlash\VHContent\VHPlugins\RetroCE\ (or a program of its own anywhere). VestaCore: the sibling working repo
rem when there (development), else the submodule. Few compiler runs on purpose (each one leaks kernel memory on this
rem PC); "quick": the core's objects kept when there (only nesrun.cpp, the window's side and the driver compiled).
setlocal
if "%VS8%"=="" set VS8=C:\Program Files (x86)\Microsoft Visual Studio 8
set VC=%VS8%\VC
set SDK=%VS8%\SmartDevices\SDK\PocketPC2003
set PATH=%VS8%\Common7\IDE;%VC%\bin;%PATH%
set OUT=..\RetroCE
cd /d "%~dp0"
set CORE=%~dp0..\..\VestaCore
if not exist "%CORE%\vpadcfg.cpp" set CORE=%~dp0..\core
echo === VestaCore: %CORE%
set NES=nes\abstract_file.cpp nes\apu_state.cpp nes\Blip_Buffer.cpp nes\Effects_Buffer.cpp nes\Multi_Buffer.cpp ^
 nes\Nes_Apu.cpp nes\Nes_Buffer.cpp nes\Nes_Cart.cpp nes\Nes_Core.cpp nes\Nes_Cpu.cpp nes\nes_data.cpp ^
 nes\Nes_Effects_Buffer.cpp nes\Nes_Emu.cpp nes\Nes_File.cpp nes\Nes_Fme7_Apu.cpp nes\Nes_Mapper.cpp nes\Nes_Vrc7.cpp ^
 nes\emu2413.cpp nes\emu2413_state.cpp nes\Nes_Namco_Apu.cpp nes\Nes_Oscs.cpp nes\Nes_Ppu.cpp nes\Nes_Ppu_Impl.cpp ^
 nes\Nes_Ppu_Rendering.cpp nes\Nes_State.cpp nes\nes_util.cpp nes\Nes_Vrc6_Apu.cpp nes\Data_Reader.cpp
set NDEF=/W1 /TP /GR- /Icompat /Ines
set PSRC=retroce.cpp rcontrols.cpp rbind.cpp sndout.cpp rpad.cpp rcore_nes.cpp rlib.cpp rmedia.cpp "%CORE%\vhttp.cpp" "%CORE%\vjson.cpp" "%CORE%\vhap.cpp" "%CORE%\vlogdir.cpp" ^
 "%CORE%\vlogfile.cpp" "%CORE%\vpadcfg.cpp"
rem RetroMD.exe (the Sega consoles): the same window without VestaCore (MIT, ours) + PicoDrive (md\build_md.bat's lib)
set MSRC=retroce.cpp rcontrols.cpp rbind.cpp sndout.cpp rpad.cpp rcore_md.cpp
rem the librarys covers and descriptions: HTTPS by VestaCore vhttp over BearSSL (build_bearssl.bat when missing)
set PINC=/I"%CORE%" /I"..\third_party\bearssl-0.6\inc" /I"..\third_party\compat"
set DSRC=pad\vestapad.cpp "%CORE%\vpadhid.cpp" "%CORE%\vpad.cpp" "%CORE%\vlogdir.cpp" "%CORE%\vlogfile.cpp"
for %%d in (obj\arm obj\armdll obj\pc obj\mdexe obj\mdexepc) do if not exist %%d mkdir %%d
if not exist obj\bearssl_arm.lib call .\build_bearssl.bat || goto fail
if not exist obj\bearssl_pc.lib call .\build_bearssl.bat || goto fail
rem PicoDrive's lib: made when missing (famec.c takes ~10 min an architecture), else only its small parts unless "quick"
set MDQ=quick
if not exist obj\mdarm\famec.obj set MDQ=
if not exist obj\mdpc\famec.obj set MDQ=
if "%1"=="quick" if exist obj\mdarm\mdcore.lib if exist obj\mdpc\mdcore.lib goto mddone
call md\build_md.bat %MDQ% || goto fail
:mddone
if not exist "%OUT%" mkdir "%OUT%"

set CEDEF=/DUNICODE /D_UNICODE /DUNDER_CE=0x420 /D_WIN32_WCE=0x420 /DWINCE /DARM /D_ARM_ /DARMV4 /DNDEBUG /I"%SDK%\Include" /I"%VC%\ce\include"
set ARMNES=%NES% nesrun.cpp rfile.cpp
set PCNES=%NES% nesrun.cpp rfile.cpp
if "%1"=="quick" if exist obj\arm\Nes_Core.obj set ARMNES=nesrun.cpp rfile.cpp
if "%1"=="quick" if exist obj\pc\Nes_Core.obj set PCNES=nesrun.cpp rfile.cpp
echo === ARM (Windows CE): the NES core
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /GS- /c %ARMNES% /Foobj\arm\ %NDEF% /Icompat\ce /FIce_compat.h %CEDEF%
if errorlevel 1 goto fail
echo === ARM (Windows CE): the window
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /W3 /GS- /TP /c %PSRC% /Foobj\arm\ %PINC% %CEDEF%
if errorlevel 1 goto fail
"%VC%\ce\bin\x86_arm\link.exe" /nologo /SUBSYSTEM:WINDOWSCE,4.20 /MACHINE:ARM /OUT:"%OUT%\RetroCE.exe" ^
  obj\arm\*.obj obj\bearssl_arm.lib /LIBPATH:"%SDK%\Lib\armv4" /LIBPATH:"%VC%\ce\lib\armv4" coredll.lib corelibc.lib ws2.lib ^
  /NODEFAULTLIB:oldnames.lib /NODEFAULTLIB:advapi32.lib
if errorlevel 1 goto fail
echo === ARM (Windows CE): RetroMD.exe
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /W3 /GS- /TP /c %MSRC% /Foobj\mdexe\ /DRETRO_MD %CEDEF%
if errorlevel 1 goto fail
"%VC%\ce\bin\x86_arm\link.exe" /nologo /SUBSYSTEM:WINDOWSCE,4.20 /MACHINE:ARM /OUT:"%OUT%\RetroMD.exe" ^
  obj\mdexe\*.obj obj\mdarm\mdcore.lib /LIBPATH:"%SDK%\Lib\armv4" /LIBPATH:"%VC%\ce\lib\armv4" coredll.lib ^
  corelibc.lib /NODEFAULTLIB:oldnames.lib /NODEFAULTLIB:advapi32.lib
if errorlevel 1 goto fail
echo === ARM (Windows CE): the gamepad's driver
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /W3 /GS- /TP /c %DSRC% /Foobj\armdll\ /I. /I"%CORE%" %CEDEF%
if errorlevel 1 goto fail
"%VC%\ce\bin\x86_arm\link.exe" /nologo /DLL /SUBSYSTEM:WINDOWSCE,4.20 /MACHINE:ARM /DEF:pad\vestapad.def ^
  /OUT:"%OUT%\VestaPad.dll" /IMPLIB:obj\armdll\VestaPad.lib obj\armdll\*.obj /LIBPATH:"%SDK%\Lib\armv4" ^
  /LIBPATH:"%VC%\ce\lib\armv4" coredll.lib corelibc.lib /NODEFAULTLIB:oldnames.lib
if errorlevel 1 goto fail

set PCDEF=/DWIN32 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /I"%VC%\include" /I"%VC%\PlatformSDK\Include"
echo === x86 (desktop): the NES core
"%VC%\bin\cl.exe" /nologo /O2 /MT /c %PCNES% /Foobj\pc\ %NDEF% /DUNICODE /D_UNICODE %PCDEF%
if errorlevel 1 goto fail
echo === x86 (desktop): the window
"%VC%\bin\cl.exe" /nologo /O2 /W3 /MT /TP /c %PSRC% "%CORE%\vpadpc.cpp" "%CORE%\vpadhid.cpp" "%CORE%\vpad.cpp" /Foobj\pc\ %PINC% /I"..\third_party\compat\pc" /DUNICODE /D_UNICODE %PCDEF%
if errorlevel 1 goto fail
"%VC%\bin\link.exe" /nologo /SUBSYSTEM:WINDOWS /OUT:"%OUT%\RetroCEPC.exe" obj\pc\*.obj obj\bearssl_pc.lib ^
  /LIBPATH:"%VC%\lib" /LIBPATH:"%VC%\PlatformSDK\Lib" user32.lib gdi32.lib kernel32.lib advapi32.lib winmm.lib setupapi.lib ws2_32.lib
if errorlevel 1 goto fail

echo === x86 (desktop): RetroMDPC.exe
"%VC%\bin\cl.exe" /nologo /O2 /W3 /MT /TP /c %MSRC% /Foobj\mdexepc\ /DRETRO_MD /DUNICODE /D_UNICODE %PCDEF%
if errorlevel 1 goto fail
"%VC%\bin\link.exe" /nologo /SUBSYSTEM:WINDOWS /OUT:"%OUT%\RetroMDPC.exe" obj\mdexepc\*.obj obj\mdpc\mdcore.lib ^
  /LIBPATH:"%VC%\lib" /LIBPATH:"%VC%\PlatformSDK\Lib" user32.lib gdi32.lib kernel32.lib winmm.lib
if errorlevel 1 goto fail

echo === x86 tests
call .\test_retroce.bat || goto fail
echo === OK
exit /b 0
:fail
echo === BUILD FAILED
exit /b 1
