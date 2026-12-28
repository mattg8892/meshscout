@echo off
title Meshscout - whole-US street map render
rem Renders every street in the lower 48 (zoom 5-14) on this PC, using WSL (Linux inside Windows).
rem Finished zips land in the "output" folder next to this file. Close the window to stop; run again to resume.
cd /d "%~dp0"

rem Ask Ubuntu itself to answer (wsl -l prints UTF-16, which findstr can't read)
wsl -d Ubuntu -e true >nul 2>&1
if errorlevel 1 (
  echo Linux for Windows ^(WSL, Ubuntu^) isn't installed yet. Installing it now...
  echo When it finishes: RESTART the PC, open "Ubuntu" from the Start menu once to pick a username
  echo and password, then double-click this file again.
  wsl --install -d Ubuntu
  pause
  exit /b
)

set STYLE=dark
if /i "%1"=="light" set STYLE=light

for /f "delims=" %%p in ('wsl -d Ubuntu wslpath -a "%~dp0."') do set KIT=%%p
echo Kit folder (Linux path): %KIT%
echo Style: %STYLE%
echo.
wsl -d Ubuntu -- bash -c "tr -d '\r' < '%KIT%/render_us.sh' > /tmp/render_us.sh && KIT_DIR='%KIT%' bash /tmp/render_us.sh '%KIT%/output' %STYLE% 2>&1 | tee -a ~/meshscout-maps-render.log"
echo.
echo Finished (or stopped). The zips are in: %~dp0output
pause
