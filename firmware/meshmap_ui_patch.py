#!/usr/bin/env python3
"""MeshMap on-device UI for the Heltec V4 + TFT touch kit (run from a MeshCore
checkout, after spectrum_patch.py and dualboot_meshcore.py).
 - copies firmware/meshmap-ui into src/helpers/ui/meshmap
 - adds env heltec_v4_tft_meshmap_ui (MeshCore companion over BLE + our touch UI)
 - MyMesh hooks: every packet heard, and messages the phone sends, reach the UI
   (weak symbols, so other builds are unaffected)
 - keeps the fixed BLE PIN 123456 in this build instead of a random one per boot
"""
import os, shutil, sys
here = os.path.dirname(os.path.abspath(__file__))

def patch(path, old, new):
    s = open(path).read()
    if new in s: return
    if old not in s: sys.exit(f'anchor not found in {path}: {old[:60]!r}')
    open(path, 'w').write(s.replace(old, new, 1))

dst = 'src/helpers/ui/meshmap'
if os.path.isdir(dst): shutil.rmtree(dst)
shutil.copytree(os.path.join(here, 'meshmap-ui'), dst)

ini = 'variants/heltec_v4/platformio.ini'
if 'heltec_v4_tft_meshmap_ui' not in open(ini).read():
    with open(ini, 'a') as f:
        f.write('''

[env:heltec_v4_tft_meshmap_ui]
extends = heltec_v4_tft
build_flags =
  ${heltec_v4_tft.build_flags}
  -I src/helpers/ui/meshmap
  -D MESHMAP_UI=1
  -D ARDUINO_LOOP_STACK_SIZE=16384
  -D MESHMAP_RANDOM_PIN=0
  -D DISPLAY_CLASS=MeshMapTFT
  -D MAX_CONTACTS=350
  -D MAX_GROUP_CHANNELS=40
  -D BLE_PIN_CODE=123456
  -D AUTO_SHUTDOWN_MILLIVOLTS=3400
  -D OFFLINE_QUEUE_SIZE=256
build_src_filter = ${heltec_v4_tft.build_src_filter}
  +<helpers/ui/MomentaryButton.cpp>
  +<helpers/esp32/*.cpp>
  +<../examples/companion_radio/*.cpp>
  +<helpers/ui/meshmap>
lib_deps =
  ${heltec_v4_tft.lib_deps}
  densaugeo/base64 @ ~1.4.0
''')

# say so on screen if the radio doesn't start (stock firmware just freezes on "Loading...")
mp = 'examples/companion_radio/main.cpp'
m = open(mp).read()
if 'MESHMAP_UI_RADIOFAIL' not in m and '  if (!radio_init()) { halt(); }' in m:
    m = m.replace('  if (!radio_init()) { halt(); }', """  if (!radio_init()) {   // MESHMAP_UI_RADIOFAIL
  #if defined(MESHMAP_UI) && defined(DISPLAY_CLASS)
    if (disp) { disp->startFrame(); disp->drawTextCentered(disp->width() / 2, 28, "Radio failed to start"); disp->endFrame(); }
  #endif
    halt();
  }""", 1)
    open(mp, 'w').write(m)

# LilyGO T-Deck / T-Deck Plus: same UI, landscape above the hardware keyboard
ini = 'variants/lilygo_tdeck/platformio.ini'
if os.path.exists(ini) and 'LilyGo_TDeck_meshmap_ui' not in open(ini).read():
    with open(ini, 'a') as f:
        f.write('''

[env:LilyGo_TDeck_meshmap_ui]
extends = LilyGo_TDeck
build_flags =
  ${LilyGo_TDeck.build_flags}
  -I src/helpers/ui/meshmap
  -D MESHMAP_UI=1
  -D ARDUINO_LOOP_STACK_SIZE=16384
  -D MESHMAP_TDECK=1
  -D PIN_BOARD_SDA=18
  -D PIN_BOARD_SCL=8
  -D MESHMAP_RANDOM_PIN=0
  -D DISPLAY_CLASS=MeshMapTFT
  -D MAX_CONTACTS=350
  -D MAX_GROUP_CHANNELS=40
  -D BLE_PIN_CODE=123456
  -D AUTO_SHUTDOWN_MILLIVOLTS=3400
  -D OFFLINE_QUEUE_SIZE=256
build_src_filter = ${LilyGo_TDeck.build_src_filter}
  +<helpers/ui/MomentaryButton.cpp>
  +<helpers/esp32/*.cpp>
  +<../examples/companion_radio/*.cpp>
  +<helpers/ui/meshmap>
lib_deps =
  ${LilyGo_TDeck.lib_deps}
  densaugeo/base64 @ ~1.4.0
  bitbank2/PNGdec @ ^1.0.3
''')
# I2C: without PIN_BOARD_SDA/SCL (above) MeshCore first starts the bus on the chip's default
# pins (8/9: wrong for this board, and 9 is the radio's chip select). The later
# Wire.begin(18, 8) is then ignored, and every address in the sensor scan has to time out.

