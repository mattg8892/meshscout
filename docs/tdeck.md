# Using the T-Deck

Every screen, what it does and how to get around. Works on the **T-Deck** and **T-Deck Plus**. The **Heltec V4 with the touch screen** runs the same screen.

## Getting around

| Do this | To |
|---|---|
| **Tap** the screen | Press a button, open a row |
| **Drag** up/down | Scroll a list |
| **Roll the trackball** | Move the highlight (style under **Tools → Controls**) |
| **Click the trackball** | Press the highlighted thing |
| **Double-click the trackball** | Send an advert to nearby radios |
| **Hold the trackball** | Lock the screen (screensaver or screen off). Press again to wake. |
| **Backspace** on the keyboard (with nothing typed) | Go back |
| **‹** at the top left | Go back. A chat always goes back to the chat list; a contact page opened from a chat goes back to that chat. |

The bar along the top shows your radio's name, the time, **app** (green when the phone app is connected) and the battery. If the clock isn't set you'll see an orange **clock?** instead of the time; tap it to set the clock.

The bar along the bottom: **Home · Chat · Map · Contacts · Tools**. The red number on Chat is your total unread messages.

**⚙ on each page** opens that page's settings: Home → Display, Chat → Chat settings, Contacts → Contacts settings, Map → map settings. **Tools → Settings** has all of them. Every page scrolls: if something looks cut off, drag up.

Anything easy to hit by accident (rotating the screen, switching firmware, deleting) asks **"Are you sure?"** first.

---

## Home

Your radio at a glance: battery, GPS, recent messages and a live traffic monitor showing what the radio is hearing.

## Chat

<img src="img/tdeck-chat.png" width="320" alt="Chat list"> <img src="img/tdeck-thread.png" width="320" alt="A chat">

- **DMs · Channels · Rooms**, each with its own unread count.
- **Channels → Public** is everyone on the mesh. Join others with **＋** (for example `#test`).
- In a chat:
  - **Tap the name** at the top to open their contact page.
  - **📍** sends your location (needs a GPS fix). They get a card they can tap to see you on their map.
  - **delivered** under your message means it reached them.
  - **Tap a message** someone sent to see its **path**: the repeaters it came through, numbered in order. Names show when the radio knows which repeater it was; otherwise you see its 2-letter ID in grey.

## Map

<img src="img/tdeck-map.png" width="320" alt="Map">

- **GPS pill** (top left): tap to turn GPS on or off. It shows the number of satellites.
- **Ping result** (next to the GPS pill): "Listening…", then "Heard by N, best ±dB".
- **Ping** sends one coverage ping. **Auto** pings by itself as you move, starting with a ping right away.
- **All: N / Drive: N** (bottom): tap to switch between all your pings and **this drive only**. Turning on Auto starts a new drive.
- **Side buttons:** zoom in/out, center on me, light/dark map, map settings.
- **Tap a repeater or room pin** to open its contact page (Back returns to the map).
- **Zoom:** starts at about 1 mile across; the closest view is about ½ mile.
- **Big map** (button in the bottom-left corner): the map fills the whole screen. Ping and Auto float in the corner. Tap the button again, or press Back / Esc, to go back. The top bar, battery and counts are hidden while it's on.
- **Your dot** turns into an **arrow** pointing the way you're going while you move. The T-Deck has no compass, so standing still it's a dot.
- **Repeaters** with a location show as purple pins. They get smaller as you zoom out so they don't crowd the map, but never disappear.
- **People's pins** (a shared location): tap one for **Info** or **Delete**. Pins stay until that person sends a newer location.
- **Tap a ping dot** for its details and **Delete**.
- With an SD card of [offline maps](maps.md), you get real streets down to zoom 14.

## Contacts

<img src="img/tdeck-contacts.png" width="320" alt="Contacts"> <img src="img/tdeck-contact-page.png" width="320" alt="A contact page">

