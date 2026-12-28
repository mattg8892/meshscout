# Meshscout

**See where your mesh really reaches, and keep talking when there's no cell service.**

Meshscout is a free, open-source kit for **LoRa mesh radios**:

| Part | What it does |
|---|---|
| 📱 **Android app** | Drive or walk around and map where your mesh actually works (a coverage heatmap). Chat, manage contacts and log in to your repeaters, all radio to radio with no internet. |
| 📟 **LilyGO T-Deck firmware** | Turns a T-Deck / T-Deck Plus into a stand-alone MeshCore radio with its own full touch screen: chat, contacts, a street map, coverage pinging and repeater tools. Optional **dual boot** with Meshtastic. |
| 📡 **Heltec V4 firmware** | Dual boot (MeshCore + Meshtastic) for the Heltec V4. The V4 with the touch screen gets the same screen as the T-Deck. |
| 🗺️ **Offline street maps** | Every street in the lower 48 US states for the radio's SD card. No internet needed, ever. |

Built by Matthew Gleason with Claude.

<p>
<img src="docs/img/tdeck-chat.png" width="320" alt="T-Deck chat list">
<img src="docs/img/tdeck-contacts.png" width="320" alt="T-Deck contacts">
<img src="docs/img/tdeck-map.png" width="320" alt="T-Deck map with ping result">
</p>

<p>
<img src="docs/img/tdeck-contact-page.png" width="320" alt="A contact page on the T-Deck">
<img src="docs/img/tdeck-repeater-neighbors.png" width="320" alt="Repeater neighbors with distance">
<img src="docs/img/tdeck-tools.png" width="320" alt="Tools with the phone pairing PIN">
</p>
<p>
<img src="docs/img/app-contacts.png" width="240" alt="App: Contacts">
<img src="docs/img/app-add-contact.png" width="240" alt="App: add a contact">
<img src="docs/img/app-tools.png" width="240" alt="App: Tools">
<img src="docs/img/tdeck-theme-desert.png" width="320" alt="Desert theme">
</p>

---

## 👉 Start here

**New to all of this?** Follow the **[Getting started guide](docs/getting-started.md)**. It goes from "radio in the box" to "sending messages and mapping coverage", one step at a time.

Already know your way around? Jump straight to what you need:

| I want to… | Guide |
|---|---|
| Put Meshscout on my **T-Deck** | [Flashing](docs/flashing.md) → [Using the T-Deck](docs/tdeck.md) |
| Use the **phone app** | [The app](docs/app.md) |
| Put **street maps** on the SD card | [Maps](docs/maps.md) |
| Fix something that isn't working | [Troubleshooting](docs/troubleshooting.md) |
| See what changed in each build | [Changelog](CHANGELOG.md) |

All the files are on the **[Releases page](../../releases)**.

---

## What's tested and what isn't

| | Status |
|---|---|
| **MeshCore** (T-Deck screen, phone app, chat, contacts, coverage mapping, repeater tools) | ✅ Used every day and tested in the field |
| **Dual boot** (switching between MeshCore and Meshtastic on one radio) | ✅ Confirmed working both ways on the T-Deck |
| **Meshtastic side** (the Meshtastic half of a dual-boot radio, and Meshtastic in the app) | ⚠️ **Lightly tested.** Meshtastic isn't popular where this was built (southeast Wisconsin is mostly MeshCore), so there's been little to test against. The Meshtastic side is stock Meshtastic, and it boots, shows maps and works. Expect rough edges in the app's Meshtastic features. Reports welcome. |
| **Heltec V4** (dual boot) | ⚠️ Builds and boots, but gets much less real-world use than the T-Deck. |

---

## What you need

- **A radio**, one of:
  - **LilyGO T-Deck or T-Deck Plus** (915 MHz for the US): the full experience, with its own screen and keyboard. The Plus has GPS built in; the plain T-Deck needs the phone for location.
  - **Any MeshCore companion radio** (Heltec V3/V4, RAK WisBlock, T-Echo, T1000-E…) used with the **phone app**.
