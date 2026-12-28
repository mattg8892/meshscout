# Changelog

Newest first. Versions match the file names on the [Releases page](../../releases), e.g. `TDeck-DualBoot-v1.6-…`, `Heltec-V4-TFT-DualBoot-v1.6-…`, `Meshscout-App-v1.6.apk`. The T-Deck, the V4 and the app each count their own versions. Builds up to v1.5 used shorter names (`TDeck-dualboot-b5-…` = T-Deck v1.5).

**Updating?** If your radio already runs Meshscout, use the **UPDATE-only** file (no erase). See [Flashing](docs/flashing.md).

## 2026-12-28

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
