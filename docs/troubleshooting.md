# Troubleshooting

Find your problem, then try the fixes in order.

## Flashing

**The flasher can't find the radio / no port shows up**
1. Use a **data** USB-C cable. Many cables are charge-only; try another one.
2. Put the radio in **download mode**. T-Deck: hold the **trackball** down while plugging in USB, then let go. Heltec V4: hold **BOOT/PRG** while plugging in.
3. Use **Chrome or Edge** on a computer. Phones, Safari and Firefox can't flash.
4. Close anything else using the port (another flasher tab, Arduino, a serial monitor).

**The radio keeps restarting after flashing (boot loop)**
You probably flashed an **UPDATE** file at `0x0`, or an UPDATE file right after an erase. Fix: **Erase Flash**, then flash the **FULL** file at `0x0`.

**The screen stays dark after flashing**
Unplug it and plug it back in, or press reset. If you were in download mode, it needs a normal restart to run.

## Radio and mesh

**I hear nothing / nobody hears me**
1. Check the radio settings. Everyone near you must match exactly: **USA/Canada = 910.525 MHz · 62.5 kHz · SF 7 · CR 5**. On the T-Deck, the Settings tile in Tools should say *USA/Canada*.
2. Send an **Advert flood** (Tools), then wait a few minutes.
3. Get higher and clear of buildings. LoRa is line-of-sight. A window or a few feet of height makes a big difference.
4. Check the antenna is screwed on. Never transmit without one.

**A message says nothing / never shows "delivered"**
A delivery note only comes back if the message reached them **and** their reply made it back. Try again from somewhere higher, or check whether a repeater can reach both of you.

**I can see a repeater's traffic but can't log in or find it in Contacts**
Logging in needs the repeater's key, and a radio only learns that from the repeater's **advert**. On the repeater, set the advert interval (minutes) to about **120** so nearby radios pick it up, or send one advert from it (Console → `advert`).

**Contacts are filling up with strangers**
New contacts are added by hand by default. Check **Tools → Settings → Radio → Auto-add** in the app. Clear them out with **Contacts → Select → All → Delete**.

## T-Deck

**Taps land in the wrong place** → **Tools → Touch**.

**I can't pair my phone / it asks for a PIN** → The PIN is on the T-Deck's **Tools** screen ("Phone PIN"). It changes each time the T-Deck restarts, unless you set a fixed one in **Settings → Phone**.

**Messages to someone stopped going through** → Messages already retry 3 times, and the last try floods the whole mesh and learns a new route. If it still says no reply, they're probably out of range. You can also force it: their contact page → Route → **Reset**.

**I'm about to do a FULL install and don't want to lose my identity** → **Settings → Backup → Save key to SD card** first. After the install: **Restore key from SD card**.

**The map is blank or shows the wrong place**
1. Wait for a GPS fix outdoors. The GPS pill turns green.
2. Check the SD card is set up correctly (FAT32, 4 KB clusters, `maps/meshmap/` on it). See [Maps](maps.md).
3. Your area may be zoomed past what's on the card. Zoom out a step.

**I switched to Meshtastic by accident**
In Meshtastic: Settings → Reboot → **Switch to MeshCore**. Or turn it on and push the trackball in for 1 second while the screen flashes.

**The Meshtastic map sits on London**
That's Meshtastic's starting point before it has GPS. On its Home screen, long-press the location icon to turn GPS on, then go outside.

## App

**The app won't install over the old one**
Use the APK from this repo's Releases. A copy you built yourself is signed with a different key, so uninstall the old app first.

**Bluetooth won't connect**
1. Make sure no other app (like the MeshCore app) is connected to the radio.
2. Toggle the phone's Bluetooth off and on.
3. In Android's Bluetooth settings, **forget** the radio and connect again from Meshscout.

---

Still stuck? Open an issue on GitHub with your versions (Tools → About on the radio and in the app) and what you tried.