- **An Android phone** for the app (optional if you use a T-Deck on its own).
- **A computer with Chrome or Edge** and a **USB-C data cable** (not a charge-only one) to flash firmware.
- **A microSD card**, 32 GB or bigger, for offline maps (T-Deck / V4 TFT).

---

## File names tell you what to do

Every file says **which radio**, **which version** and **what to do with it**. For example:

| File | Means |
|---|---|
| `TDeck-DualBoot-v1.6-UPDATE-only-0x650000.bin` | T-Deck, dual boot, version 1.6. **Update only:** for a T-Deck that already runs Meshscout dual boot. Flash at `0x650000`, **don't erase**. Keeps settings and contacts. |
| `TDeck-DualBoot-v1.6-FULL-install-erase-first-0x0.bin` | **Full install:** first time, or coming from any other firmware. **Erase first**, then flash at `0x0`. Wipes the radio. |
| `TDeck-DualBoot-v1.6-Meshtastic-side-update-0x10000.bin` | Updates just the Meshtastic half. |
| `Heltec-V4-TFT-DualBoot-v1.6-…` / `Heltec-V4-DualBoot-v1.6-…` | The same files for the Heltec V4 with the touch screen / the regular V4. |
| `Meshscout-App-v1.6.apk` | The Android app. Newer versions install over older ones. |
| `…-debug.elf` | Developers only. Ignore it. |

**Already running Meshscout? Use the UPDATE-only file. Anything else? Use the FULL file.** [Flashing](docs/flashing.md) walks you through it.

> ⚠️ **Never** flash an UPDATE file at `0x0`, and never flash an UPDATE file right after erasing. The radio will keep rebooting. If that happens: erase, then flash the FULL file.

To check your version: **Tools → About** on the radio, or **Tools → About** in the app.

---

## Privacy and the internet

- Chats, contacts and coverage pings go **radio to radio**. Coverage data stays on your phone unless you export it.
- Anything that uses the internet is labeled in the app: **Live** (regional traffic feeds), the airport frequency download, and the app's map tiles.

## For developers

```
src/                 Android app (web code, bundled by build.mjs, wrapped by Capacitor)
android/             Android project
firmware/meshmap-ui/ The radio's screen (T-Deck, V4 TFT): added onto MeshCore at build time
firmware/*.py        Build-time patches: dual-boot layout, partition table, image merge
firmware/tools/      Map tile renderer + the whole-US render kit for your PC
.github/workflows/   Builds for the app, each firmware and regional maps (results go to Releases)
docs/                Guides
```

Every push to `main` builds the parts it touched (GitHub Actions) and posts them to Releases.

To build the app yourself: `npm install && npm run build && npx cap sync android && cd android && ./gradlew assembleRelease`. An APK you build yourself is signed with a different key, so uninstall the official app first. To build the firmware, follow the steps in `.github/workflows/` (each one checks out MeshCore, plus Meshtastic for dual boot, applies `firmware/*.py` and builds with PlatformIO).

## Credits

- **[MeshCore](https://github.com/meshcore-dev/MeshCore)** (MIT): the firmware the MeshCore side is built on.
- **[Meshtastic](https://github.com/meshtastic/firmware)** (GPL-3.0): the other half of the dual-boot images.
- **[meshcore.js](https://github.com/liamcottle/meshcore.js)** by Liam Cottle (MIT): the app's MeshCore connection.
- **Map data © [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors** (ODbL): the SD-card maps. If you share the maps, credit OpenStreetMap.
- App map tiles: Esri, HERE, Garmin, © OpenStreetMap contributors.
- [Leaflet](https://leafletjs.com) (BSD-2), [Capacitor](https://capacitorjs.com) (MIT), [OurAirports](https://ourairports.com) (public domain), DM Sans font (SIL OFL).

## License

GPL-3.0 (see [LICENSE](LICENSE)). You're free to use, change and share Meshscout. If you share a changed version, share its source too. The MeshCore parts stay under MeshCore's MIT license.