# the screen shares the radio's SPI bus: make that bus object visible to it
t = 'variants/lilygo_tdeck/target.cpp'
if os.path.exists(t):
    s2 = open(t).read()
    if 'static SPIClass spi;' in s2:
        open(t, 'w').write(s2.replace('static SPIClass spi;', 'SPIClass spi;   // shared with the MeshMap screen', 1))

# target.h picks the display header by board; ours comes in through UITask.h,
# but the ST7789 one must not be needed. It is only declarations, so leave it.

y = 'examples/companion_radio/MyMesh.cpp'
patch(y, '#include "MyMesh.h"\n', '''#include "MyMesh.h"
// MeshMap UI hooks (defined only in the meshmap-ui build)
void meshmapUiRx(float snr, float rssi, const uint8_t* raw, int len) __attribute__((weak));
void meshmapUiSent(uint8_t ch, const char* text, int len) __attribute__((weak));
void meshmapUiSentDM(const uint8_t* key, const char* text, uint32_t ack) __attribute__((weak));
int meshmapUiPings(uint16_t start, uint8_t* out) __attribute__((weak));
bool meshmapUiResponse(const ContactInfo& contact, const uint8_t* data, uint8_t len) __attribute__((weak));
bool meshmapUiCli(const ContactInfo& from, const char* text) __attribute__((weak));
void meshmapUiAuthor(const uint8_t* prefix4) __attribute__((weak));
void meshmapUiClockSet() __attribute__((weak));
''')
patch(y, 'void MyMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {\n',
      'void MyMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {\n  if (meshmapUiRx) meshmapUiRx(snr, rssi, raw, len);\n')
patch(y, '        result = sendMessage(*recipient, msg_timestamp, attempt, text, expected_ack, est_timeout);\n',
      '        result = sendMessage(*recipient, msg_timestamp, attempt, text, expected_ack, est_timeout);\n'
      '        if (meshmapUiSentDM && attempt == 0 && result != MSG_SEND_FAILED) meshmapUiSentDM(recipient->id.pub_key, text, expected_ack);\n')
patch(y, '      if (success && sendGroupMessage(msg_timestamp, channel.channel, _prefs.node_name, text, len - i)) {\n',
      '      if (success && sendGroupMessage(msg_timestamp, channel.channel, _prefs.node_name, text, len - i)) {\n'
      '        if (meshmapUiSent) meshmapUiSent(channel_idx, text, len - i);\n')

h = 'examples/companion_radio/MyMesh.h'
patch(h, '  void setListener(MeshEventListener* listener) { _listener = listener; }\n',
      '  void setListener(MeshEventListener* listener) { _listener = listener; }\n'
      '  void meshmapContactsChanged() { dirty_contacts_expiry = futureMillis(5000); }  // MeshMap UI added a contact: save soon\n'
      '  void meshmapSaveChannels() { saveChannels(); }\n')
patch(y, 'void MyMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {\n',
      'void meshmapMarkContactsDirty() { the_mesh.meshmapContactsChanged(); }  // MeshMap UI: save contacts soon\n'
      'void meshmapSaveChannelsNow() { the_mesh.meshmapSaveChannels(); }\n'
      'void MyMesh::logRxRaw(float snr, float rssi, const uint8_t raw[], int len) {\n')

# TFT kit: GPIO35 is the "35" button, not a TX LED. Don't drive it in the UI build.
b = 'src/helpers/ESP32Board.h'
s = open(b).read()
if 'MESHMAP_UI' not in s:
    s = s.replace('  #ifdef P_LORA_TX_LED\n    pinMode(P_LORA_TX_LED, OUTPUT);', '  #if defined(P_LORA_TX_LED) && !defined(MESHMAP_UI)\n    pinMode(P_LORA_TX_LED, OUTPUT);', 1)
    s = s.replace('#if defined(P_LORA_TX_LED)\n', '#if defined(P_LORA_TX_LED) && !defined(MESHMAP_UI)\n', 1)
    open(b, 'w').write(s)

patch(y, '  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {', '''  } else if (cmd_frame[0] == 0x72 && len >= 3) {   // MeshMap: pings made on the radio's own screen
    uint8_t reply[172];
    int n = meshmapUiPings ? meshmapUiPings(cmd_frame[1] | (cmd_frame[2] << 8), reply) : 0;
    if (n > 0) _serial->writeFrame(reply, n); else writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);
  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {''')

