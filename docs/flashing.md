# Flashing the radio firmware

You need a USB-C data cable and Chrome or Edge on a computer.

## 1. Pick the right release

| Radio | What you want | Release |
|---|---|---|
| LilyGO T-Deck / T-Deck Plus | MeshCore only, with the Meshscout screen | **T-Deck firmware (MeshCore only)** |
| LilyGO T-Deck / T-Deck Plus | MeshCore **and** Meshtastic (switch between them) | **T-Deck dual-boot firmware** |
| Heltec V4 (with or without the TFT) | MeshCore **and** Meshtastic | **Heltec V4 dual-boot firmware**. For the V4 with the touch screen, use the `heltec_v4_tft_ui` files. |

## 2. Put the radio in download mode

- **T-Deck:** hold the **trackball** down while you plug in the USB cable, then let go.
- **Heltec V4:** hold the **BOOT/PRG** button while you plug in USB (or while you tap RST), then let go.

The screen stays dark in download mode. That's normal.

## 3. Flash

1. Open the Espressif web flasher: **https://espressif.github.io/esptool-js/**
2. Set the baud rate to `921600`, click **Connect**, and pick the radio's USB port.
3. Then:

### First install (or starting fresh)

This wipes the radio. If you want to keep your MeshCore identity, export your key first.

1. Click **Erase Flash** and wait for it to finish.
2. Set **Flash Address** to `0x0` and choose the `…-FULL-erase-0x0.bin` file.
3. Click **Program**.

### Update (keeps settings and contacts)

1. **Don't erase.**
2. Set **Flash Address** to the address in the file name (`0x10000` or `0x650000`) and choose the `…-UPDATE-….bin` file.
3. Click **Program**.

When it's done, unplug the radio and plug it back in (or press reset).

> ⚠️ Never put an UPDATE file at `0x0`, and never flash an UPDATE file right after an erase. The radio will keep restarting. If that happens, erase and flash the FULL file.

## Dual boot: switching between MeshCore and Meshtastic

Each side keeps its own settings, keys and contacts. The radio starts in MeshCore.

**T-Deck**
- **MeshCore → Meshtastic:** Tools → **To Meshtastic** → confirm.
- **Meshtastic → MeshCore:** Settings → Reboot → **Switch to MeshCore**. Or turn it on and, while the screen flashes (the first 4 seconds), push the trackball in for 1 second. Don't hold the trackball while turning it on: that's download mode.

**Heltec V4**
- In the Meshscout app: Settings → Radio → **🔁 Switch to Meshtastic / MeshCore**.
- Or power on and hold **PRG** while the LED blinks fast.

> Don't use the stock Meshtastic or MeshCore web flashers, or over-the-air updates, on a dual-boot radio. They overwrite the dual-boot layout. Update with the files from a newer Meshscout dual-boot release instead.

## Meshtastic side

The Meshtastic side is stock Meshtastic with its own touch interface, and you can use the official Meshtastic phone app with it.
- **GPS:** on the Home screen, long-press the location icon to turn it on. Until it gets a fix, the map sits on London.
- **Maps:** reads the same SD card as the MeshCore side (see [Maps](maps.md)).

## Which build is on my radio?

On the MeshCore side: **Tools → About** (or the build number at the top of Radio setup).
