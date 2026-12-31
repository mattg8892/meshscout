# Changelog

Newest first. Versions match the file names on the [Releases page](../../releases), e.g. `TDeck-DualBoot-v1.6-…`, `Heltec-V4-TFT-DualBoot-v1.6-…`, `Meshscout-App-v1.6.apk`. The T-Deck, the V4 and the app each count their own versions. Builds up to v1.5 used shorter names (`TDeck-dualboot-b5-…` = T-Deck v1.5).

**Updating?** If your radio already runs Meshscout, use the **UPDATE-only** file (no erase). See [Flashing](docs/flashing.md).

## 2026-12-30

**T-Deck v1.27 · V4 v1.27**
- Fixed: the back arrow sometimes opened a message's path instead of going back. A message (or a chat, contact or node row) scrolled up under the top bar still caught taps there. Now a row only responds where you can actually see it. This also covers the DMs, Channels, Rooms, Contacts and Nodes lists.

**T-Deck v1.26 · V4 v1.26**
- Fixed: direct message chats disappearing from the DM list. The radio keeps the last 64 messages, and a busy channel was pushing DMs out. Now the oldest channel message makes room first, so your DMs stay.

**T-Deck v1.25 · V4 v1.25**
- A direct message or room post that arrives more than once now shows once. Repeats happen when the sender resent it because its "delivered" confirmation got lost on a weak link. The sender still gets "delivered" as soon as one confirmation gets back. (The phone app already did this.)

**T-Deck v1.24 · V4 v1.24**
- Fixed: blank bubbles with "?" as the sender. The raw-bytes view showed these are messages with no text at all (0 bytes) that someone on the mesh is sending. They're now ignored instead of shown.

**T-Deck v1.23 · V4 v1.23**
- Fixed: v1.22 got stuck restarting at "Starting Bluetooth". The T-Deck has very little main memory free while Bluetooth starts, so the screen's memory is back to its v1.20 size, and the big contact lists now live in the extra (PSRAM) memory. Don't use v1.21 or v1.22.
- Keeps the raw-bytes view for blank messages and the Memory line on About.

**T-Deck v1.22 · V4 v1.22**
- Fixed: v1.21 got stuck restarting at "Starting radio". The bigger main-loop memory left too little for the radio and Bluetooth to start, so that change is undone. Don't use v1.21.

**T-Deck v1.21 · V4 v1.21** (fix attempt, being tested)
- Messages arriving blank, or with "?" as the sender. Likely cause: the screen's drawing task ran short of memory and overwrote the radio's copy of the message. Its memory is now larger, a big list no longer uses that memory, and the radio's main loop gets more too.
- If a message still arrives with nothing readable, its bubble shows the first raw bytes instead of being blank.
- Tools → About shows a Memory line (free memory and how close each task gets to running out).

## 2026-12-29

**T-Deck v1.20 · V4 v1.20**
- Room login: opening a room logs in by itself with the saved password (the one from your last good login). If you type a password while that's still trying, yours now replaces it. Before, what you typed was ignored until the automatic try gave up.
- Room login status says what it's doing: "Logging in via Racine Tower...", "Logging in through the whole mesh...", and when it gives up, which routes it tried.

**T-Deck v1.19 · V4 v1.19**
- Fixed: names with emoji showed as "?" (and a message that was only emoji showed as "?"). The screen can't draw emoji, so they're now left out: "🔥 Dave" shows as "Dave". A name or message made only of emoji shows as "(emoji)". Accented letters show as their plain letter (José → Jose).

**T-Deck v1.18 · V4 v1.18**
- The time now shows in the top bar, next to the app pill and battery. It updates every minute. If the clock isn't set yet you'll see the orange "clock?" pill there instead (tap it to set the clock).

**App v1.10**
- Listen list: Chicago / Kenosha / Racine / Milwaukee railroad channels (UP North, UP Milwaukee Sub, CPKC C&M, Union Station, Metra police), CTA "L" train channels, and Racine County police 154.755.

**T-Deck v1.15 · V4 v1.15 · App v1.9**
- **Messages retry the way the MeshCore app does:** if a DM or room post isn't confirmed, it's sent again up to 3 times (a short random wait between), and the last retry forgets the saved route and floods it through the whole mesh, which also learns the new route. You shouldn't need Route → Reset when you move around anymore.
- Room login: if there's no answer on the saved route, it forgets it and tries once through the mesh.

**T-Deck v1.14 · V4 v1.14**
- Map starts at about **1 mile** across; the closest view is about **½ mile** (zoom 13). A full map pack's zoom 14 is skipped: it was slow and not needed on this screen.
- **Tap a repeater or room** on the map to open its contact page.
- Light map: repeater and room names are dark with a white outline, so you can read them.

**T-Deck v1.13**
- Fix: the map's light / dark button now works with the normal (dark) map pack: the tiles turn light on the radio.