- **People · Repeaters · Rooms:** contacts saved on your radio. Repeaters and rooms you've heard nearby show here too.
- **Heard:** nodes your radio heard but you haven't added. Tap **+Add**.
- **🔍 Search** (bottom left), or just start typing on the keyboard.
- **Opening a room** logs in by itself if you've logged in there before (it remembers the password). The line above the password box says what it's doing. To use a different password, just type it and press Enter.
- **Room login won't go through?** Check the top bar first: if it says **clock?**, set the clock. Rooms and repeaters ignore logins from a radio whose clock is wrong.
- **Room servers:** their page has **Admin log in**. Use the admin password, then the Console tab (for example `advert` to send an advert from the room).
- **Tap anyone** to open their page: location and distance, last heard, ID, **Route** (with **Find** and **Reset**), **Share nearby** (sends them to radios in range), and buttons:
  - People: **Map · Message · Send loc · Delete**
  - Repeaters: **View on map · Log in · Ping target · Delete contact**
  - Rooms: **View on map · Open room · Delete contact**
- **Select** (bottom): tick several, then **Delete N**. **All** selects everything on that tab.
- **＋** (bottom right):

<img src="img/tdeck-add-contact.png" width="320" alt="Add a contact"> <img src="img/tdeck-select-delete.png" width="320" alt="Select and delete">

| Option | What it does |
|---|---|
| From Heard | Jumps to the Heard tab |
| Type their code | Their 64-character key, then a name |
| Show my QR code | They scan it with their app to add you |
| Advert nearby / Advert flood | Tell radios you're here (nearby only, or the whole mesh) |

New contacts are **added by hand** by default, so your list doesn't fill up with every node in range.

### Repeaters you run

Open the repeater → **Log in** with its admin password:

- **Status:** battery, uptime, noise floor, airtime, packet counts.
- **Neighbors:** other repeaters it hears directly, with signal, age and distance. **Find now** asks it to look again.
- **Console:** type repeater commands (`ver`, `advert`, `set …`).

<img src="img/tdeck-repeater-neighbors.png" width="320" alt="Repeater neighbors">

> **Can't find a repeater you're standing next to?** Logging in needs its key, and a radio only learns that from the repeater's advert. On your repeater, set the advert interval to about **120 minutes** so nearby radios pick it up on their own.

## Tools

<img src="img/tdeck-tools.png" width="320" alt="Tools">

| Tile | What it does |
|---|---|
| Advert here / Advert flood | Announce yourself nearby / across the mesh |
| Display | Brightness and screensaver |
| My contact | Your QR code |
| Controls / Touch | Trackball style. To recalibrate the touch screen: **Tools → Controls → Touch screen setup** (button at the bottom) |
| Meshtastic | Restart into Meshtastic (dual-boot radios; asks first) |
| **Settings** | Five tabs: **Radio** (name, preset, power, path hash size) · **Contacts** (auto-add by type, location in your adverts) · **Chat** (message sound and volume, region / flood scope) · **Phone** (pairing PIN: new each restart, or fixed) · **Backup** (save / restore your key on the SD card) · **Keyboard** (on-screen keyboard on, or keyboard only; keyboard light: On / Off / When typing) |
| Rotate | Pick which way up the screen is |
| Theme | Default, Night, Neon, Kirby, Military, Survivalist, Teal, Desert |
| **Phone PIN** | The Bluetooth PIN for pairing your phone, always shown |
| About | Version, credits, link to this page |

<img src="img/tdeck-about.png" width="320" alt="About"> <img src="img/tdeck-theme-desert.png" width="320" alt="Desert theme">

## Dual boot: MeshCore ⇄ Meshtastic

- **To Meshtastic:** Tools → **Meshtastic** → **Switch**.
- **Back to MeshCore:** in Meshtastic, Settings → Reboot → **Switch to MeshCore**. Or turn the T-Deck on and, while the screen flashes (the first ~4 seconds), push the trackball in for 1 second.
- Each side keeps its own settings, contacts and keys.
- **Meshtastic GPS:** on its Home screen, long-press the location icon to turn GPS on. Until it gets a fix, its map sits on London.

> ⚠️ The Meshtastic side is stock Meshtastic and is **lightly tested** (Meshtastic isn't common where this was built).
