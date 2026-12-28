# Meshscout

**See where your mesh really reaches, and keep talking when there's no cell service.**

Meshscout is a free, open-source kit for LoRa mesh radios (MeshCore and Meshtastic):

- **Android app.** Map your mesh coverage while you drive or walk, then chat, manage contacts and run your repeaters, all radio to radio with no internet needed.
- **T-Deck firmware.** A MeshCore radio with its own full touch-screen interface (chat, map, nodes, tools) for the LilyGO T-Deck / T-Deck Plus. There is a dual-boot version that also carries Meshtastic, so you can switch between the two.
- **Heltec V4 firmware.** The same dual-boot setup (MeshCore + Meshtastic) for the Heltec V4, with the touch-screen interface on the V4 TFT.
- **Offline street maps.** Every street in the lower 48 US states for the radio's SD card. These work on both the MeshCore and the Meshtastic side.

Built by Matthew Gleason with Claude.

---

## Quick start

| I want to… | Get this | Guide |
|---|---|---|
| Use the phone app | `Meshscout-bN.apk` from the newest **Meshscout app** release | [Install the app](docs/app.md) |
| Put Meshscout on a T-Deck (MeshCore only) | `TDeck-meshcore-bN-…` from the newest **T-Deck firmware** release | [Flashing](docs/flashing.md) |
| T-Deck with MeshCore **and** Meshtastic | `TDeck-dualboot-bN-…` from the newest **T-Deck dual-boot** release | [Flashing](docs/flashing.md) |
| Heltec V4 with MeshCore **and** Meshtastic | `V4-dualboot-…-bN-…` from the newest **Heltec V4 dual-boot** release | [Flashing](docs/flashing.md) |
| Street maps on the radio | `Meshscout-US-streets-part01…04.zip` from the **US street maps** release | [Maps](docs/maps.md) |

Everything is on the **[Releases page](../../releases)**. Every file name carries its build number (`b12` = build 12), so you can always tell which one you have. On the radio and in the app, the build number is under **Tools → About**.

---

## How file names work

Firmware files tell you exactly where they go:

- `…-FULL-erase-0x0.bin`: **first install.** Erase the radio, then flash this file at address `0x0`. This wipes the radio's settings and contacts.
- `…-UPDATE-0x10000.bin` / `…-UPDATE-0x650000.bin`: **update.** Flash at the address in the name, **without erasing**. Settings and contacts stay.
- `…-meshtastic-only-0x10000.bin`: updates just the Meshtastic side of a dual-boot radio.
- `…-debug.elf`: only for decoding crash reports. You don't need it.

> ⚠️ Never flash an UPDATE file at `0x0`, and never flash an UPDATE file right after erasing. The radio won't boot. Use the FULL file for those cases.

---

## What's in this repo

```
src/                 Android app (web code, bundled by build.mjs, wrapped by Capacitor)
android/             Android project
firmware/meshmap-ui/ The radio's screen (T-Deck, V4 TFT): added onto MeshCore at build time
firmware/*.py        Build-time patches: dual-boot layout, partition table, image merge
firmware/tools/      Map tile renderer + the whole-US render kit for your PC
.github/workflows/   Builds for the app, each firmware and regional maps (results go to Releases)
docs/                Guides
```

Builds run on GitHub Actions: every change to `main` builds the parts it touched and posts them to Releases.

### Build it yourself

App:

```
npm install
npm run build          # bundles src/ into www/
npx cap sync android   # needs Node 24+
cd android && ./gradlew assembleRelease
```

An APK you build yourself is signed with the debug key. It won't install over the official release (Android needs the same signing key), so uninstall the official app first.

Firmware: see the steps in `.github/workflows/tdeck-firmware.yml` (single boot) and `tdeck-dualboot-firmware.yml` / `dualboot-firmware.yml` (dual boot). Each one checks out MeshCore (and Meshtastic for dual boot), applies the scripts in `firmware/`, and builds with PlatformIO.

---

## Privacy and the internet

- Chats, contacts and coverage pings go **radio to radio**. Coverage data stays on your phone unless you export it.
- Features that use the internet are labeled in the app: **Live** (regional traffic feeds), the airport frequency download, and the app's map tiles.

## Credits

- **[MeshCore](https://github.com/meshcore-dev/MeshCore)** (MIT): the radio firmware the MeshCore side is built on.
- **[Meshtastic](https://github.com/meshtastic/firmware)** (GPL-3.0): the other half of the dual-boot images.
- **[meshcore.js](https://github.com/liamcottle/meshcore.js)** by Liam Cottle (MIT): the app's MeshCore connection.
- **Map data © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors**, available under the Open Database License (ODbL). The SD-card maps are drawn from it. If you share the maps, credit OpenStreetMap.
- App map tiles: Esri, HERE, Garmin, © OpenStreetMap contributors.
- [Leaflet](https://leafletjs.com) (BSD-2), [Capacitor](https://capacitorjs.com) (MIT), [OurAirports](https://ourairports.com) (public domain), DM Sans font (SIL OFL).

## License

GPL-3.0 (see [LICENSE](LICENSE)). You're free to use, change and share Meshscout. If you share a changed version, share its source too.

The dual-boot images include Meshtastic, which is GPL-3.0. The MeshCore parts stay under MeshCore's MIT license.
