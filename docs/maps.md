# Offline street maps for the radio's SD card

Every street in the lower 48 US states, drawn from OpenStreetMap. The same card works on the MeshCore side (Meshscout screen) and on the Meshtastic side of a dual-boot radio.

## 1. Pick a map pack and download it

| Pack | Detail | Size | Pick it if |
|---|---|---|---|
| **Full** (`Meshscout-US-streets-part01` … `part04`) | zoom 5–14: every street, readable up close | about 12 GB, 2.4 million files | you want the most detail |
| **Lite** (`Meshscout-US-streets-lite-part01`, `part02`) | zoom 5–13: every street down to about a ½-mile-wide view | about 3 GB, 600,000 files | you want it quicker, a smaller card, or a fast copy |

Use one or the other, not both. Download every part of the pack you picked from the **US street maps** release on the [Releases page](../../../releases).

**Light or dark:** the packs are dark. The map's ☀ button turns them light on the radio, no second download needed.

## 2. Format the SD card the right way (important)

With millions of tiny files, the card's **cluster size** matters more than its capacity. Every tile takes up at least one cluster:

| Cluster size | Space the maps take |
|---|---|
| **4 KB** | about 12–15 GB ✅ |
| 32 KB | about 80 GB ❌ |
| 128 KB (Windows' exFAT default on big cards) | 300+ GB ❌ |

Format the card as **FAT32 with a 4096-byte cluster size**:
- **Windows:** the built-in tool won't do FAT32 on cards over 32 GB, so use a free tool like **Rufus** or **guiformat (FAT32 Format)** and set the cluster size to **4096**.
- **Mac:** Disk Utility → MS-DOS (FAT) works, or use the Terminal: `sudo newfs_msdos -F 32 -c 8 /dev/diskN` (replace N with your card's disk number; 8 sectors = 4 KB).

A 32 GB card is plenty. On big cards (64 GB and up) Rufus may only offer **16 KB** as the smallest cluster: that's fine, the Full pack then takes about 40 GB.

## 3. Copy the maps

1. Unzip **all four parts** straight onto the card itself (the top level, like `E:\`), **not** into a folder. The zips already contain the `maps` folder. With 7-Zip: select all four zips → right-click → 7-Zip → **Extract files...** → set "Extract to" to the card (`E:\`) and **clear the folder name box** under it. If it asks about overwriting `README.txt`, choose **Yes to All**.
2. You should end up with:
   ```
   maps/
     meshmap/
       5/ 6/ 7/ … 14/
   ```
   If you see `maps/maps/...` or `Meshscout-US-streets-part01/maps/...`, the unzip added a folder level: move the inner `maps` folder to the top of the card.
   **Each part ended up in its own folder** (`Meshscout-US-streets-part01`, `part02`, …)? Open each one, cut its `maps` folder (Ctrl+X) and paste it at the top of the card (Ctrl+V). Windows merges them. If it asks about `README.txt`, either answer is fine: every tile is in only one part.
3. Expect this to take a while (often a few hours), because there are millions of small files. Let it finish.

Put the card in the radio and **restart it** (it checks the card when it starts), then open the map. If it shows the wrong place, wait for a GPS fix, or open a repeater in Contacts and tap Map to jump there.

## Make your own maps

### Your area, without a big PC (GitHub Actions)

Fork this repo, then under **Actions → Regional SD card maps → Run workflow**, enter your areas as `lat0,lon0,lat1,lon1:zmin-zmax` (separate several with `;`) and the US states they're in (lowercase, like `illinois wisconsin`). The zip shows up in your fork's Releases.

### The whole US on your PC (Windows)

The render kit is in `firmware/tools/pc-render/`. You need Windows 10/11, about 100 GB free on C:, and a few hours.

1. Download this repo, then copy `firmware/tools/pc-render/` and `firmware/tools/render_tiles.py` into one folder, e.g. `C:\meshscout-maps-kit`.
2. Double-click **Render-US-Maps.bat**.
   - First time only: if Linux for Windows (WSL) isn't installed, it installs it. Restart the PC, open **Ubuntu** from the Start menu once to set a username and password, then double-click the .bat again.
3. When it says **Done**, the zips are in the `output` folder.

4. **Lite pack:** after the full render, double-click **Make-Lite-Maps.bat**. It zips zoom 5–13 from the tiles you already rendered (no new rendering) into `Meshscout-US-streets-lite-partXX.zip`.

You can close it at any time: run it again and it picks up where it stopped. If the .bat gives you trouble, open Ubuntu and run `bash render_us.sh` from the kit folder instead.

## Credit

Map data © OpenStreetMap contributors, available under the Open Database License (ODbL): https://www.openstreetmap.org/copyright. If you share these maps, credit OpenStreetMap.
