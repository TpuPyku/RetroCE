@echo off
rem The ub-mode checks (SKILL.md) on RetroCE's own code (the NES core, nes\, is not ours: not measured): the test with
rem coverage (OpenCppCoverage), crapper (CRAP < 10 per function), dryer (no duplicates ranked 0.8+); "mutate": the
rem mutator on the pure parts (edits the files in place: a crash leaves *.mutator-orig, put back by the next run).
rem The tools: VestaHome\tools (the sibling repo). Needs: pip install lizard; OpenCppCoverage. Exit code: the findings.
setlocal
cd /d "%~dp0"
if not defined TOOLS set TOOLS=..\..\VestaHome\tools
set OCC=%ProgramFiles%\OpenCppCoverage\OpenCppCoverage.exe
set BAD=0
set COVER=1
call .\test_retroce.bat >obj\test_retroce.log 2>&1 || (type obj\test_retroce.log & echo === test_retroce fails & exit /b 1)
set COVER=
"%OCC%" --quiet --sources "%CD%\rcontrols.cpp" --sources "%CD%\rbind.cpp" --sources "%CD%\padhid.cpp" --sources "%CD%\rpad.cpp" --export_type cobertura:obj\test\cov_retroce.xml -- obj\test\test_retroce.exe >nul
echo === crapper
python %TOOLS%\crapper.py --cobertura obj\test\cov_retroce.xml rcontrols.cpp rbind.cpp padhid.cpp rpad.cpp
set /a BAD=%BAD%+%errorlevel%
echo === dryer
python %TOOLS%\dryer.py rcontrols.cpp rbind.cpp padhid.cpp pcpad.cpp nesrun.cpp sndout.cpp retroce.cpp rpad.cpp rcore_nes.cpp rcore_md.cpp rfile.cpp md\mdrun.cpp pad\vestapad.cpp
set /a BAD=%BAD%+%errorlevel%
if not "%1"=="mutate" goto done
echo === mutator
python %TOOLS%\mutator.py --build ".\test_retroce.bat build" --test "obj\test\test_retroce.exe" ^
  --cobertura obj\test\cov_retroce.xml --max 120 rcontrols.cpp padhid.cpp
set /a BAD=%BAD%+%errorlevel%
:done
call .\test_retroce.bat build >nul
echo === findings: %BAD%
exit /b %BAD%
