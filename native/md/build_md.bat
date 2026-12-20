@echo off
rem RetroCE's own code, MIT licence. Builds PicoDrive's core (md\: the Mega Drive, Master System, Game Gear; C cores
rem FAME/C 68000 + CZ80, no 32X / Mega-CD / Pico / SVP) with Visual Studio 2005 for Windows CE (ARMv4) and for the
rem desktop (x86), the API mdrun.cpp over it and the bench mdbench:
rem   ..\obj\mdarm\*.obj + ..\obj\mdarm\mdcore.lib, ..\obj\mdbench.exe        (ARM, Windows CE)
rem   ..\obj\mdpc\*.obj  + ..\obj\mdpc\mdcore.lib,  ..\obj\mdbenchpc.exe      (x86)
rem mdcore.lib = the core + stubs.c + mdrun.cpp + ..\rfile.cpp: link it with mdrun.h's user. "quick": the core's objects kept when
rem there (famec.c alone takes minutes; every compiler run leaks kernel memory on this PC - few runs on purpose).
setlocal
if "%VS8%"=="" set VS8=C:\Program Files (x86)\Microsoft Visual Studio 8
set VC=%VS8%\VC
set SDK=%VS8%\SmartDevices\SDK\PocketPC2003
set PATH=%VS8%\Common7\IDE;%VC%\bin;%PATH%
cd /d "%~dp0.."
set CORE=md\pico\pico.c md\pico\cart.c md\pico\memory.c md\pico\state.c md\pico\sek.c md\pico\z80if.c ^
 md\pico\videoport.c md\pico\draw2.c md\pico\draw.c md\pico\mode4.c md\pico\misc.c md\pico\eeprom.c md\pico\patch.c ^
 md\pico\debug.c md\pico\media.c md\pico\sms.c md\pico\carthw\carthw.c md\pico\carthw\eeprom_spi.c ^
 md\pico\sound\sound.c md\pico\sound\resampler.c md\pico\sound\sn76496.c md\pico\sound\ym2612.c ^
 md\pico\sound\ym2413.c md\pico\sound\vgm.c md\pico\sound\mix.c md\cpu\fame\famec.c md\cpu\cz80\cz80.c ^
 md\unzip\unzip.c md\zlib\adler32.c md\zlib\compress.c md\zlib\crc32.c md\zlib\deflate.c md\zlib\gzio.c ^
 md\zlib\inffast.c md\zlib\inflate.c md\zlib\inftrees.c md\zlib\trees.c md\zlib\uncompr.c md\zlib\zutil.c md\stubs.c
set MDDEF=/W1 /TC /we4013 /Imd /Imd\zlib /Icompat /Imd\compat /FImdcompat.h /DEMU_F68K /D_USE_CZ80 /DNO_32X /DEL_LOGMASK=0
set APIDEF=/W3 /TP /GR- /EHsc /Imd /Icompat
for %%d in (obj\mdarm obj\mdpc) do if not exist %%d mkdir %%d

set CEDEF=/DUNICODE /D_UNICODE /DUNDER_CE=0x420 /D_WIN32_WCE=0x420 /DWINCE /DARM /D_ARM_ /DARMV4 /DNDEBUG /I"%SDK%\Include" /I"%VC%\ce\include"
set ARMCORE=%CORE%
set PCCORE=%CORE%
if "%1"=="quick" if exist obj\mdarm\famec.obj set ARMCORE=md\stubs.c
if "%1"=="quick" if exist obj\mdpc\famec.obj set PCCORE=md\stubs.c
echo === ARM (Windows CE): PicoDrive's core
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /GS- /c %ARMCORE% /Foobj\mdarm\ %MDDEF% /DNO_ERRNO_H %CEDEF%
if errorlevel 1 goto fail
echo === ARM (Windows CE): mdrun, mdbench
"%VC%\ce\bin\x86_arm\cl.exe" /nologo /O2 /GS- /c md\mdrun.cpp rfile.cpp md\mdbench.cpp /Foobj\mdarm\ %APIDEF% %CEDEF%
if errorlevel 1 goto fail
move /y obj\mdarm\mdbench.obj obj\mdbencharm.obj >nul
if exist obj\mdarm\mdcore.lib del obj\mdarm\mdcore.lib
"%VC%\ce\bin\x86_arm\lib.exe" /nologo /OUT:obj\mdarm\mdcore.lib obj\mdarm\*.obj
if errorlevel 1 goto fail
"%VC%\ce\bin\x86_arm\link.exe" /nologo /SUBSYSTEM:WINDOWSCE,4.20 /MACHINE:ARM /OUT:obj\mdbench.exe ^
  obj\mdbencharm.obj obj\mdarm\mdcore.lib /LIBPATH:"%SDK%\Lib\armv4" /LIBPATH:"%VC%\ce\lib\armv4" ^
  coredll.lib corelibc.lib /NODEFAULTLIB:oldnames.lib
if errorlevel 1 goto fail

set PCDEF=/DWIN32 /DNDEBUG /D_CRT_SECURE_NO_WARNINGS /D_CRT_NONSTDC_NO_DEPRECATE /I"%VC%\include" /I"%VC%\PlatformSDK\Include"
echo === x86 (desktop): PicoDrive's core
"%VC%\bin\cl.exe" /nologo /O2 /MT /c %PCCORE% /Foobj\mdpc\ %MDDEF% %PCDEF%
if errorlevel 1 goto fail
echo === x86 (desktop): mdrun, mdbench
"%VC%\bin\cl.exe" /nologo /O2 /MT /c md\mdrun.cpp rfile.cpp md\mdbench.cpp /Foobj\mdpc\ %APIDEF% /DUNICODE /D_UNICODE %PCDEF%
if errorlevel 1 goto fail
move /y obj\mdpc\mdbench.obj obj\mdbenchpc.obj >nul
if exist obj\mdpc\mdcore.lib del obj\mdpc\mdcore.lib
"%VC%\bin\lib.exe" /nologo /OUT:obj\mdpc\mdcore.lib obj\mdpc\*.obj
if errorlevel 1 goto fail
"%VC%\bin\link.exe" /nologo /SUBSYSTEM:CONSOLE /OUT:obj\mdbenchpc.exe obj\mdbenchpc.obj obj\mdpc\mdcore.lib ^
  /LIBPATH:"%VC%\lib" /LIBPATH:"%VC%\PlatformSDK\Lib" kernel32.lib user32.lib
if errorlevel 1 goto fail
echo === OK
exit /b 0
:fail
echo === BUILD FAILED
exit /b 1
