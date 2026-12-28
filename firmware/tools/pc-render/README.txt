MESHSCOUT WHOLE-US STREET MAP - RENDER IT ON YOUR PC
Every street in the lower 48, zoom 5-14, drawn from OpenStreetMap data (free to share: credit OpenStreetMap).

WHAT YOU NEED
- Windows 10/11, about 100 GB free on C:, a good internet connection.
- Time: the download is ~11.5 GB; the drawing takes hours (it uses every CPU core). Leave it running.

HOW
1. Unzip this kit to a folder, e.g. C:\Meshscout-maps-kit
2. Double-click Render-US-Maps.bat
   - First time only: if Linux for Windows (WSL) isn't installed, it installs it. Restart the PC,
     open "Ubuntu" from the Start menu once to set a username + password, then double-click the .bat again.
   - It asks for that Ubuntu password once, to install the map tools.
3. When it says Done, the zips are in the "output" folder next to the .bat:
   Meshscout-US-streets-part01.zip, part02.zip, ... (each under 2 GB, so they fit on GitHub).

STOP / RESUME: close the window any time. Double-click again and it carries on where it stopped.
LIGHT STYLE: open a Command Prompt in this folder and run:  Render-US-Maps.bat light

ON THE SD CARD: unzip every part into the root of the card -> /maps/meshmap/...
Log file (inside Ubuntu): ~/meshscout-maps-render.log   Work folder: ~/meshscout-maps (delete it when done to free space).
