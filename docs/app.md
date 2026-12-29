# The Meshscout app (Android)

## Install

1. On your phone, open the **[Releases page](../../../releases)** and find the newest **Meshscout app v1.X**. It's the one marked **Latest**.
2. Tap **Meshscout-App-v1.X.apk** to download it.
3. Open the downloaded file. If Android asks, allow your browser to **install unknown apps**.
4. Open Meshscout → **Connect radio** → pick your radio. Enter its Bluetooth PIN when asked: **123456** for radios without a screen; radios with a screen (like the T-Deck, under **Tools**) show it.

**Updates:** download the newer APK and open it. It installs over the old one, and your data stays.

**Which version am I on?** Tools → About.

> ⚠️ The app also works with **Meshtastic** radios, but that side is **lightly tested** (Meshtastic isn't common where this was built). MeshCore is the main, well-tested path.

## The bottom bar

**Home · Chat · Map · Contacts · Tools**. Android's back button and swipe-back always go **up one level**: a chat goes back to the chat list, a Tools page goes back to Tools, and so on.

### Home
Your radio, battery, what it's hearing, and recent messages.

### Chat
- **DMs · Channels · Rooms**, each with its own unread count. One search box searches the tab you're on.
- **Channels → Public** is everyone on the mesh. **＋** joins a channel (for example `#test`).
- In a chat:
  - **Tap the name** at the top to open their contact page. Close it to land back in the chat.
  - **📍** sends your phone's location. They get a card they can tap to see you on their map.

### Map
**🧭** turns the map with your phone (compass), like Google Maps. Tap it again for north-up.

**⛶ Big map** hides the top bar and tabs so the map fills the screen. Tap it again, or press Back, to leave.

Tap **Start mapping**, then drive or walk. Meshscout pings on a private channel and records which repeaters heard you, and how well, at each spot. The map becomes a **coverage heatmap**. **Drives** (in Tools) keeps each trip.

### Contacts

<img src="img/app-contacts.png" width="300" alt="Contacts"> <img src="img/app-add-contact.png" width="300" alt="Add a contact">

- **People · Repeaters · Rooms:** contacts saved on your radio, nearest first.
- **Heard:** adverts your radio picked up. Tap **+ Add**.
- **⚙** next to the tabs opens Contacts settings (auto-add by type).
- **Tap someone** for their page:
  - People: **Message**, **Show on map**, **Find route**, **Reset route**, **Share nearby**, **Delete contact**
  - Room servers: also **Admin log in** (use the admin password; the Console tab can send `advert`)
  - Repeaters: **Log in** (status, neighbors, settings, console), **Show on map**, **Delete contact**
- **☑ Select:** tick several, then **Delete N** (it asks twice).
- **＋ Add:**
  - **From Heard**
  - **Scan or paste their code:** a QR code (scan with your phone camera, then choose Meshscout), a meshcore:// link or a 64-character key
  - **Show my QR code**
  - **Advert nearby**
  - **Advert flood**
- **Repeaters tab:** also has **My repeaters**, where you star your own to manage, ping or find them, plus a list of every known repeater location used for coverage mapping.

New contacts are **added by hand** by default, so your list doesn't fill up with every node in range. You can change this with **Auto-add contacts** in **Tools → Settings → Radio**.

### Tools

<img src="img/app-tools.png" width="300" alt="Tools">

| | |
|---|---|
| **Advert** | Tell radios you're here |
| **Live** 🌐 | Regional mesh traffic from internet feeds (labeled; needs internet) |
| **Waterfall** | What your radio hears, as it happens |
| **Drives** | Your mapping trips |
| **Share contact** | Your QR code |
| **Settings** | App options, and the **Radio** tab: name, preset, power, auto-add by type, path hash size, region, **key backup / restore**, switching firmware on dual-boot radios |
| **Ham / Prep** | Reference pages |
| **Theme** | Default, Night, Neon, Kirby, Military, Survivalist, Desert |
| **About** | Version, credits, link to this page |

## Privacy

Chats go radio to radio. Coverage data stays on your phone unless you export it. Anything that uses the internet is labeled.
