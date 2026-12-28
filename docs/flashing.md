# Flashing the firmware (step by step)

**You need:** a computer with **Chrome or Edge**, and a **USB-C data cable** (charge-only cables won't work; if nothing shows up, try another cable).

---

## Step 1: Pick your release

Open the **[Releases page](../../../releases)** and find the **newest** release for your radio:

| Your radio | Release name looks like | Notes |
|---|---|---|
| LilyGO T-Deck / T-Deck Plus | **T-Deck dual boot v1.X** | Recommended: MeshCore + Meshtastic |
| LilyGO T-Deck / T-Deck Plus | **T-Deck MeshCore only v1.X** | If you never want Meshtastic |
| Heltec V4 **with touch screen** | **Heltec V4 dual boot v1.X** → files starting `Heltec-V4-TFT-` | Gets Meshscout's full screen |
| Heltec V4 (regular) | **Heltec V4 dual boot v1.X** → files starting `Heltec-V4-DualBoot-` | Use with the phone app |

The **higher the number after `v1.`, the newer** it is. T-Deck, V4 and the app each count their own versions, so T-Deck v1.6 and app v1.6 aren't related.

> ⚠️ **Meshtastic side: lightly tested.** Meshtastic isn't common where this was built, so there's been little to test it against. Dual boot itself (switching back and forth) is confirmed working.

## Step 2: Pick the right file (this is the important part)

Each release has these files. **Download only the one you need:**

| Your situation | Download | Flash at | Erase first? |
|---|---|---|---|
| ✅ **Updating:** the radio **already runs Meshscout** (same kind: dual boot → dual boot) | `…-UPDATE-only-0x650000.bin` (MeshCore-only T-Deck: `…-UPDATE-only-0x10000.bin`) | the address in the name | **NO.** Keeps settings, contacts, messages. |
| 🆕 **First install:** brand-new radio, stock MeshCore/Meshtastic, or anything else | `…-FULL-install-erase-first-0x0.bin` | `0x0` | **YES.** Wipes the radio. |
| Meshtastic side only (dual boot) | `…-Meshtastic-side-update-0x10000.bin` | `0x10000` | NO |
| — | `…-debug.elf` | **don't flash** | (developers only) |

**Not sure?** If you've never put Meshscout on this radio, or you're switching between dual boot and MeshCore-only, use the **FULL** file.

> ⛔ **Never** flash an UPDATE file at `0x0`, and **never** flash an UPDATE file right after an erase. The radio will keep restarting. To fix that: erase, then flash the FULL file.

## Step 3: Put the radio in download mode

- **T-Deck:** turn it off. **Hold the trackball down**, plug in the USB cable, then let go.
- **Heltec V4:** **hold the BOOT (PRG) button**, plug in USB (or tap RST while holding BOOT), then let go.

The screen stays dark in download mode. That's normal.

## Step 4: Flash

1. Open **https://espressif.github.io/esptool-js/** in Chrome or Edge.
2. Set **Baudrate** to `921600`.
3. Click **Connect**, pick the radio's port (usually "USB JTAG/serial debug unit" or similar), and click **Connect** again.

**If you're UPDATING** (UPDATE file):

4. **Don't** click Erase.
5. In the **Flash Address** box type the address from the file name, e.g. `0x650000`.
6. Click **Choose File** and pick the `…-UPDATE-only-….bin` file.
7. Click **Program** and wait for it to finish (under a minute).

**If you're doing a FIRST INSTALL** (FULL file):

4. Click **Erase Flash** and wait until it says it's done (up to a minute).
5. In the **Flash Address** box type `0x0`.
6. Click **Choose File** and pick the `…-FULL-install-erase-first-0x0.bin` file.
7. Click **Program** and wait (1–2 minutes).

## Step 5: Restart and check

1. Unplug the radio and plug it back in (or press reset).
2. On the radio: **Tools → About** shows the version, e.g. **v1.6**. It should match the file you flashed.

✅ Done. First time? Carry on with **[Getting started](getting-started.md)** step A3.

---

## Dual boot: switching between MeshCore and Meshtastic

Each side keeps its own settings, keys and contacts. The radio starts in MeshCore.

**T-Deck**
- **MeshCore → Meshtastic:** Tools → **To Meshtastic** → **Switch**.
- **Meshtastic → MeshCore:** Settings → Reboot → **Switch to MeshCore**. Or turn it on and, while the screen flashes (the first ~4 seconds), push the trackball in for 1 second. Don't hold the trackball while turning it on: that's download mode.

**Heltec V4**
- In the Meshscout app: Tools → Settings → Radio → **Switch to Meshtastic / MeshCore**.
- Or power on and hold **PRG** while the LED blinks fast.

> ⚠️ On a dual-boot radio, don't use the stock Meshtastic or MeshCore web flashers, or over-the-air updates. They overwrite the dual-boot layout. Update only with files from this repo.

## Meshtastic side tips

- It's stock Meshtastic with its own touch interface, and you can use the official Meshtastic phone app with it.
- **GPS:** on its Home screen, long-press the location icon to turn it on. Until it gets a fix, the map sits on London.
- **Maps:** it reads the same SD card as the MeshCore side ([Maps](maps.md)).

Problems? See **[Troubleshooting](troubleshooting.md)**.
