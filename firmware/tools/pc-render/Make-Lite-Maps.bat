@echo off
title Meshscout - Lite map pack (zoom 5-12)
rem Makes the smaller, faster "Lite" map pack from the full render you already did (no new rendering).
rem Same maps, but it stops at zoom 12: about 1 GB instead of about 13 GB, and much quicker to copy.
rem The zips land in the "output" folder next to this file, named Meshscout-US-streets-lite-partXX.zip
cd /d "%~dp0"
for /f "delims=" %%p in ('wsl -d Ubuntu wslpath -a "%~dp0."') do set KIT=%%p
wsl -d Ubuntu -- bash -c "cd ~/meshscout-maps && [ -d out/maps/meshmap ] || { echo 'No full render found. Run Render-US-Maps.bat first.'; exit 1; }; tr -d '\r' < '%KIT%/zip_parts.py' > /tmp/zip_parts.py && python3 /tmp/zip_parts.py out maps/meshmap '%KIT%/output' Meshscout-US-streets-lite 12"
echo.
echo Done. The Lite zips are in: %~dp0output
pause
