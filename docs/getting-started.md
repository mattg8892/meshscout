# Getting started, step by step

This guide assumes you've never done this before. Go in order and don't skip steps. It takes about 30 minutes, plus a few hours if you want the offline street maps.

**Pick your path:**

- **[Path A: LilyGO T-Deck / T-Deck Plus](#path-a-lilygo-t-deck)**: the radio has its own screen and keyboard. The phone app is optional.
- **[Path B: Phone app + a MeshCore radio](#path-b-phone-app--a-meshcore-radio)**: a Heltec, RAK, T-Echo or similar that you control from your phone.

---

## First, a 60-second primer

- **MeshCore** and **Meshtastic** are two different "languages" for LoRa mesh radios. They **can't talk to each other**. Find out which one people near you use. Meshscout is built around **MeshCore**.
- **Repeaters** are radios on towers, roofs and hills that pass messages along. More repeaters within reach = more range.
- Every radio on a mesh must use the **same radio settings** (frequency, bandwidth, spreading factor). In the US/Canada that's the **USA/Canada** preset: **910.525 MHz, 62.5 kHz, SF 7, CR 5**. One wrong number and you'll hear nothing.
- **Adverts** are how radios introduce themselves. You'll **add a contact** after you hear their advert (or scan their QR code).

---

## Path A: LilyGO T-Deck

### A1. Pick which firmware you want

| Firmware | Choose it if… |
|---|---|
| **T-Deck dual-boot** (recommended) | You want MeshCore day to day, with the option to switch to Meshtastic. |
| **T-Deck (MeshCore only)** | You only ever want MeshCore. |

> ⚠️ The Meshtastic half is **lightly tested** (see the README). The MeshCore half and the switching itself are confirmed working.

### A2. Flash it

Follow **[Flashing](flashing.md)**. For a brand-new radio, use the **FULL-install-erase-first** file (erase, then flash at `0x0`). It takes about 2 minutes. Later updates use the **UPDATE-only** file, with no erase.

### A3. First boot

1. Unplug the T-Deck and plug it back in (or switch it off and on). You'll see the Meshscout splash, then **Home**.
2. **Touch setup:** if taps land in the wrong place, go to **Tools → Touch setup** and tap the targets.
3. **Trackball:** roll it to move the highlight, click it to press. You can switch between two trackball styles under **Tools → Controls**.

### A4. Set the radio up

1. **Tools → Radio setup.**
2. **Name:** what other people will see (for example your call sign or first name).
3. **Radio preset:** **USA/Canada**. In Tools, the Radio setup tile should then say *USA/Canada*, not *Custom*.
4. Leave TX power at its default unless you know you need less.

### A5. Say hello to the mesh

1. **Tools → Advert flood.** This tells the whole mesh you exist. Use it sparingly, about once when you set up and then only now and then.
2. Wait a few minutes. People and repeaters show up under **Contacts → Heard**.
3. Tap someone → **Add contact**. They move to **People**, **Repeaters** or **Rooms**.

### A6. Send your first message

1. **Chat → Channels → Public** to talk to everyone on the mesh, **or**
2. **Contacts → People →** tap someone → **Message** for a private message.
3. In a chat, a small **delivered** line under your message means it reached them.

### A7. Map your coverage

1. **Map.** The T-Deck Plus has GPS. Go outside and wait for the GPS pill to turn green ("GPS 9 sats").
2. Tap **Ping**. The pill at the top shows **"Listening…"**, then **"Heard by 3, best +6.5 dB"** (how many repeaters heard you, and how well).
3. Tap **Auto** to ping by itself as you drive or walk. Each dot is colored by how well you were heard.
4. Tap a dot to see its details or delete it.

### A8. Offline street maps (optional, recommended)

Follow **[Maps](maps.md)**. The short version: format a microSD card the right way (this matters), unzip the map files onto it and put it in the T-Deck.

### A9. Connect your phone (optional)

The T-Deck works as a normal MeshCore companion radio too.

1. On the T-Deck, open **Tools**. The **Phone PIN** is shown right on the screen.
2. In the Meshscout app (or the official MeshCore app), tap **Connect** and pick the T-Deck.
3. When Android asks, type the 6-digit PIN.

The PIN changes each time the T-Deck restarts, but once your phone is paired it stays paired.

Done. **[Using the T-Deck](tdeck.md)** covers every screen.

---

## Path B: Phone app + a MeshCore radio

### B1. Get MeshCore onto your radio

Your radio needs **MeshCore companion (Bluetooth)** firmware. The easiest way is the official MeshCore web flasher (https://flasher.meshcore.co.uk). Pick your radio and *Companion (BLE)*. If you have a **Heltec V4** and want dual boot, use **[Flashing](flashing.md)** instead.

### B2. Install the app

Follow **[The app](app.md)**: download `Meshscout-App-v1.X.apk` on your phone, open it and allow the install.

### B3. Connect

1. Open Meshscout → **Connect radio** → pick your radio.
2. Enter its Bluetooth PIN when asked. Radios **without** a screen usually use **123456**; radios **with** a screen show the PIN on it.

### B4. Set it up

1. **Tools → Settings → Radio** tab: set your **name** and the **USA/Canada** preset (910.525 / 62.5 / SF7 / CR5).
2. **Contacts → ＋ Add → Advert flood** to introduce yourself.

### B5. Chat, contacts, coverage

- **Contacts → Heard:** people and repeaters your radio has heard. Tap **+ Add**.
- **Chat:** DMs, Channels (Public to start) and Rooms.
- **Map:** tap **Start mapping**, then drive or walk. Your phone's GPS records where repeaters heard you.

That's it. **[The app](app.md)** has the details.

---

## Next steps

- Got a repeater of your own? Find it in **Contacts → Repeaters** → **Log in** (app or T-Deck) to see its status and neighbors and to change settings. Set its **advert interval** (minutes) to about **120** so nearby radios find it on their own.
- Something not working? **[Troubleshooting](troubleshooting.md)**.