# the phone app setting the clock: also allowed backwards (a clock that ran ahead could never be fixed), and the screen knows it's right now
patch(y, '''    if (secs >= curr) {
      getRTCClock()->setCurrentTime(secs);
      writeOKFrame();''', '''    if (secs >= curr || curr - secs > 120) {   // MeshMap UI: a clock that ran ahead can be set back
      getRTCClock()->setCurrentTime(secs);
      if (meshmapUiClockSet) meshmapUiClockSet();
      writeOKFrame();''')

# room posts: tell the screen who wrote it (the 4-byte author prefix) just before the message itself
patch(y, '    _listener->onMessageRecv(pkt, from, txt_type, sender_timestamp, text);\n',
      '    if (meshmapUiAuthor) meshmapUiAuthor(txt_type == TXT_TYPE_SIGNED_PLAIN && extra_len >= 4 ? extra : nullptr);\n'
      '    _listener->onMessageRecv(pkt, from, txt_type, sender_timestamp, text);\n')

# replies to requests the screen made (login, status, neighbors, console) go to the screen
patch(y, 'void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {\n',
      'void MyMesh::onContactResponse(const ContactInfo &contact, const uint8_t *data, uint8_t len) {\n'
      '  if (meshmapUiResponse && meshmapUiResponse(contact, data, len)) return;   // asked by the MeshMap screen\n')
patch(y, 'void MyMesh::onCommandDataRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp, const char *text) {\n  markConnectionActive(from); // in case this is from a server, and we have a connection\n',
      'void MyMesh::onCommandDataRecv(const ContactInfo &from, mesh::Packet *pkt, uint32_t sender_timestamp, const char *text) {\n  markConnectionActive(from); // in case this is from a server, and we have a connection\n'
      '  if (meshmapUiCli && meshmapUiCli(from, text)) return;   // console reply for the MeshMap screen\n')

m = 'examples/companion_radio/main.cpp'
patch(m, '    if (disp != NULL && BLE_PIN_CODE == 123456) {',
      '#ifndef MESHMAP_RANDOM_PIN\n#define MESHMAP_RANDOM_PIN 1\n#endif\n    if (disp != NULL && BLE_PIN_CODE == 123456 && MESHMAP_RANDOM_PIN) {')

# T-Deck: Meshscout's boot screen from power-on instead of "Loading...", with a status per step
patch(m, 'void setup() {\n', """#ifdef MESHMAP_TDECK
bool meshmapBootStart();
void meshmapBootStatus(const char* what, int pct, bool alert = false);
#define MM_BOOT(what, pct) meshmapBootStatus(what, pct)
#else
#define MM_BOOT(what, pct)
#endif
void setup() {
""")
patch(m, """    disp = &display;
    disp->startFrame();
""", """    disp = &display;
  #ifdef MESHMAP_TDECK
    if (!meshmapBootStart()) {
  #endif
    disp->startFrame();
""")
patch(m, """    disp->drawTextCentered(disp->width() / 2, 28, "Loading...");
    disp->endFrame();
""", """    disp->drawTextCentered(disp->width() / 2, 28, "Loading...");
    disp->endFrame();
  #ifdef MESHMAP_TDECK
    }
    MM_BOOT("Starting radio...", 5);
  #endif
""")
patch(m, '    if (disp) { disp->startFrame(); disp->drawTextCentered(disp->width() / 2, 28, "Radio failed to start"); disp->endFrame(); }\n',
      """    #ifdef MESHMAP_TDECK
    meshmapBootStatus("Radio failed to start", 5, true);
    #else
    if (disp) { disp->startFrame(); disp->drawTextCentered(disp->width() / 2, 28, "Radio failed to start"); disp->endFrame(); }
    #endif
""")
if 'MESHMAP_DUALBOOT' not in open(m).read():   # the dual-boot build (Heltec V4) mounts storage its own way
  patch(m, '#elif defined(ESP32)\n  SPIFFS.begin(true);\n  store.begin();\n  the_mesh.begin();\n',
      """#elif defined(ESP32)
  MM_BOOT("Opening storage...", 12);
  SPIFFS.begin(true);
  store.begin();
  MM_BOOT("Loading contacts...", 20);
  the_mesh.begin();
""")
patch(m, '  char *prefix = BLE_NAME_PREFIX;\n', '  MM_BOOT("Starting Bluetooth...", 28);\n  char *prefix = BLE_NAME_PREFIX;\n')
patch(m, '  the_mesh.startInterface(interface_manager);\n  sensors.begin();\n',
      '  the_mesh.startInterface(interface_manager);\n  MM_BOOT("Starting GPS and sensors...", 36);\n  sensors.begin();\n  MM_BOOT("Loading settings...", 42);\n')
print('MeshMap UI patch applied')