**Maps**
- New **Lite** map pack option (zoom 5–13, about 3 GB, closest view about ½ mile): smaller and quicker. The render kit's **Make-Lite-Maps.bat** makes it from a full render.
- Maps guide: what to do when each zip unzipped into its own folder.

## 2026-12-28

**T-Deck v1.12 · V4 v1.12**
- Fix: contacts past the first 120 didn't show up (in Contacts, Rooms, and names in DMs showed as "Direct"). The screen now lists all 350 the radio can hold.
- **Settings → Keyboard:** turn the **on-screen keyboard** off to type only on the real keyboard. Tapping a text box then opens a big typing view (Enter sends, Esc cancels).
- The **keyboard light** moved here from Display.

**App v1.8** (catching up with the radios)
- **Big map:** ⛶ on the map hides the top bar and tabs so the map fills the screen. Tap it again or press Back to leave.
- **Room servers: Admin log in** on the room's contact page (status, neighbors, settings, console).
- Message routes show full repeater names.

**T-Deck v1.10 · V4 v1.10**
- **Every page scrolls** (drag, or the trackball), so nothing is ever cut off the bottom. A thin bar on the right shows there's more.
- **Room servers: Admin log in** on the room's page. Log in with the admin password, then use Console (e.g. `advert`).
- **T-Deck keyboard light** (Display page, scroll down): On, Off, or When typing (on with a key press, off after 10 s). Alt+B still toggles it by hand.

**T-Deck v1.9 · V4 v1.9**
- Fix: the repeater **Neighbors** list (and the ping target list) now scrolls when you drag it.

**T-Deck v1.8 · V4 v1.8**
- **Big map:** a button in the map's bottom-left corner makes the map fill the screen (Ping and Auto float in the corner). Back / Esc or the button again to leave.
- Smaller GPS and ping-result labels on the map.
- Message path is now a numbered list, one repeater per line.
- Screen cleanup: no more cut-off or overlapping text. Contacts' bottom buttons no longer cover the list; long names wrap or use the full row; confirm pages wrap.
- Tools tiles renamed so they all fit: **My contact**, **Touch**, **Meshtastic**.
- Boot screen: removed the "photo this for Claude" line.


**T-Deck v1.7 · V4 v1.7**
- **Settings** (was Radio setup) with tabs: Radio · Contacts · Chat · Phone · Backup. Each page's ⚙ opens its own settings.
- Tap a message to see its **path** (the repeaters it came through).
- Contact page: **Route** with **Find** and **Reset**, and **Share nearby**.
- Contacts: **search** (🔍, or just type).
- Auto-add by type (people / repeaters / rooms / sensors), location in your adverts on/off, region (flood scope).
- Pairing PIN: new each restart, or a **fixed** one.
- **Back up / restore your key** on the SD card.
- **Message sound** with volume (T-Deck speaker). New, so tell us if it's too quiet or loud.
- Map: the All / Drive ping count now looks like a button.

**App v1.7**
- ⚙ on Chat and Contacts opens their settings.
- Auto-add by type; **key backup / restore** to a file.
- Contact page: **Find route**, **Reset route**, **Share nearby**.
- Map: **🧭** turns the map with the phone's compass.


**All parts: new, clearer file names and version numbers**
- Files now say the radio, the version and what to do, e.g. `TDeck-DualBoot-v1.6-UPDATE-only-0x650000.bin` and `…-FULL-install-erase-first-0x0.bin`.
- The radio and the app show the version as **v1.X** (Tools → About).
- The Heltec V4 release now has both boards: **Heltec-V4-TFT** (touch screen) and **Heltec-V4** (regular).
- Full start-to-finish guides in [docs/](docs/).

**T-Deck v1.5 · V4 v1.5**
- Phone pairing PIN shown on the Tools screen (before this, pairing a phone was impossible).

**App v1.5**
- **Log in** button on a repeater's contact page.

**T-Deck v1.4 · V4 v1.4**
- Map: the ping result sits at the top next to the GPS pill instead of in the middle of the map.
- Map: your dot becomes an arrow pointing the way you're heading while you move.
- Map: repeater pins and names get smaller as you zoom out (never disappear) and don't print on top of each other.
- SD maps (render kit): town names shrink as you zoom out. Maps need re-rendering to get this.

**T-Deck v1.3 · V4 v1.3 · App v1.4**
- **Contacts** replaces Nodes: People · Repeaters · Rooms · Heard, Select to delete several, ＋ to add (from Heard, by code, QR, advert).
- Chat is DMs · Channels · Rooms, each with its own unread count. Tap the name in a chat for their contact page.
- Contact pages have a clear red **Delete contact** button.
- Repeater Neighbors: names for heard nodes, distance from the repeater, scrolls to show them all.
- "Ask location" and tracking removed (they never worked reliably). Sending your location stays.
- New **Desert** theme (desert tan, coyote brown).
- Fix: the DM list could show "Direct" instead of the person's name.

**First public builds**
- About page (Tools → About) with version and credits on the radio and in the app.
- Everything before this lived in a private repo.
