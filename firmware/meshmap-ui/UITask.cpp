#include "UITask.h"
#include "sd_tiles.h"
#include <esp_attr.h>
#include <esp_system.h>
#include <esp_heap_caps.h>
#include "splash.h"
#include <functional>

// Crash breadcrumbs: kept in RTC memory through a crash reboot, shown on the next start
RTC_NOINIT_ATTR static char g_stageUI[28];
RTC_NOINIT_ATTR static char g_stageRender[28];
RTC_NOINIT_ATTR static uint32_t g_stageMagic;
#define MM_STAGE_MAGIC 0x4D4D5354
static inline void stageUI(const char* s) { strncpy(g_stageUI, s, sizeof(g_stageUI) - 1); g_stageUI[sizeof(g_stageUI) - 1] = 0; }
void meshmapStageRender(const char* s) { strncpy(g_stageRender, s, sizeof(g_stageRender) - 1); g_stageRender[sizeof(g_stageRender) - 1] = 0; }
#include <helpers/TxtDataHelpers.h>
#include "target.h"
#include <SPIFFS.h>
#include <Utils.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <helpers/IdentityStore.h>
#include <SD.h>
#if defined(MESHMAP_TDECK)
#include <driver/i2s.h>
#endif

static UITask* g_ui = nullptr;
static MMSplash s_splash;

#ifdef MESHMAP_TDECK
// The Matrix boot screen from the first moment the display is up. MeshCore's own startup
// (radio, storage, contacts, Bluetooth, sensors) blocks core 1, so this part is animated by a
// small task on core 0. UITask::begin() ends the task and carries on with the same picture.
// Sharing the SPI bus with the radio is safe: both sides use SPI transactions (locked).
// The task's stack is the size the screen task needs later, so its freed block fits that one.
static uint16_t* s_bootMem = nullptr;
static MMFrameBuffer* s_bootFb = nullptr;
static volatile bool s_bootStop = false;
static SemaphoreHandle_t s_bootDone = nullptr;
static const char* s_bootWhat = nullptr;
static uint32_t s_bootAt = 0;

static void bootSplashTask(void*) {
  while (!s_bootStop) {
    s_splash.frame(*s_bootFb, millis());
    display.push(s_bootMem, 320, 240);
    vTaskDelay(pdMS_TO_TICKS(25));
  }
  xSemaphoreGive(s_bootDone);
  vTaskDelete(NULL);
}
static void bootTime() {      // how long the last startup step took, on the serial port
  if (s_bootWhat) Serial.printf("[boot] %s: %u ms\n", s_bootWhat, (unsigned)(millis() - s_bootAt));
  s_bootWhat = nullptr;
}
void meshmapBootStatus(const char* what, int pct, bool alert) {   // called from the patched main.cpp
  bootTime();
  s_bootWhat = what; s_bootAt = millis();
  s_splash.setStatus(what, alert);
  s_splash.progress = pct;
}
bool meshmapBootStart() {     // false: no memory or no task, the caller shows plain text instead
  s_bootMem = (uint16_t*)ps_malloc(320 * 240 * 2);
  if (!s_bootMem) return false;
  s_bootFb = new MMFrameBuffer(320, 240, s_bootMem);
  s_bootDone = xSemaphoreCreateBinary();
  s_splash.begin(320, 240);
  if (!s_bootDone || xTaskCreatePinnedToCore(bootSplashTask, "mmboot", 12288, NULL, 1, NULL, 0) != pdPASS) {
    delete s_bootFb; s_bootFb = nullptr;      // the frame memory is kept for the UI
    return false;
  }
  return true;
}
static bool bootSplashEnd() {               // true if it was running
  bootTime();
  if (!s_bootFb) return false;
  s_bootStop = true;
  xSemaphoreTake(s_bootDone, portMAX_DELAY);
  delete s_bootFb; s_bootFb = nullptr;
  delay(20);                                // let core 0's idle task free the stack
  return true;
}
#endif
static MMModel g_model;
static MMSettings g_settings;
static int16_t g_lastSnr4 = 0;

// Called from the patched MyMesh (weak symbols there, so other builds don't need these)
void meshmapUiRx(float snr, float rssi, const uint8_t* raw, int len) { if (g_ui) g_ui->onRxRaw(snr, rssi, raw, len); }
void meshmapUiSent(uint8_t ch, const char* text, int len) { if (g_ui) g_ui->onPhoneSent(ch, nullptr, text, len); }
void meshmapUiSentDM(const uint8_t* key, const char* text, uint32_t ack) { if (g_ui) { g_ui->onPhoneSent(-1, key, text, strlen(text)); g_ui->noteDmAck(ack); } }
void meshmapMarkContactsDirty();   // in the patched MyMesh.cpp
bool meshmapUiResponse(const ContactInfo& c, const uint8_t* d, uint8_t len) { return g_ui ? g_ui->onRepResponse(c, d, len) : false; }
bool meshmapUiCli(const ContactInfo& from, const char* text) { return g_ui ? g_ui->onRepCli(from, text) : false; }
void meshmapUiAuthor(const uint8_t* prefix4) { if (g_ui) g_ui->setAuthor(prefix4); }   // room post: who wrote it
void meshmapUiClockSet() { if (g_ui) g_ui->clockSet(); }   // the phone app set the clock

// Companion command 0x72 (from the phone app): screen pings, oldest first, 8 per frame.
// reply: 0x72, total u16, start u16, count u8, then per ping:
//   ts u32, lat i32, lon i32 (deg x 1e6), heard u8, best snr x4 i8, key len u8, key[4]
int meshmapUiPings(uint16_t start, uint8_t* out) {
  MMModel& m = g_model;
  int total = m.nPings, n = 0, i = 8;
  out[0] = 0x72; out[1] = total & 0xFF; out[2] = total >> 8; out[3] = start & 0xFF; out[4] = start >> 8;
  for (int k = start; k < total && n < 8; k++, n++) {
    MMPing& p = m.ping(total - 1 - k);
    memcpy(&out[i - 2], &p.ts, 4); memcpy(&out[i + 2], &p.lat, 4); memcpy(&out[i + 6], &p.lon, 4);
    out[i + 10] = p.heard; out[i + 11] = (uint8_t)p.bestSnr4; out[i + 12] = p.bestKeyLen; memcpy(&out[i + 13], p.bestKey, 4);
    i += 19;
  }
  out[5] = n;
  return 6 + n * 19;
}
void meshmapSaveChannelsNow();
#define CLOCK_VALID 1735689600UL
static const uint8_t PUBLIC_PSK[16] = {0x8B,0x33,0x87,0xE9,0xC5,0xCD,0xEA,0x6A,0xC9,0xE5,0xED,0xBA,0xA1,0x15,0xCD,0x72};   // 2025-01-01: anything earlier means the clock was never set

#define SETTINGS_FILE "/mmui.bin"
#define SETTINGS_MAGIC 0x4D4D5503
struct SavedSettings {
  uint32_t magic;
  uint8_t swap, bright; uint16_t sleepS;
  float ax, bx, ay, by;
  uint8_t rot;               // TFT rotation: 0/2 portrait, 1/3 landscape
  uint8_t theme;             // theme number (sits in old padding, so old files still load)
  uint8_t mapLight;          // also old padding
  uint8_t heat;              // low 4 bits: spread step + 1, high 4: join step + 1 (0 = default)
};
static_assert(sizeof(SavedSettings) == 28, "settings file size must not change (old files would stop loading)");
#ifndef MAX_LORA_TX_POWER
  #define MAX_LORA_TX_POWER 22   // SX1262
#endif
#ifdef MESHMAP_TDECK
  #define MM_DEFAULT_ROT 3   // landscape above the keyboard
#else
  #define MM_DEFAULT_ROT 2   // V4 TFT kit: portrait
#endif
static SavedSettings g_saved = {SETTINGS_MAGIC, 1, 80, 60, -1.0f, 319.0f, -1.0f, 239.0f, MM_DEFAULT_ROT};
static bool g_haveCal = false;

// Copy text, dropping anything the fonts can't draw (emoji, accents) to '?'
// Text from the radio is UTF-8. The screen fonts are plain ASCII: accented letters become their plain
// letter (é -> e), emoji and other symbols are dropped (they used to show as "?"). Spaces left behind
// are tidied up, and something made only of emoji shows as "(emoji)".
static void cleanText(char* dst, int cap, const char* src, int len = -1) {
  static const char L1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
  int j = 0; bool any = false;
  for (int i = 0; src[i] && (len < 0 || i < len) && j < cap - 1; i++) {
    unsigned char c = (unsigned char)src[i];
    char o = 0;
    if (c >= 32 && c < 127) o = c;
    else if (c == '\n' || c == '\t') o = ' ';
    else if (c == 0xC3 && src[i + 1] && (len < 0 || i + 1 < len)) {   // Latin-1 letters
      unsigned char d = (unsigned char)src[i + 1];
      if (d >= 0x80 && d <= 0xBF) { o = L1[d - 0x80]; i++; }
    }
    if (c >= 0x80) any = true;
    if (!o) continue;                                  // emoji, symbols, the rest of a UTF-8 character
    if (o == ' ' && (j == 0 || dst[j - 1] == ' ')) continue;   // no leading or doubled spaces
    dst[j++] = o;
  }
  while (j > 0 && dst[j - 1] == ' ') j--;
  dst[j] = 0;
  if (!j && any && cap > 8) strcpy(dst, "(emoji)");
}

// Debug: a message that comes in with nothing readable shows its first raw bytes instead of a
// blank bubble, so we can see what the radio actually got.
static void blankDebug(char* dst, int cap, const char* raw) {
  if (dst[0]) return;
  const uint8_t* b = (const uint8_t*)raw;
  int n = snprintf(dst, cap, "(blank, %d bytes:", (int)strlen(raw));
  for (int i = 0; i < 10 && n < cap - 4; i++) n += snprintf(dst + n, cap - n, " %02X", b[i]);
  if (n < cap - 2) snprintf(dst + n, cap - n, ")");
}

static void loadSettings2();
static uint8_t g_addDefaulted = 0;   // contacts default to "add manually" once, on the first start of this firmware
void UITask::loadSettings() {
  File f = SPIFFS.open(SETTINGS_FILE, "r");
  if (f) {
    SavedSettings s;
    if (f.read((uint8_t*)&s, sizeof(s)) == sizeof(s) && s.magic == SETTINGS_MAGIC) { g_saved = s; g_haveCal = true; }
    f.close();
  }
  g_settings.bright = g_saved.bright ? g_saved.bright : 80;
  mmSetTheme(g_saved.theme < mmThemeCount() ? g_saved.theme : 0);
  g_settings.sleepS = g_saved.sleepS;
  g_settings.mapLight = g_saved.mapLight == 1;
  loadSettings2();
  { int sp = (g_saved.heat & 15) - 1, jn = (g_saved.heat >> 4) - 1;
    g_settings.spreadIdx = sp >= 0 && sp < MM_N_SPREAD ? sp : 2; g_settings.joinIdx = jn >= 0 && jn < MM_N_JOIN ? jn : 3; }
}

#define SETTINGS2_FILE "/mmset2.bin"
static void dropJoinedFound(BaseChatMesh* mesh);
struct Settings2 { uint32_t magic; uint8_t spotKeep, spotIdx, saverKind, saverIdx; uint8_t target[6]; uint8_t r2[6]; };   // was spare bytes: old files read as saver off, any target
static void loadSettings2() {
  File f = SPIFFS.open(SETTINGS2_FILE, "r");
  if (!f) return;
  Settings2 s2;
  if (f.read((uint8_t*)&s2, sizeof(s2)) == sizeof(s2) && s2.magic == 0x4D533202) {
    g_settings.spotKeep = s2.spotKeep <= 10 ? s2.spotKeep : 4; g_settings.spotIdx = s2.spotIdx < MM_N_SPOT ? s2.spotIdx : 2;
    g_settings.saverKind = s2.saverKind <= 6 ? s2.saverKind : 0; g_settings.saverIdx = s2.saverIdx < MM_N_SAVER ? s2.saverIdx : 1;
    memcpy(g_model.target, s2.target, 6);
    g_settings.ballMode = s2.r2[0] == 1 ? 1 : 0; g_settings.suggest = s2.r2[1] != 1;
    if (s2.r2[4] >= 1 && s2.r2[4] <= 3) g_settings.kbLight = s2.r2[4] - 1;   // 0 = never set: "when typing"
    if (s2.r2[5] == 2) g_settings.osk = false;   // 0 = never set: on-screen keyboard on
    g_addDefaulted = s2.r2[2] == 0xA1;
    if (s2.r2[3] & 0x80) { g_model.alertOn = !(s2.r2[3] & 0x40); int v = s2.r2[3] & 15; g_model.alertVol = v >= 1 && v <= 10 ? v : 6; }
  }
  f.close();
}
static void saveSettings2() {
  Settings2 s2; memset(&s2, 0, sizeof(s2));
  s2.magic = 0x4D533202; s2.spotKeep = g_settings.spotKeep; s2.spotIdx = g_settings.spotIdx;
  s2.saverKind = g_settings.saverKind; s2.saverIdx = g_settings.saverIdx; memcpy(s2.target, g_model.target, 6);
  s2.r2[0] = g_settings.ballMode; s2.r2[1] = g_settings.suggest ? 0 : 1; s2.r2[2] = g_addDefaulted ? 0xA1 : 0;
  s2.r2[3] = 0x80 | (g_model.alertOn ? 0 : 0x40) | (g_model.alertVol & 15);
  s2.r2[4] = g_settings.kbLight + 1;
  s2.r2[5] = g_settings.osk ? 1 : 2;
  File f = SPIFFS.open(SETTINGS2_FILE, "w");
  if (f) { f.write((const uint8_t*)&s2, sizeof(s2)); f.close(); }
}

void UITask::saveSettings() {
  saveSettings2();
  g_saved.magic = SETTINGS_MAGIC;
  g_saved.bright = g_settings.bright;
  g_saved.sleepS = g_settings.sleepS;
  g_saved.mapLight = g_settings.mapLight ? 1 : 0;
  g_saved.heat = (uint8_t)((g_settings.spreadIdx + 1) | ((g_settings.joinIdx + 1) << 4));
  File f = SPIFFS.open(SETTINGS_FILE, "w");
  if (f) { f.write((const uint8_t*)&g_saved, sizeof(g_saved)); f.close(); }
}

void UITask::begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs, MultiSerialInterface* serial,
                   BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date) {
  _display = display;
  _tft = (MeshMapTFT*)display;
  _sensors = sensors;
  _interfaceManager = serial;
  _node_prefs = node_prefs;
  the_mesh = mesh;
  _ble_pin = ble_pin;
  g_ui = this;

#if defined(PIN_USER_BTN)
  user_btn.begin();
#endif
  loadSettings();
  loadPings();
  loadNames();
  loadPins();
  loadTracked();
  loadPass();
  snprintf(g_model.version, sizeof(g_model.version), "%s", ver ? ver : "");
#ifdef MESHMAP_DUALBOOT
  g_model.dualBoot = true;
#endif

  bool early = false;            // boot screen already running since power-on
#ifdef MESHMAP_TDECK
  early = bootSplashEnd();
  _fbmem = s_bootMem;            // same frame memory
#endif
  if (!_fbmem) _fbmem = (uint16_t*)ps_malloc(320 * 240 * 2);
  if (!_fbmem) _fbmem = (uint16_t*)malloc(320 * 240 * 2);
  if (_fbmem) {
    _fb = new MMFrameBuffer(320, 240, _fbmem);
    _view = new MMView(*_fb, g_model, g_settings);
  } else if (_tft) {
    _tft->tft().fillScreen(0);
    _tft->tft().setCursor(10, 100);
    _tft->tft().print("No memory for UI");
  }
#ifdef MESHMAP_TDECK
  if ((g_saved.rot & 3) == 1) g_saved.rot = 3;   // early T-Deck builds saved the upside-down landscape
#endif
  // Matrix boot screen: drawn on this core between startup steps (no extra task, no extra RAM)
  MMFrameBuffer* sfb = nullptr;
  if (_tft && _fbmem) {
    bool portrait = (g_saved.rot & 1) == 0;
    g_model.rot = g_saved.rot & 3;
    _tft->setRotation(g_saved.rot & 3);
    sfb = new MMFrameBuffer(portrait ? 240 : 320, portrait ? 320 : 240, _fbmem);
    if (early && !portrait) s_splash.step = 5;            // keep the rain and the bar going where they are
    else s_splash.begin(sfb->width(), sfb->height());
  }
  auto splashRun = [&](uint32_t dur) {      // animate for dur ms (always at least one frame)
    if (!sfb) return;
    uint32_t t0 = millis();
    do {
      s_splash.frame(*sfb, millis());
      _tft->push(_fbmem, sfb->width(), sfb->height());
      delay(8);
    } while (millis() - t0 < dur);
  };
  int bootY = 60;
  if (_tft && !sfb) {   // no buffer: plain text steps
    _tft->tft().fillRect(0, 0, 320, 56, 0);
    _tft->tft().setTextSize(3); _tft->tft().setTextColor(0x07FF);
    _tft->tft().setCursor(78, 16); _tft->tft().print("Meshscout");
  }
  auto bootStep = [&](const char* what) {
    if (!_tft) return;
    if (sfb) {
      s_splash.setStatus(what);
      s_splash.progress = s_splash.progress + s_splash.step > 90 ? 90 : s_splash.progress + s_splash.step;
      splashRun(180);
      return;
    }
    _tft->tft().fillRect(0, bootY, 320, 18, 0);
    _tft->tft().setTextSize(1); _tft->tft().setTextColor(0xFFFF);
    _tft->tft().setCursor(10, bootY + 5); _tft->tft().print(what);
    bootY += 16; if (bootY > 220) bootY = 60;
  };
  auto bootAlert = [&](const char* what) {    // crash report lines: orange, kept on screen
    if (sfb) { s_splash.addLine(what); splashRun(30); } else bootStep(what);
  };
  {
    esp_reset_reason_t why = esp_reset_reason();
    static const char* const WHY[] = {"unknown", "power on", "external pin", "software restart", "CRASH (panic)",
      "interrupt watchdog", "task watchdog", "other watchdog", "deep sleep wake", "BROWNOUT (power dip)", "SDIO", "USB", "JTAG"};
    {
      char b[64]; snprintf(b, sizeof(b), "Restart reason: %s (%d)", (int)why < 13 ? WHY[(int)why] : "?", (int)why);
      bootStep(b);
    }
    if (g_stageMagic == MM_STAGE_MAGIC && why != ESP_RST_POWERON && why != ESP_RST_DEEPSLEEP) {
      char b[96];
      g_stageUI[sizeof(g_stageUI) - 1] = 0; g_stageRender[sizeof(g_stageRender) - 1] = 0;
      if (sfb) s_splash.setStatus("LAST START DID NOT FINISH CLEANLY", true);
      bootAlert("LAST START DID NOT FINISH CLEANLY");
      snprintf(b, sizeof(b), "main: %s", g_stageUI); bootAlert(b);
      snprintf(b, sizeof(b), "screen: %s", g_stageRender); bootAlert(b);
      if (sfb) splashRun(6000); else delay(6000);
    }
    g_stageMagic = MM_STAGE_MAGIC; stageUI("begin"); meshmapStageRender("not started");
  }
  bootStep("Radio OK. Loading messages...");
  loadMsgs();
#if defined(MESHMAP_DUALBOOT) && !defined(MESHMAP_TDECK)   // GPIO35 is PSRAM on the T-Deck
  pinMode(35, INPUT_PULLUP);   // TFT kit "35" button: hold 3 s = switch to Meshtastic
#endif
  bootStep("Touch..."); stageUI("touch begin");
  _touch.begin();
#ifdef MESHMAP_TDECK
  bootStep(_touch.ok ? "Touch found." : "No touch answer (trackball works for setup)");
#endif
#ifdef MESHMAP_TDECK
  bootStep("Keyboard..."); stageUI("keyboard begin");
  _keys.beginKeyboard();
  bootStep(_keys.ok ? "Keyboard found. Trackball..." : "No keyboard answer. Trackball...");
  if (_view) _view->hwNav = true;
  _keys.beginBall();
  bootStep("SD card..."); stageUI("sd begin");
  {
    static SDTiles s_tiles;
    if (s_tiles.begin()) { if (_view) _view->tiles = &s_tiles; g_model.zoom = 1; }   // street map: start one step out (about 1 mile)
    g_model.sdOk = s_tiles.cardOk;   // Settings > Backup saves the key there
    if (s_tiles.cardOk) { int n = mmHistLoad(g_model); char hb[48]; snprintf(hb, sizeof(hb), "Ping log: %d pings on SD", n); bootStep(hb); }
    else snprintf(g_model.mapNote, sizeof(g_model.mapNote), "%s", !s_tiles.cardOk ? "SD not readable: built-in map" : "No /maps on SD: built-in map");
    bootStep(s_tiles.status);
  }
  // the SD library may shut the shared SPI bus down when there's no card: make sure it's up for the screen and radio
  spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);
  { char b[64]; snprintf(b, sizeof(b), "Starting screen... (free RAM %u KB)", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024)); bootStep(b); }
  stageUI("begin done");
#endif
  loadCandidates();
  if (sfb) {   // finish the bar, then fade out into the app
    s_splash.setStatus("MESH READY");
    s_splash.progress = 100; splashRun(700);
    for (int f = 0; f <= 255; f += 32) { s_splash.fade = f; splashRun(1); }
    delete sfb; sfb = nullptr;
  }
  if (_tft) { _tft->turnOn(); _tft->setBrightness(g_settings.bright); _tft->setRotation(g_saved.rot & 3); }
  if (_view) _view->setOrientation((g_saved.rot & 1) == 0);
  sync();
  if (_view && !g_haveCal && _touch.ok) { _view->screen = SCR_CAL; _view->calStep = 0; }   // no touch panel: skip setup
  _lastInput = millis();
  _lock = xSemaphoreCreateMutex();
  _pushLock = xSemaphoreCreateMutex();
  setCpuFrequencyMhz(240);   // the stock V4 build runs at 80 MHz: far too slow for a touch UI
  if (_view) {
    // the screen draws on the other core; if there isn't room for that task, draw here instead
    const uint32_t stacks[2] = {12288, 8192};   // as v1.20: memory is tight while Bluetooth starts
    for (int k = 0; k < 2 && !_renderTaskH; k++)
      if (xTaskCreatePinnedToCore(renderTask, "mmui", stacks[k], this, 1, &_renderTaskH, 0) != pdPASS) _renderTaskH = nullptr;
    if (!_renderTaskH) bootStep("No room for screen task: drawing inline");
  }
}

void UITask::mapTouch(int rx, int ry, int& x, int& y) {
  float a = g_saved.swap ? ry : rx, b = g_saved.swap ? rx : ry;
  x = (int)(g_saved.ax * a + g_saved.bx);
  y = (int)(g_saved.ay * b + g_saved.by);
  int mw = _fb ? _fb->width() - 1 : 319, mh = _fb ? _fb->height() - 1 : 239;
  if (x < 0) x = 0;
  if (x > mw) x = mw;
  if (y < 0) y = 0;
  if (y > mh) y = mh;
}

void UITask::wake() {
  _lastInput = millis();
  if (!_screenOn || (_view && _view->saver)) _wakeReq = true;   // backlight / screensaver handled in loop(), under the UI lock
  _dirty = true;
}
// a short two-note chime on the T-Deck's speaker (I2S, MAX98357A). Other boards: nothing.
void UITask::chime(uint8_t vol) {
#if defined(MESHMAP_TDECK)
  static bool ready = false;
  const int rate = 16000;
  if (!ready) {
    i2s_config_t cfg = {};
    cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX); cfg.sample_rate = rate; cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT; cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.dma_buf_count = 4; cfg.dma_buf_len = 256; cfg.tx_desc_auto_clear = true;
    i2s_pin_config_t pins = {}; pins.mck_io_num = I2S_PIN_NO_CHANGE; pins.bck_io_num = 7; pins.ws_io_num = 5; pins.data_out_num = 6; pins.data_in_num = I2S_PIN_NO_CHANGE;
    if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK || i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) return;
    ready = true;
  }
  const float amp = 600.0f * vol;   // volume 1-10
  static int16_t buf[256];
  const float notes[2] = {1318.5f, 1760.0f};   // E6 then A6
  for (int k = 0; k < 2; k++) {
    const int total = rate * 90 / 1000;
    for (int done = 0; done < total; ) {
      int n = total - done > 256 ? 256 : total - done;
      for (int i = 0; i < n; i++) {
        int t = done + i; float env = t < 160 ? t / 160.0f : (total - t < 400 ? (total - t) / 400.0f : 1.0f);
        buf[i] = (int16_t)(amp * env * sinf(6.2831853f * notes[k] * t / rate));
      }
      size_t w = 0; i2s_write(I2S_NUM_0, buf, n * 2, &w, pdMS_TO_TICKS(100));
      done += n;
    }
  }
  i2s_zero_dma_buffer(I2S_NUM_0);
#else
  (void)vol;
#endif
}
void UITask::wakeMsg() {
  if (g_model.alertOn) chime(g_model.alertVol);
  if (_view && _view->saver && _screenOn) { _dirty = true; return; }   // the screensaver shows it (Mesh status), and keeps running
  wake();
}
// screensaver on: dim the backlight to about a third. Off: back to the normal brightness.
void UITask::setSaver(bool on) {
  if (!_view || _view->saver == on) return;
  _view->saver = on;
  if (on) _view->saverStart = millis();
  xSemaphoreTake(_pushLock, portMAX_DELAY);
  if (_tft) { int b = on ? g_settings.bright * 35 / 100 : g_settings.bright; _tft->setBrightness(b < 8 ? 8 : b); }
  xSemaphoreGive(_pushLock);
  _dirty = true;
}

void UITask::sync() {
  MMModel& m = g_model;
  m.nowMs = millis();
  if (_node_prefs) {
    snprintf(m.nodeName, sizeof(m.nodeName), "%s", _node_prefs->node_name);
    m.freq = _node_prefs->freq; m.bw = _node_prefs->bw; m.sf = _node_prefs->sf; m.cr = _node_prefs->cr;
    m.txPower = _node_prefs->tx_power_dbm;
    m.hashMode = _node_prefs->path_hash_mode;
    m.autoAdd = (_node_prefs->manual_add_contacts & 1) ? ((_node_prefs->autoadd_config >> 1) & 15) : 15;   // MeshCore bits 2/4/8/16 -> people/repeaters/rooms/sensors
    m.advLoc = _node_prefs->advert_loc_policy != ADVERT_LOC_NONE;
    snprintf(m.scopeName, sizeof(m.scopeName), "%s", _node_prefs->default_scope_name);
    m.pinFixed = _node_prefs->ble_pin != 0; m.fixedPin = _node_prefs->ble_pin;
  }
  m.blePin = _ble_pin;
  if (the_mesh) memcpy(m.pubKey, the_mesh->self_id.pub_key, 32);
  if (m.hasTarget() && !m.targetName[0]) nameFor(m.target, 6, m.targetName, sizeof(m.targetName));
  // Clock: at power-on the radio only guesses (from its saved contacts, i.e. when it was last on).
  // It's confirmed once the phone sets it (seen as a jump we didn't make) or the GPS has a fix.
  if (the_mesh) {
    mesh::RTCClock* rtc = the_mesh->getRTCClock();
    uint32_t now = rtc->getCurrentTime(), ms = millis();
    if (_clkLastEpoch) {
      int32_t drift = (int32_t)(now - _clkLastEpoch) - (int32_t)((ms - _clkLastMs) / 1000);
      if ((drift > 30 || drift < -30) && now > CLOCK_VALID) _clockSure = true;   // the phone app (or GPS) just set it
    }
#if ENV_INCLUDE_GPS
    LocationProvider* lp = _sensors ? _sensors->getLocationProvider() : NULL;
    long off = 0;
    if (lp && gpsEnabled() && lp->getClockOffset(off)) {
      if ((off > 30 || off < -30) && lp->applyTimeNow()) now = rtc->getCurrentTime();
      _clockSure = true;
    }
#endif
    _clkLastEpoch = now; _clkLastMs = ms;
  }
  m.clockOk = the_mesh ? (the_mesh->getRTCClock()->getCurrentTime() > CLOCK_VALID && _clockSure) : true;
  m.nowEpoch = the_mesh ? the_mesh->getRTCClock()->getCurrentTime() : 0;
  { static uint32_t lastMin = 0; if (m.nowEpoch / 60 != lastMin) { lastMin = m.nowEpoch / 60; _dirty = true; } }   // top-bar clock ticks over
  bool ph = _interfaceManager ? hasConnection() : false;
  if (ph != m.phone) { m.phone = ph; _dirty = true; }
  // channels on the radio
  if (the_mesh) {
    int n = 0;
    m.hasPublic = false;
    for (int i = 0; i < MM_MAX_CHANS; i++) {
      ChannelDetails cd;
      if (!the_mesh->getChannel(i, cd)) break;
      if (!cd.name[0]) continue;
      if (!memcmp(cd.channel.secret, PUBLIC_PSK, 16)) m.hasPublic = true;
      if (!strcmp(cd.name, "MeshMap")) { _mapIdx = i; _mapHash = cd.channel.hash[0]; continue; }  // ping channel: hidden
      m.chans[n].idx = i;
      cleanText(m.chans[n].name, sizeof(m.chans[n].name), cd.name);
      n++;
    }
    m.nChans = n;
    if (m.nFound) dropJoinedFound(the_mesh);
    m.hasMapChannel = _mapIdx >= 0;
  }
#if ENV_INCLUDE_GPS
  LocationProvider* loc = _sensors ? _sensors->getLocationProvider() : NULL;
  m.gpsAvail = loc != NULL;
  m.gpsOn = gpsEnabled();
  if (loc) {
    LocationProvider::LastFix f = loc->getLastFix();
    m.sats = (uint8_t)loc->satellitesCount();
    m.gpsFix = m.gpsOn && f.valid && (millis() - f.acquiredAt) < 60000;
    if (f.valid) { m.lat = f.latitude; m.lon = f.longitude; }
  }
#endif
}

static float distM(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2) {
  float dy = (la2 - la1) / 1e6f * 110540.0f;
  float dx = (lo2 - lo1) / 1e6f * 111320.0f * cosf(la1 / 1e6f * 0.0174533f);
  return sqrtf(dx * dx + dy * dy);
}

bool UITask::gpsEnabled() {
  if (!_sensors) return false;
  int num = _sensors->getNumSettings();
  for (int i = 0; i < num; i++)
    if (!strcmp(_sensors->getSettingName(i), "gps")) return !strcmp(_sensors->getSettingValue(i), "1");
  return false;
}

void UITask::setGps(bool on) {
#if ENV_INCLUDE_GPS
  if (!_sensors || !_node_prefs) return;
  _node_prefs->getGpsPrefs()->setGpsEnabled(*_sensors, on);
  the_mesh->savePrefs();
#endif
}


#define NAMES_FILE "/mmnames.bin"
#define NAMES_MAGIC 0x4D4D4E01
#define MM_MAX_NAMES 300
struct MMNameEnt { uint8_t key[6]; char name[24]; uint32_t seen; };
static MMNameEnt* g_names = nullptr;
static int g_nNames = 0;
static uint32_t g_nameTick = 0;   // bumps on every advert; oldest tick is evicted first

static bool namesReady() {
  if (g_names) return true;
#ifdef BOARD_HAS_PSRAM
  g_names = (MMNameEnt*)ps_malloc(sizeof(MMNameEnt) * MM_MAX_NAMES);
#endif
  if (!g_names) g_names = (MMNameEnt*)malloc(sizeof(MMNameEnt) * MM_MAX_NAMES);
  return g_names != nullptr;
}

void UITask::loadNames() {
  if (!namesReady()) return;
  g_nNames = 0;
  File f = SPIFFS.open(NAMES_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == NAMES_MAGIC && f.read((uint8_t*)&n, 4) == 4 && n >= 0 && n <= MM_MAX_NAMES
      && f.read((uint8_t*)g_names, sizeof(MMNameEnt) * n) == (int)(sizeof(MMNameEnt) * n)) {
    g_nNames = n;
    for (int i = 0; i < n; i++) { g_names[i].name[23] = 0; if (g_names[i].seen > g_nameTick) g_nameTick = g_names[i].seen; }
  }
  f.close();
}

void UITask::saveNames() {
  if (!g_names) return;
  File f = SPIFFS.open(NAMES_FILE, "w");
  if (!f) return;
  uint32_t magic = NAMES_MAGIC; int32_t n = g_nNames;
  f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4);
  f.write((uint8_t*)g_names, sizeof(MMNameEnt) * n);
  f.close();
}

void UITask::noteName(const uint8_t* key, const char* name) {
  if (!namesReady() || !name || !name[0]) return;
  char clean[24]; cleanText(clean, sizeof(clean), name);
  if (!clean[0]) return;
  int slot = -1;
  for (int i = 0; i < g_nNames; i++) if (!memcmp(g_names[i].key, key, 6)) { slot = i; break; }
  if (slot >= 0) {
    g_names[slot].seen = ++g_nameTick;           // not worth a flash write on its own
    if (strcmp(g_names[slot].name, clean)) { strcpy(g_names[slot].name, clean); _namesDirtyAt = millis() | 1; }
    return;
  }
  if (g_nNames < MM_MAX_NAMES) slot = g_nNames++;
  else { slot = 0; for (int i = 1; i < g_nNames; i++) if (g_names[i].seen < g_names[slot].seen) slot = i; }
  memcpy(g_names[slot].key, key, 6);
  strcpy(g_names[slot].name, clean);
  g_names[slot].seen = ++g_nameTick;
  _namesDirtyAt = millis() | 1;
}

// Contacts first, then the name book. A short key (1-4 byte ping/path hash) only counts if exactly one name matches.
bool UITask::nameFor(const uint8_t* key, int keyLen, char* out, int outLen) {
  if (keyLen > 6) keyLen = 6;
  if (keyLen < 1) return false;
  ContactInfo* c = the_mesh->lookupContactByPubKey(key, keyLen);
  if (c && c->name[0]) { cleanText(out, outLen, c->name); return true; }
  if (!g_names) return false;
  int hit = -1;
  for (int i = 0; i < g_nNames; i++) if (!memcmp(g_names[i].key, key, keyLen)) {
    if (hit >= 0 && strcmp(g_names[hit].name, g_names[i].name)) return false;   // ambiguous
    hit = i;
  }
  if (hit < 0) return false;
  cleanText(out, outLen, g_names[hit].name);
  return true;
}

#define PASS_FILE "/mmpass.bin"
#define PASS_MAGIC 0x4D4D5301
#define MM_MAX_PASS 16
struct MMPassEnt { uint8_t key[6]; char pass[32]; };
static MMPassEnt g_pass[MM_MAX_PASS];
static int g_nPass = 0;
void UITask::loadPass() {
  g_nPass = 0;
  File f = SPIFFS.open(PASS_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == PASS_MAGIC && f.read((uint8_t*)&n, 4) == 4 && n >= 0 && n <= MM_MAX_PASS
      && f.read((uint8_t*)g_pass, sizeof(MMPassEnt) * n) == (int)(sizeof(MMPassEnt) * n)) {
    g_nPass = n;
    for (int i = 0; i < n; i++) g_pass[i].pass[31] = 0;
  }
  f.close();
}
void UITask::savePassFile() {
  File f = SPIFFS.open(PASS_FILE, "w");
  if (!f) return;
  uint32_t magic = PASS_MAGIC; int32_t n = g_nPass;
  f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4); f.write((uint8_t*)g_pass, sizeof(MMPassEnt) * n);
  f.close();
}
const char* UITask::savedPass(const uint8_t* key) {
  for (int i = 0; i < g_nPass; i++) if (!memcmp(g_pass[i].key, key, 6)) return g_pass[i].pass;
  return nullptr;
}
void UITask::setSavedPass(const uint8_t* key, const char* pass) {   // pass null = forget
  int slot = -1;
  for (int i = 0; i < g_nPass; i++) if (!memcmp(g_pass[i].key, key, 6)) slot = i;
  if (!pass) {
    if (slot < 0) return;
    memmove(&g_pass[slot], &g_pass[slot + 1], sizeof(MMPassEnt) * (g_nPass - slot - 1)); g_nPass--;
  } else {
    if (slot >= 0 && !strcmp(g_pass[slot].pass, pass)) return;
    if (slot < 0) {
      if (g_nPass < MM_MAX_PASS) slot = g_nPass++;
      else { memmove(&g_pass[0], &g_pass[1], sizeof(MMPassEnt) * (MM_MAX_PASS - 1)); slot = MM_MAX_PASS - 1; }   // drop the oldest
    }
    memcpy(g_pass[slot].key, key, 6); snprintf(g_pass[slot].pass, sizeof(g_pass[slot].pass), "%s", pass);
  }
  savePassFile();
}

#define PINS_FILE "/mmpins.bin"
#define PINS_MAGIC 0x4D4D5001
void UITask::loadPins() {
  g_model.nPins = 0;
  File f = SPIFFS.open(PINS_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == PINS_MAGIC && f.read((uint8_t*)&n, 4) == 4 && n >= 0 && n <= MM_MAX_PINS
      && f.read((uint8_t*)g_model.pins, 6 * n) == 6 * n) g_model.nPins = n;
  f.close();
}
void UITask::savePins() {
  File f = SPIFFS.open(PINS_FILE, "w");
  if (!f) return;
  uint32_t magic = PINS_MAGIC; int32_t n = g_model.nPins;
  f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4); f.write((uint8_t*)g_model.pins, 6 * n);
  f.close();
}

#define PINGS_FILE "/mmpings.bin"
#define PINGS_MAGIC 0x4D4D5002
void UITask::loadPings() {
  File f = SPIFFS.open(PINGS_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0, head = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == PINGS_MAGIC && f.read((uint8_t*)&n, 4) == 4 && f.read((uint8_t*)&head, 4) == 4
      && n >= 0 && n <= MM_MAX_PINGS && head >= 0 && head < MM_MAX_PINGS
      && f.read((uint8_t*)g_model.pings, sizeof(g_model.pings)) == sizeof(g_model.pings)) {
    g_model.nPings = n; g_model.pingHead = head;
    uint32_t now = millis();
    for (int i = 0; i < MM_MAX_PINGS; i++) g_model.pings[i].ms = now;   // times don't survive a reboot
  } else { g_model.nPings = 0; g_model.pingHead = 0; }
  f.close();
}

void UITask::savePings() {
  File f = SPIFFS.open(PINGS_FILE, "w");
  if (!f) return;
  uint32_t magic = PINGS_MAGIC; int32_t n = g_model.nPings, head = g_model.pingHead;
  f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4); f.write((uint8_t*)&head, 4);
  f.write((uint8_t*)g_model.pings, sizeof(g_model.pings));
  f.close();
}

void UITask::addHeard(const uint8_t* key, int keyLen, int16_t snr4) {
  if (keyLen > 8) keyLen = 8;
  for (int i = 0; i < _nHeard; i++) {
    int l = keyLen < _heard[i].keyLen ? keyLen : _heard[i].keyLen;
    if (!memcmp(_heard[i].key, key, l)) {
      if (snr4 > _heard[i].snr4) _heard[i].snr4 = snr4;
      if (keyLen > _heard[i].keyLen) { memcpy(_heard[i].key, key, keyLen); _heard[i].keyLen = keyLen; }
      return;
    }
  }
  if (_nHeard >= 16) return;
  memcpy(_heard[_nHeard].key, key, keyLen); _heard[_nHeard].keyLen = keyLen; _heard[_nHeard].snr4 = snr4;
  _nHeard++;
  g_model.liveHeard = _nHeard;
  _dirty = true;
}

// The phone app makes a private "MeshMap" channel for pings. A radio that never met the
// app (fresh install) has none, so make one the same way: random key, first free slot.
bool UITask::addChannel(const char* name, const uint8_t* secret16) {
  for (int i = 0; i < MM_MAX_CHANS; i++) {
    ChannelDetails cd;
    if (!the_mesh->getChannel(i, cd)) break;
    if (cd.name[0] && !memcmp(cd.channel.secret, secret16, 16)) { _view->toast("Already on this radio"); return false; }
  }
  for (int i = 0; i < MM_MAX_CHANS; i++) {
    ChannelDetails cd;
    if (!the_mesh->getChannel(i, cd)) break;
    bool empty = !cd.name[0];
    for (int k = 0; k < 16 && empty; k++) if (cd.channel.secret[k]) empty = false;
    if (!empty) continue;
    memset(&cd, 0, sizeof(cd));
    snprintf(cd.name, sizeof(cd.name), "%s", name);
    memcpy(cd.channel.secret, secret16, 16);
    if (!the_mesh->setChannel(i, cd)) return false;
    meshmapSaveChannelsNow();
    sync();
    _view->openConv(false, i, nullptr);
    char t[48]; snprintf(t, sizeof(t), "Joined %s", name); _view->toast(t);
    return true;
  }
  _view->toast("No free channel slot");
  return false;
}

bool UITask::ensureMapChannel() {
  if (_mapIdx >= 0) return true;
  for (int i = 0; i < MM_MAX_CHANS; i++) {
    ChannelDetails cd;
    if (!the_mesh->getChannel(i, cd)) break;
    bool empty = !cd.name[0];
    for (int k = 0; k < 16 && empty; k++) if (cd.channel.secret[k]) empty = false;
    if (!empty) continue;
    memset(&cd, 0, sizeof(cd));
    strcpy(cd.name, "MeshMap");
    the_mesh->getRNG()->random(cd.channel.secret, 16);
    if (!the_mesh->setChannel(i, cd)) return false;
    meshmapSaveChannelsNow();
    the_mesh->getChannel(i, cd);
    _mapIdx = i; _mapHash = cd.channel.hash[0];
    g_model.hasMapChannel = true;
    return true;
  }
  return false;
}

void UITask::startPing() {
  MMModel& m = g_model;
  if (m.pinging || !the_mesh) return;
  if (!m.gpsFix) { if (_view) _view->toast(m.gpsOn ? "Waiting for GPS fix" : "Turn GPS on first"); return; }
  _nHeard = 0; m.liveHeard = 0; _pktsInPing = 0; _ctrlInPing = 0; _sentOk = false;
  ensureMapChannel();
  the_mesh->getRNG()->random(_pingTag, 4);
  // 1) "map lat,lon" on the MeshMap channel (same as the phone app): repeats tell us who heard it
  if (_mapIdx >= 0) {
    ChannelDetails cd;
    if (the_mesh->getChannel(_mapIdx, cd)) {
      char t[48];
      snprintf(t, sizeof(t), "map %.4f,%.4f", m.lat / 1e6, m.lon / 1e6);
      _sentOk = the_mesh->sendGroupMessage(the_mesh->getRTCClock()->getCurrentTimeUnique(), cd.channel, _node_prefs->node_name, t, strlen(t));
    }
  }
  // 2) zero-hop discover: repeaters that hear us answer with their key and our SNR
  // (the zero-hop discover follows 3 s later from loop(), so it can't talk over the repeats)
  _discoverAt = millis() + 3000;
  m.pinging = true; m.pingStartMs = millis();
  _lastPingMs = m.pingStartMs; _lastPingLat = m.lat; _lastPingLon = m.lon;
  m.lastPingMs = _lastPingMs; m.lastPingLat = m.lat; m.lastPingLon = m.lon;
  _dirty = true;
}

// remove pings from the 200-ping memory ring (keeps order), for delete and the per-spot limit
static void ringRemoveIf(MMModel& m, const std::function<bool(const MMPing&, int)>& drop) {
  static MMPing keep[MM_MAX_PINGS]; int n = 0;
  for (int i = m.nPings - 1; i >= 0; i--) { MMPing& q = m.ping(i); if (!drop(q, i)) keep[n++] = q; }   // oldest first
  m.nPings = 0; m.pingHead = 0;
  for (int i = 0; i < n; i++) m.addPing(keep[i]);
}
static bool nearM(int32_t la1, int32_t lo1, int32_t la2, int32_t lo2, float r) {
  float dy = (la1 - la2) / 1e6f * 110540.0f, dx = (lo1 - lo2) / 1e6f * 111320.0f * cosf(la1 / 1e6f * 0.0174533f);
  return dx * dx + dy * dy <= r * r;
}

void UITask::finishPing() {
  MMModel& m = g_model;
  m.pinging = false;
  MMPing p; memset(&p, 0, sizeof(p));
  p.lat = _lastPingLat; p.lon = _lastPingLon; p.ms = millis(); p.heard = _nHeard;
  { uint32_t t = the_mesh->getRTCClock()->getCurrentTime(); p.ts = t > CLOCK_VALID ? t : 0; }
  int best = -1, others = _nHeard;
  if (m.hasTarget()) {   // mapping one repeater: heard means heard by it
    for (int i = 0; i < _nHeard; i++) { int l = _heard[i].keyLen < 6 ? _heard[i].keyLen : 6; if (l && !memcmp(_heard[i].key, m.target, l)) best = i; }
    p.heard = best >= 0 ? 1 : 0;
  } else
  for (int i = 0; i < _nHeard; i++) if (best < 0 || _heard[i].snr4 > _heard[best].snr4) best = i;
  if (best >= 0) {
    p.bestSnr4 = _heard[best].snr4 > 127 ? 127 : _heard[best].snr4 < -128 ? -128 : _heard[best].snr4;
    p.bestKeyLen = _heard[best].keyLen > 4 ? 4 : _heard[best].keyLen;
    memcpy(p.bestKey, _heard[best].key, p.bestKeyLen);
    if (!nameFor(_heard[best].key, _heard[best].keyLen, p.best, sizeof(p.best)))
      snprintf(p.best, sizeof(p.best), "%02X%02X", _heard[best].key[0], _heard[best].keyLen > 1 ? _heard[best].key[1] : 0);
    if (m.hasTarget()) snprintf(m.lastResult, sizeof(m.lastResult), "Heard by %s %+.1f dB", p.best, p.bestSnr4 / 4.0f);
    else snprintf(m.lastResult, sizeof(m.lastResult), "Heard %d: %s %+.1f dB", _nHeard, p.best, p.bestSnr4 / 4.0f);
  } else if (m.hasTarget()) snprintf(m.lastResult, sizeof(m.lastResult), "Not heard by %s (%d others)", m.targetName[0] ? m.targetName : "target", others);
  else snprintf(m.lastResult, sizeof(m.lastResult), "Not heard: %d pkts, %d replies%s", _pktsInPing, _ctrlInPing, _sentOk ? "" : ", SEND FAILED");
  // per-spot limit: keep the newest (spotKeep - 1) old pings around this one, then add it
  if (g_settings.spotKeep > 0) {
    float r = MM_SPOT_FT[g_settings.spotIdx < MM_N_SPOT ? g_settings.spotIdx : 2] / 3.28084f;
    int keepOld = g_settings.spotKeep - 1, seen = 0;
    // newest first through the ring: count the close ones, drop past keepOld
    static uint8_t dropMark[MM_MAX_PINGS]; memset(dropMark, 0, sizeof(dropMark));
    for (int i = 0; i < m.nPings; i++) { MMPing& q = m.ping(i); if (nearM(q.lat, q.lon, p.lat, p.lon, r)) { if (seen < keepOld) seen++; else dropMark[i] = 1; } }
    ringRemoveIf(m, [&](const MMPing&, int i) { return dropMark[i] != 0; });
#ifdef MESHMAP_TDECK
    mmHistThin(m, p.lat, p.lon, keepOld, r);
#endif
  }
  m.addPing(p);
#ifdef MESHMAP_TDECK
  mmHistAppend(m, p);     // every ping, forever, on the SD card
#endif
  savePings();
  if (_view) _view->toast(p.heard ? "Heard!" : "Not heard");
  _dirty = true;
}

void UITask::onControlDataRecv(const mesh::Packet* pkt) {
  if (!g_model.pinging || pkt->payload_len < 14) return;
  if ((pkt->payload[0] & 0xF0) != 0x90) return;
  _ctrlInPing++;
  if (memcmp(&pkt->payload[2], _pingTag, 4)) return;
  addHeard(&pkt->payload[6], pkt->payload_len - 6, (int16_t)(pkt->getSNR() * 4));
}

void UITask::onRxRaw(float snr, float rssi, const uint8_t* raw, int len) {
  if (len < 2) return;
  MMPkt p;
  p.ms = millis();
  p.snr4 = (int16_t)(snr * 4);
  p.rssi = (int16_t)rssi;
  p.route = raw[0] & 0x03;
  p.type = (raw[0] >> 2) & 0x0F;
  int i = 1;
  if (p.route == 0 || p.route == 3) i += 4;     // transport codes
  p.hops = i < len ? (raw[i] & 0x3F) : 0;
  // our last channel message coming back from repeaters: same channel, same encrypted body
  if (_trkMsg && (int32_t)(_trkUntil - p.ms) > 0 && p.type == PT_GRP_TXT && (p.route == 0 || p.route == 1) && p.hops >= 1 && i < len) {
    int hs = (raw[i] >> 6) + 1, pl = i + 1 + p.hops * hs;
    if (pl + 7 <= len && raw[pl] == _trkHash) {
      bool same = true;
      if (!_trkHaveSig) { memcpy(_trkSig, &raw[pl + 1], 6); _trkHaveSig = true; }
      else same = !memcmp(_trkSig, &raw[pl + 1], 6);
      if (same) {
        bool dup = false;
        for (int k = 0; k < _trkN; k++) if (_trkFirst[k] == raw[i + 1]) dup = true;
        if (!dup && _trkN < 8) _trkFirst[_trkN++] = raw[i + 1];
        _trkMsg->hops = _trkN;
        if (p.snr4 > _trkMsg->snr4) _trkMsg->snr4 = p.snr4;
        _msgsDirtyAt = millis() | 1;
        _dirty = true;
      }
    }
  }
  if (g_model.pinging && _mapIdx >= 0 && p.type == PT_GRP_TXT && (p.route == 0 || p.route == 1) && p.hops >= 1 && i < len) {
    int hs = (raw[i] >> 6) + 1, pl = i + 1 + p.hops * hs;
    if (pl < len && raw[pl] == _mapHash) addHeard(&raw[i + 1], hs, (int16_t)(snr * 4));   // first repeater's hash
  }
  if (p.type == PT_GRP_TXT && (p.route == 0 || p.route == 1 || p.route == 2 || p.route == 3) && i < len) {
    int hs = (raw[i] >> 6) + 1, pl = i + 1 + (raw[i] & 0x3F) * hs;
    if (pl + 4 < len) tryDiscover(&raw[pl], len - pl);
  }
  p.len = len > 255 ? 255 : len;
  g_lastSnr4 = p.snr4;
  if (g_model.pinging) _pktsInPing++;
  g_model.addPkt(p);
  if (_view && _view->screen == SCR_HOME) _dirty = true;
}

// ---------- rooms ----------
void UITask::roomLogin(const uint8_t* key, const char* pass, bool autoLogin) {
  MMModel& m = g_model;
  memcpy(m.roomKey, key, 6);
  ContactInfo* c = the_mesh->lookupContactByPubKey(key, 6);
  if (!c) { m.roomState = 3; snprintf(m.roomMsg, sizeof(m.roomMsg), "Not in contacts: wait for its advert"); return; }
  snprintf(_roomPass, sizeof(_roomPass), "%s", pass);
  uint32_t est = 0;
  int res = the_mesh->sendLogin(*c, _roomPass, est);
  if (res == MSG_SEND_FAILED) { m.roomState = 3; snprintf(m.roomMsg, sizeof(m.roomMsg), "Your radio couldn't send it"); return; }
  memcpy(&_roomMatch, c->id.pub_key, 4);
  _roomPending = true; _repAuto = autoLogin;
  _roomUntil = millis() + (est ? est : 8000) + 12000;
  m.roomState = 1;
  if (res == MSG_SEND_SENT_FLOOD) { snprintf(m.roomMsg, sizeof(m.roomMsg), "Logging in through the whole mesh..."); strcpy(_roomTried, _roomTried[0] ? "route + whole mesh" : "whole mesh"); }
  else {   // a saved route: say which repeater it starts with
    int hops = c->out_path_len & 63; char nm[24] = "";
    if (hops) { uint8_t k1[1] = {c->out_path[0]}; if (!nameFor(k1, 1, nm, sizeof(nm))) snprintf(nm, sizeof(nm), "%02X", c->out_path[0]); }
    if (hops) snprintf(m.roomMsg, sizeof(m.roomMsg), "Logging in via %s%s...", nm, hops > 1 ? " +more" : "");
    else snprintf(m.roomMsg, sizeof(m.roomMsg), "Logging in (straight to it)...");
    strcpy(_roomTried, "saved route");
  }
  _dirty = true;
}

// ---------- hashtag channels heard nearby ----------
// A hashtag channel's key is the first 16 bytes of sha256("#name"), so a channel message we
// can't read can be tried against likely names. MeshCore's 2-byte MAC confirms a match.
static const char* const COMMON_TAGS[] = {
  "test", "testing", "emergency", "sos", "help", "weather", "wx", "skywarn", "ares", "races", "ham", "radio", "lora",
  "mesh", "meshcore", "chat", "general", "local", "news", "bot", "ping", "repeaters", "random", "offtopic", "hello",
  "events", "traffic", "outdoors", "hiking", "tech", "dev", "admin", "usa", "midwest",
  "wisconsin", "wi", "illinois", "il", "chicago", "chicagoland", "chi", "milwaukee", "mke", "kenosha", "racine",
  "madison", "greenbay", "lakecounty", "northshore", "indiana", "nwi", "michigan", "iowa", "minnesota", "ohio",
  "texas", "california", "florida", "newyork", "colorado", "oregon", "washington", "arizona", "georgia", "carolina",
  // in use around Chicagoland (CoreScope's channel list, Dec 2026)
  "wardriving", "nwburbs", "swburbs", "neburbs", "nshore", "farnorthburbs", "westburbs", "farwestburbs", "hamradio", "public",
  "chimesh", "chimesh-observer-alert", "jokes", "bookclub", "coffee", "bears", "blackhawks", "sports", "dupagecounty", "kanecounty",
  "cookcounty", "northwestside", "westside", "northside", "southside", "healthcheck", "austin", "wardrive", "mapping", "coverage",
  // seen on other regions' CoreScope servers (Pacific NW, Nashville, Minneapolis, North Dakota) and other likely names
  "3", "albuquerque", "alerts", "amrron", "annarbor", "arrl", "atlanta", "aviation", "baltimore", "bayarea",
  "bham", "birmingham", "bna-bot", "bna-wx", "boating", "boise", "boston", "bot-eug", "bot-islands", "bot-oly",
  "bot-pdx", "bot-sea", "bot-sle", "bot-tacoma", "bot-van", "bots", "camping", "capitolhill", "cars",
  "cascadia", "cert", "charlotte", "cincinnati", "cleveland", "climbing", "columbus", "crypto", "dallas", "dc",
  "denver", "desmoines", "detroit", "dma-space", "duluth", "eastside", "emcomm", "eugene", "family", "fire",
  "fishing", "fm-weather", "food", "forsale", "friends", "fun", "games", "gaming", "gmrs", "gmrsradio",
  "grandrapids", "ham2m", "hi", "houston", "hunting", "icewatch", "indianapolis", "indy", "info",
  "jacksonville", "kansascity", "kc", "kent", "kitsap", "knoxville", "kraken", "lansing", "lasvegas", "linux",
  "lobby", "losangeles", "lost", "louisville", "lynden", "marketplace", "mckenzie", "mediamesh", "memphis",
  "meshtastic", "metalmusic", "miami", "minneapolis", "morning", "movies", "music", "nashmesh", "nashville",
  "neighbors", "net", "newbies", "neworleans", "night", "nightnet", "nodakmesh", "northbend", "northeast",
  "northend", "nyc", "offgrid", "okc", "olympia", "omaha", "ops", "orlando", "outage", "pdx", "peoria",
  "philadelphia", "philly", "phoenix", "pittsburgh", "police", "politics", "portland", "power", "prepper",
  "preppers", "quadcities", "raleigh", "richmond", "rockford", "sacramento", "salem", "saltlake", "sanantonio",
  "sandiego", "sar", "scanner", "seahawks", "search", "seattle", "sf", "snoco", "socal", "southeast",
  "southern-oregon", "space", "springfield", "stlouis", "storm", "storms", "stpaul", "support", "survival",
  "tacoma", "tampa", "tn-middle", "tornado", "trucks", "tulsa", "verify", "welcome", "wvmesh", "yo" };
void UITask::loadCandidates() {
  const int MAXC = 420;
  if (!_cand) { _cand = (Cand*)ps_malloc(sizeof(Cand) * MAXC); if (!_cand) _cand = (Cand*)malloc(sizeof(Cand) * MAXC); }
  if (!_cand) return;
  _nCand = 0;
  auto add = [&](const char* nm) {
    char name[24]; int j = 0; name[j++] = '#';
    for (const char* p = nm; *p && j < 23; p++) { char ch = *p; if (ch == '#' || ch == ' ' || ch == '\r' || ch == '\n') continue; if (ch >= 'A' && ch <= 'Z') ch += 32; name[j++] = ch; }
    name[j] = 0;
    if (j < 2 || _nCand >= MAXC) return;
    for (int i = 0; i < _nCand; i++) if (!strcmp(_cand[i].name, name)) return;
    Cand& c = _cand[_nCand];
    strcpy(c.name, name);
    memset(c.secret, 0, 32);
    uint8_t h[32]; mesh::Utils::sha256(h, 32, (const uint8_t*)name, strlen(name)); memcpy(c.secret, h, 16);
    mesh::Utils::sha256(&c.hash, 1, c.secret, 16);
    _nCand++;
  };
  for (const char* t : COMMON_TAGS) add(t);
#ifdef MESHMAP_TDECK
  // more names, one per line: /meshscout/channels.txt on the SD card
  static char buf[2048];
  if (mmSdReadText("/meshscout/channels.txt", buf, sizeof(buf)) > 0) {
    char* p = buf;
    while (*p) { char* e = p; while (*e && *e != '\n') e++; char keep = *e; *e = 0; add(p); if (!keep) break; p = e + 1; }
  }
#endif
}
// "#NWBurbs" and "nwburbs" are the same channel
static bool sameTag(const char* a, const char* b) {
  if (*a == '#') a++;
  if (*b == '#') b++;
  for (; *a && *b; a++, b++) { char x = *a, y = *b; if (x >= 'A' && x <= 'Z') x += 32; if (y >= 'A' && y <= 'Z') y += 32; if (x != y) return false; }
  return !*a && !*b;
}
// Heard nearby only lists channels you haven't added: drop any that are on the radio now
static void dropJoinedFound(BaseChatMesh* the_mesh) {
  MMModel& m = g_model;
  for (int k = 0; k < m.nFound; ) {
    bool have = false;
    for (int i = 0; i < MM_MAX_CHANS && !have; i++) { ChannelDetails cd; if (!the_mesh->getChannel(i, cd)) break; if (cd.name[0] && sameTag(cd.name, m.found[k].name)) have = true; }
    if (have) { memmove(&m.found[k], &m.found[k + 1], sizeof(MMFound) * (m.nFound - k - 1)); m.nFound--; }
    else k++;
  }
}

void UITask::tryDiscover(const uint8_t* d, int len) {
  if (!the_mesh || len < 1 + 2 + 16) return;
  uint8_t h = d[0];
  // one of ours? then it's normal traffic
  for (int i = 0; i < MM_MAX_CHANS; i++) {
    ChannelDetails cd;
    if (!the_mesh->getChannel(i, cd)) break;
    if ((cd.name[0] || i == _mapIdx) && cd.channel.hash[0] == h) { if (g_model.nFound) dropJoinedFound(the_mesh); return; }
  }
  MMModel& m = g_model;
  static uint8_t plain[200];
  for (int i = 0; i < _nCand; i++) {
    if (_cand[i].hash != h) continue;
    int n = mesh::Utils::MACThenDecrypt(_cand[i].secret, plain, d + 1, len - 1 > 190 ? 190 : len - 1);
    if (n <= 5 || (plain[4] >> 2) != 0) continue;          // not this one, or not a text message
    plain[n < 199 ? n : 199] = 0;
    const char* text = (const char*)&plain[5];
    MMFound* f = nullptr;
    for (int k = 0; k < m.nFound; k++) if (!strcmp(m.found[k].name, _cand[i].name)) f = &m.found[k];
    if (!f) {
      if (m.nFound == MM_MAX_FOUND) { memmove(&m.found[0], &m.found[1], sizeof(MMFound) * (MM_MAX_FOUND - 1)); m.nFound--; }
      f = &m.found[m.nFound++]; memset(f, 0, sizeof(*f)); strcpy(f->name, _cand[i].name);
    }
    const char* sep = strstr(text, ": ");
    if (sep && sep - text < 23) { cleanText(f->from, sizeof(f->from), text, sep - text); cleanText(f->text, sizeof(f->text), sep + 2); }
    else { strcpy(f->from, "?"); cleanText(f->text, sizeof(f->text), text); }
    f->ms = millis(); f->n++;
    _dirty = true;
    return;
  }
  m.privMsgs++;   // a private channel, or a name we don't know
}

// ---------- location: ask someone where they are (MeshCore telemetry request), tracked contacts ----------
#ifndef REQ_TYPE_GET_TELEMETRY_DATA
#define REQ_TYPE_GET_TELEMETRY_DATA 0x03
#endif
bool UITask::askLoc(const uint8_t* key, bool manual) {
  ContactInfo* c = the_mesh->lookupContactByPubKey(key, 6);
  char nm[32] = ""; if (c) cleanText(nm, sizeof(nm), c->name);
  if (!c) { if (manual) _view->toast("Not in your contacts"); return false; }
  int slot = -1;
  for (int i = 0; i < 4; i++) if (_locReq[i].tag && !memcmp(_locReq[i].key, key, 6)) { if (manual) _view->toast("Already asking..."); return false; }
  for (int i = 0; i < 4 && slot < 0; i++) if (!_locReq[i].tag) slot = i;
  if (slot < 0) { if (manual) _view->toast("Busy: try again in a moment"); return false; }
  uint32_t tag = 0, est = 0;
  int r = the_mesh->sendRequest(*c, REQ_TYPE_GET_TELEMETRY_DATA, tag, est);
  if (r == MSG_SEND_FAILED) { if (manual) _view->toast("Your radio couldn't send it"); return false; }
  LocReq& q = _locReq[slot]; q.tag = tag ? tag : 1; memcpy(q.key, key, 6); q.manual = manual;
  q.until = millis() + (est ? est : 8000) + 12000;
  MMWhere& w = g_model.whereFor(key, nm); w.asking = true;
  if (manual) { char t[48]; snprintf(t, sizeof(t), "Asking %s...", nm); _view->toast(t); }
  _dirty = true;
  return true;
}
// The answer is CayenneLPP: [channel, type, data...]; GPS is type 136 (lat, lon, alt: 3 bytes each, big-endian)
static int lppSize(uint8_t t) {
  switch (t) {
    case 136: return 9; case 113: case 134: return 6;
    case 100: case 118: case 130: case 131: case 133: return 4;
    case 135: return 3;
    case 2: case 3: case 101: case 103: case 115: case 116: case 117: case 121: case 125: case 128: case 132: return 2;
    case 0: case 1: case 102: case 104: case 120: case 142: return 1;
  }
  return -1;   // unknown: stop reading
}
bool UITask::onLocResponse(const ContactInfo& c, const uint8_t* data, uint8_t len) {
  if (len < 4) return false;
  uint32_t tag; memcpy(&tag, data, 4);
  int slot = -1;
  for (int i = 0; i < 4; i++) if (_locReq[i].tag && _locReq[i].tag == tag && !memcmp(_locReq[i].key, c.id.pub_key, 6)) slot = i;
  if (slot < 0) return false;
  LocReq q = _locReq[slot]; _locReq[slot].tag = 0;
  char nm[32]; cleanText(nm, sizeof(nm), c.name);
  bool got = false; int32_t la = 0, lo = 0;
  for (int i = 4; i + 2 <= len; ) {
    uint8_t type = data[i + 1]; int sz = lppSize(type);
    if (sz < 0 || i + 2 + sz > len) break;
    if (type == 136) {
      auto s24 = [](const uint8_t* p) { int32_t v = ((int32_t)p[0] << 16) | (p[1] << 8) | p[2]; if (v & 0x800000) v |= 0xFF000000; return v; };
      la = s24(&data[i + 2]) * 100; lo = s24(&data[i + 5]) * 100;   // 0.0001 deg -> 1e-6 deg
      got = la || lo;
    }
    i += 2 + sz;
  }
  MMModel& m = g_model;
  m.nowMs = millis();
  MMWhere& w = m.whereFor(c.id.pub_key, nm); w.asking = false;
  char t[56];
  if (got) { m.setWhere(c.id.pub_key, nm, la, lo, 2); if (q.manual) { snprintf(t, sizeof(t), "%s: location updated", nm); _view->toast(t); } }
  else { w.noShare = true; w.noAnswer = false; if (q.manual) { snprintf(t, sizeof(t), "%s doesn't share location with you", nm); _view->toast(t, 4000); } }
  _dirty = true;
  return true;
}
void UITask::locTick(uint32_t now) {
  for (int i = 0; i < 4; i++) {
    LocReq& q = _locReq[i];
    if (!q.tag || (int32_t)(now - q.until) < 0) continue;
    q.tag = 0;
    MMWhere* w = g_model.findWhere(q.key);
    if (w) { w->asking = false; w->noAnswer = true; }
    if (q.manual && w) { char t[56]; snprintf(t, sizeof(t), "No answer from %s", w->name); _view->toast(t); }
    _dirty = true;
  }
  static uint32_t lastCheck = 0;
  if (now - lastCheck < 1000) return;
  lastCheck = now;
  for (int i = 0; i < g_model.nWhere; i++) {
    MMWhere& w = g_model.where[i];
    if (!w.trackMin || w.asking || (int32_t)(now - w.nextAsk) < 0) continue;
    w.nextAsk = now + w.trackMin * 60000UL;
    askLoc(w.key, false);
    break;                       // one request per second at most
  }
}
#define TRACK_FILE "/mmtrack.bin"
#define TRACK_MAGIC 0x4D4D5401
void UITask::loadTracked() {
  File f = SPIFFS.open(TRACK_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0;
  if (f.read((uint8_t*)&magic, 4) == 4 && magic == TRACK_MAGIC && f.read((uint8_t*)&n, 4) == 4 && n >= 0 && n <= MM_MAX_WHERE) {
    for (int i = 0; i < n; i++) {
      struct { uint8_t key[6]; uint8_t mins; char name[24]; } e;
      if (f.read((uint8_t*)&e, sizeof(e)) != sizeof(e)) break;
      e.name[23] = 0;
      (void)e;   // tracking is switched off for now: old saved entries are ignored
    }
  }
  f.close();
}
void UITask::saveTracked() {
  File f = SPIFFS.open(TRACK_FILE, "w");
  if (!f) return;
  int32_t n = 0; for (int i = 0; i < g_model.nWhere; i++) if (g_model.where[i].trackMin) n++;
  uint32_t magic = TRACK_MAGIC; f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4);
  for (int i = 0; i < g_model.nWhere; i++) {
    const MMWhere& w = g_model.where[i]; if (!w.trackMin) continue;
    struct { uint8_t key[6]; uint8_t mins; char name[24]; } e; memcpy(e.key, w.key, 6); e.mins = w.trackMin; memcpy(e.name, w.name, 24);
    f.write((uint8_t*)&e, sizeof(e));
  }
  f.close();
}

// ---------- repeater admin ----------
static uint32_t rd32(const uint8_t* p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t* p) { uint16_t v; memcpy(&v, p, 2); return v; }

bool UITask::repSend(uint8_t kind) {
  MMRep& r = g_model.rep;
  ContactInfo* c = the_mesh->lookupContactByPubKey(r.key, 6);
  if (!c) { snprintf(r.msg, sizeof(r.msg), "Not in contacts: wait for its advert"); return false; }
  uint32_t est = 0, tag = 0; int res = MSG_SEND_FAILED;
  if (kind == 1) { res = the_mesh->sendLogin(*c, _repPass, est); memcpy(&_repMatch, c->id.pub_key, 4); }
  else if (kind == 2) { res = the_mesh->sendRequest(*c, REQ_TYPE_GET_STATUS, tag, est); memcpy(&_repMatch, c->id.pub_key, 4); }
  else if (kind == 3) {
    uint8_t req[11] = {0x06, 0, 20, 0, 0, 2, 6};       // GET_NEIGHBOURS v0, 20 entries, strongest first, 6-byte keys
    the_mesh->getRNG()->random(&req[7], 4);
    res = the_mesh->sendRequest(*c, req, sizeof(req), tag, est); _repMatch = tag;
  } else if (kind == 4) {
    res = the_mesh->sendCommandData(*c, the_mesh->getRTCClock()->getCurrentTimeUnique(), 0, TXT_TYPE_CLI_DATA, _repCmd, est);
    memcpy(&_repMatch, c->id.pub_key, 4);
  }
  if (res == MSG_SEND_FAILED) { snprintf(r.msg, sizeof(r.msg), "Your radio couldn't send it"); r.busy = false; if (kind == 1) r.state = 3; return false; }
  _repKind = kind; r.busy = true;
  _repUntil = millis() + (est ? est : 8000) + 12000;
  snprintf(r.msg, sizeof(r.msg), "Waiting for reply (%s)...", res == MSG_SEND_SENT_FLOOD ? "flood" : "direct");
  _dirty = true;
  return true;
}

void UITask::repTimeout() {
  MMRep& r = g_model.rep;
  uint8_t kind = _repKind; _repKind = 0; r.busy = false;
  if (kind == 1) {
    // a saved direct route goes stale when you move: forget it and try once through the mesh
    ContactInfo* c = the_mesh->lookupContactByPubKey(r.key, 6);
    if (!_repRetried && c && c->out_path_len != OUT_PATH_UNKNOWN) {
      _repRetried = true; the_mesh->resetPathTo(*c);
      if (repSend(1)) { snprintf(r.msg, sizeof(r.msg), "No answer direct, trying through the mesh..."); return; }
    }
    r.state = 3;
    if (_repAuto) snprintf(r.msg, sizeof(r.msg), "No answer: out of range? Go back and reopen to retry");
    else snprintf(r.msg, sizeof(r.msg), "No answer: wrong password, or it didn't hear you");
    _repAuto = false;
  } else if (kind == 4) {
    if (r.nLog == 8) { memmove(&r.log[0], &r.log[1], sizeof(MMRepLog) * 7); r.nLog = 7; }
    MMRepLog& L = r.log[r.nLog++]; snprintf(L.cmd, sizeof(L.cmd), "%s", _repCmd); strcpy(L.reply, "No reply"); L.ok = false;
    r.msg[0] = 0;
  } else snprintf(r.msg, sizeof(r.msg), "No answer");
  _dirty = true;
}

bool UITask::onRepResponse(const ContactInfo& c, const uint8_t* data, uint8_t len) {
  if (onLocResponse(c, data, len)) return true;
  MMRep& r = g_model.rep;
  if (_roomPending && len >= 5) {
    uint32_t k4; memcpy(&k4, c.id.pub_key, 4);
    if (k4 == _roomMatch) {
      MMModel& m = g_model;
      _roomPending = false;
      bool ok = (len >= 6 && !memcmp(&data[4], "OK", 2)) || data[4] == RESP_SERVER_LOGIN_OK;
      if (ok) {
        bool have = false; for (int i = 0; i < m.nRoomOk; i++) if (!memcmp(m.roomOk[i], c.id.pub_key, 6)) have = true;
        if (!have) { if (m.nRoomOk == 8) { memmove(m.roomOk[0], m.roomOk[1], 6 * 7); m.nRoomOk = 7; } memcpy(m.roomOk[m.nRoomOk++], c.id.pub_key, 6); }
        if (_roomPass[0]) setSavedPass(c.id.pub_key, _roomPass);
        m.roomState = 0; snprintf(m.roomMsg, sizeof(m.roomMsg), "Logged in: new posts arrive by themselves");
        if (_view) _view->toast("Logged in to the room");
      } else {
        m.roomState = 3;
        if (_repAuto) { setSavedPass(c.id.pub_key, nullptr); snprintf(m.roomMsg, sizeof(m.roomMsg), "Saved password no longer works: type it again"); }
        else snprintf(m.roomMsg, sizeof(m.roomMsg), "Wrong password");
      }
      _dirty = true; return true;
    }
  }
  if (!_repKind || _repKind == 4 || len < 4) return false;
  uint32_t tag = rd32(data), key4; memcpy(&key4, c.id.pub_key, 4);
  if (_repKind == 1 && key4 == _repMatch) {
    _repKind = 0; r.busy = false;
    if (len >= 6 && !memcmp(&data[4], "OK", 2)) { r.state = 2; r.admin = false; }
    else if (len >= 7 && data[4] == RESP_SERVER_LOGIN_OK) { r.state = 2; r.admin = data[6] & 1; }
    if (r.state != 2) {
      r.state = 3;
      if (_repAuto) { setSavedPass(r.key, nullptr); snprintf(r.msg, sizeof(r.msg), "Saved password no longer works: type it again"); }
      else snprintf(r.msg, sizeof(r.msg), "Wrong password");
      _repAuto = false; _dirty = true; return true;
    }
    if (_repPass[0]) setSavedPass(r.key, _repPass);   // remember it, like the phone app
    _repAuto = false;
    if (r.admin && g_model.setPin(r.key, true)) savePins();   // your own repeaters pin themselves
    snprintf(r.msg, sizeof(r.msg), r.admin ? "Logged in as admin" : "Logged in as guest");
    r.tab = 0; repSend(2);            // fetch status right away
    _dirty = true; return true;
  }
  if (_repKind == 2 && key4 == _repMatch && len >= 4 + 48) {
    const uint8_t* d = data + 4;
    _repKind = 0; r.busy = false; r.msg[0] = 0;
    r.battMv = rd16(d); r.queue = rd16(d + 2); r.noise = (int16_t)rd16(d + 4); r.lastRssi = (int16_t)rd16(d + 6);
    r.recv = rd32(d + 8); r.sent = rd32(d + 12); r.airSecs = rd32(d + 16); r.upSecs = rd32(d + 20);
    r.sentFlood = rd32(d + 24); r.sentDirect = rd32(d + 28); r.recvFlood = rd32(d + 32); r.recvDirect = rd32(d + 36);
    r.errors = rd16(d + 40); r.lastSnr4 = (int16_t)rd16(d + 42); r.dupDirect = rd16(d + 44); r.dupFlood = rd16(d + 46);
    r.haveRx = len >= 4 + 56;
    r.rxAirSecs = r.haveRx ? rd32(d + 48) : 0; r.badPkts = r.haveRx ? rd32(d + 52) : 0;
    r.haveStatus = true; r.statusMs = millis();
    _dirty = true; return true;
  }
  if (_repKind == 3 && tag == _repMatch && len >= 8) {
    const uint8_t* d = data + 4; int n = rd16(d + 2), o = 4;
    _repKind = 0; r.busy = false; r.msg[0] = 0;
    r.neighTotal = rd16(d); r.nNeigh = 0;
    for (int i = 0; i < n && r.nNeigh < 20 && 4 + o + 11 <= len; i++, o += 11) {
      MMRepNeigh& nb = r.neigh[r.nNeigh++];
      memcpy(nb.key, d + o, 6); nb.secsAgo = rd32(d + o + 6); nb.snr4 = (int8_t)d[o + 10];
      nb.name[0] = 0;
      nameFor(nb.key, 6, nb.name, sizeof(nb.name));
    }
    r.haveNeigh = true;
    if (!r.nNeigh) snprintf(r.msg, sizeof(r.msg), "It hasn't heard other repeaters yet");
    _dirty = true; return true;
  }
  return false;
}

bool UITask::onRepCli(const ContactInfo& from, const char* text) {
  MMRep& r = g_model.rep;
  uint32_t key4; memcpy(&key4, from.id.pub_key, 4);
  if (_repKind != 4 || key4 != _repMatch) return false;
  _repKind = 0; r.busy = false; r.msg[0] = 0;
  if (r.nLog == 8) { memmove(&r.log[0], &r.log[1], sizeof(MMRepLog) * 7); r.nLog = 7; }
  MMRepLog& L = r.log[r.nLog++];
  snprintf(L.cmd, sizeof(L.cmd), "%s", _repCmd);
  const char* t = text; while (*t == ' ' || *t == '>') t++;
  cleanText(L.reply, sizeof(L.reply), t); L.ok = true;
  if (!strcmp(_repCmd, "discover.neighbors")) {   // ask again in 30 s for who answered
    _neighAt = millis() + 30000; r.tab = 1;
    snprintf(r.msg, sizeof(r.msg), "Finding neighbors: list in 30 s...");
  }
  _dirty = true;
  return true;
}

void UITask::trackOut(int ch) {
  ChannelDetails cd;
  if (ch < 0 || !the_mesh || !the_mesh->getChannel(ch, cd)) { _trkMsg = nullptr; return; }
  _trkMsg = &g_model.msg(0); _trkHash = cd.channel.hash[0]; _trkHaveSig = false; _trkN = 0;
  _trkUntil = millis() + 30000;
}

void UITask::onPhoneSent(int ch, const uint8_t* key, const char* text, int len) {
  MMMsg& m = g_model.addMsg();
  m.ch = ch;
  if (key) memcpy(m.key, key, 6);
  snprintf(m.from, sizeof(m.from), "%s", g_model.nodeName);
  cleanText(m.text, sizeof(m.text), text, len);
  m.ms = millis(); m.out = true; m.hops = 0; m.snr4 = -128;   // out: hops = repeaters heard, snr4 = best
  msgStored();
  trackOut(ch);
  _dirty = true;
}

// Direct-message delivery: an out DM keeps its expected ACK in ts, its state in hops
// (0 waiting, 1 delivered, 2 no ACK) and the trip time in snr4 (tenths of a second).
void UITask::noteDmAck(uint32_t ack) {
  MMMsg& m = g_model.msg(0);
  if (!m.out || m.ch >= 0) return;
  msgStored();                                  // (this stamps ts with the time, so the ACK goes in after)
  m.ts = ack; m.hops = ack ? 0 : 2; m.snr4 = 0;
}
void UITask::onACKRecv(uint32_t ack_crc) {
  for (auto& d : _retry) if (d.on && d.ack == ack_crc) d.on = false;   // delivered: no more retries
  for (int i = 0; i < g_model.nMsgs && i < 40; i++) {
    MMMsg& m = g_model.msg(i);
    if (m.out && m.ch < 0 && m.hops == 0 && m.ts == ack_crc) {
      uint32_t ds = (millis() - m.ms) / 100;
      m.hops = 1; m.snr4 = (int16_t)(ds > 30000 ? 30000 : ds);
      _msgsDirtyAt = millis() | 1; _dirty = true;   // save, without touching the newest message's ts (it may be another DM's ACK)
      break;
    }
  }
}

void UITask::retryTick(uint32_t now) {
  for (auto& d : _retry) {
    if (!d.on || (int32_t)(now - d.due) < 0) continue;
    if (d.waiting) {                                                  // no ACK in time
      if (d.attempt >= 3) {                                           // that was the last retry: it failed
        d.on = false;
        for (int i = 0; i < g_model.nMsgs && i < 40; i++) { MMMsg& m = g_model.msg(i); if (m.out && m.ch < 0 && m.hops == 0 && m.ts == d.ack) { m.hops = 2; break; } }
        _msgsDirtyAt = millis() | 1; _dirty = true;
        continue;
      }
      d.waiting = false; d.due = now + 500 + (esp_random() % 2000);   // random wait before the retry
      continue;
    }
    ContactInfo* c = the_mesh->lookupContactByPubKey(d.key, 6);
    if (!c) { d.on = false; continue; }
    d.attempt++;
    if (d.attempt == 3 && c->out_path_len != OUT_PATH_UNKNOWN) the_mesh->resetPathTo(*c);   // last retry: forget the route, flood it
    uint32_t ack = 0, timeout = 0;
    if (the_mesh->sendMessage(*c, d.ts, d.attempt, d.text, ack, timeout) == MSG_SEND_FAILED) { d.on = false; continue; }
    for (int i = 0; i < g_model.nMsgs && i < 40; i++) { MMMsg& m = g_model.msg(i); if (m.out && m.ch < 0 && m.hops == 0 && m.ts == d.ack) { m.ts = ack; break; } }   // the retry has its own ACK
    d.ack = ack; d.waiting = true; d.due = now + (timeout ? timeout : 10000) + 1500;
    _msgsDirtyAt = millis() | 1;
  }
}

void UITask::onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) {
  if (!(txt_type == TXT_TYPE_PLAIN || txt_type == TXT_TYPE_SIGNED_PLAIN)) return;
  if (!text || !text[0]) { _haveAuthor = false; return; }   // an empty message: nothing to show (these were the blank bubbles)
  {   // a resend of a message we already have (its ACK got lost, so the sender tried again): same sender, same timestamp
    static struct { uint8_t key[4]; uint32_t ts; } seen[24]; static uint8_t seenN = 0;
    for (int i = 0; i < 24; i++) if (seen[i].ts == sender_timestamp && !memcmp(seen[i].key, from.id.pub_key, 4)) { _haveAuthor = false; return; }
    memcpy(seen[seenN].key, from.id.pub_key, 4); seen[seenN].ts = sender_timestamp; seenN = (seenN + 1) % 24;
  }
  MMMsg& m = g_model.addMsg();
  m.ch = -1;
  memcpy(m.key, from.id.pub_key, 6);
  cleanText(m.from, sizeof(m.from), from.name);
  if (txt_type == TXT_TYPE_SIGNED_PLAIN && _haveAuthor) {   // a room post: show who wrote it, not the room
    char nm[32];
    if (!memcmp(_author, the_mesh->self_id.pub_key, 4)) strcpy(nm, "You");
    else if (!nameFor(_author, 4, nm, sizeof(nm))) snprintf(nm, sizeof(nm), "%02X%02X", _author[0], _author[1]);
    cleanText(m.from, sizeof(m.from), nm);
  }
  _haveAuthor = false;
  cleanText(m.text, sizeof(m.text), text);
  blankDebug(m.text, sizeof(m.text), text);
  m.ms = millis();
  { int32_t la, lo; if (txt_type == TXT_TYPE_PLAIN && mmParseLoc(m.text, la, lo)) { g_model.nowMs = m.ms; g_model.setWhere(from.id.pub_key, m.from, la, lo, 1); } }   // they sent their location: show them on the map
  { uint32_t now = the_mesh->getRTCClock()->getCurrentTime();     // our own clock: the sender's may be off
    m.ts = now > CLOCK_VALID ? now : sender_timestamp; }
  m.snr4 = (int16_t)(pkt->getSNR() * 4);
  m.hops = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
  keepPath(m, pkt);
  m.unread = true;
  msgStored();
  wakeMsg();
}

void UITask::onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& channel_details, const char* text) {
  if (!text || !text[0]) return;   // empty channel messages (all zero bytes): the blank "?" bubbles. Not shown.
  MMMsg& m = g_model.addMsg();
  m.ch = the_mesh ? the_mesh->findChannelIdx(channel_details.channel) : 0;
  // channel text is "sender: message"
  const char* sep = strstr(text, ": ");
  if (sep && sep - text < 31) {
    cleanText(m.from, sizeof(m.from), text, sep - text);
    cleanText(m.text, sizeof(m.text), sep + 2);
    blankDebug(m.text, sizeof(m.text), text);
  } else {
    strcpy(m.from, "?");
    cleanText(m.text, sizeof(m.text), text);
    blankDebug(m.text, sizeof(m.text), text);
  }
  m.ms = millis();
  { uint32_t now = the_mesh->getRTCClock()->getCurrentTime();     // stamp it, or a restart reuses an old slot's time
    m.ts = now > CLOCK_VALID ? now : 0; }
  m.snr4 = (int16_t)(pkt->getSNR() * 4);
  m.hops = pkt->isRouteFlood() ? pkt->getPathHashCount() : 0xFF;
  keepPath(m, pkt);
  m.unread = true;
  msgStored();
  wakeMsg();
}

// which repeaters a flood message came through: the first byte of each hop's hash, oldest hop first
void UITask::keepPath(MMMsg& m, mesh::Packet* pkt) {
  m.pathN = 0; m.pathSz = 1;
  if (!pkt->isRouteFlood()) return;
  const int n = pkt->getPathHashCount(), sz = pkt->getPathHashSize();
  m.pathSz = sz;
  for (int i = 0; i < n && m.pathN < (int)sizeof(m.path); i++) m.path[m.pathN++] = pkt->path[i * sz];
}

void UITask::onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) {
  MMNode& n = g_model.node(contact.id.pub_key);
  cleanText(n.name, sizeof(n.name), contact.name);
  noteName(contact.id.pub_key, contact.name);
  n.type = contact.type;
  n.hops = path_len == 0xFF ? 0xFF : (path_len & 0x3F);
  n.snr4 = g_lastSnr4;
  n.ms = millis();
  n.lat = contact.gps_lat; n.lon = contact.gps_lon;
  n.inContacts = !is_new;    // is_new: heard, but not in the contact list (manual add)
  if (is_new) {              // keep it so a tap on Nodes can add it
    int slot = -1;
    for (int i = 0; i < 12; i++) if (_pending[i].used && !memcmp(_pending[i].c.id.pub_key, contact.id.pub_key, 6)) slot = i;
    for (int i = 0; slot < 0 && i < 12; i++) if (!_pending[i].used) slot = i;
    if (slot < 0) slot = (millis() / 7) % 12;
    _pending[slot].c = contact; _pending[slot].used = true;
  }
  // Our clock was never set (no phone, no GPS yet): borrow a believable time from the advert,
  // or our own adverts look years old and other radios won't list us.
  if (the_mesh) {
    mesh::RTCClock* rtc = the_mesh->getRTCClock();
    uint32_t t = contact.last_advert_timestamp;
    if (rtc->getCurrentTime() < CLOCK_VALID && t > CLOCK_VALID && t < 2100000000UL) rtc->setCurrentTime(t);
    // Clock not confirmed yet and running behind (it starts from when the radio was last on):
    // two different nodes' adverts that agree within 2 minutes are a good enough time.
    else if (!_clockSure && t > rtc->getCurrentTime() + 120 && t < 2100000000UL) {
      uint32_t est = t - millis() / 1000;   // that advert's time, as "time at boot"
      if (_advTimeEst && memcmp(_advTimeKey, contact.id.pub_key, 4) && (int32_t)(est - _advTimeEst) < 120 && (int32_t)(_advTimeEst - est) < 120) {
        rtc->setCurrentTime(t); _clkLastEpoch = t; _clkLastMs = millis();
        _advTimeEst = 0;
      } else { _advTimeEst = est; memcpy(_advTimeKey, contact.id.pub_key, 4); }
    }
  }
  if (_view && _view->screen == SCR_NODES) _dirty = true;
}

void UITask::notify(UIEventType t) { _dirty = true; }

// ---- message history on flash (survives reboots) ----
#define MSGS_FILE "/mmmsgs.bin"
#define MSGS_MAGIC 0x4D4D4D02    // 02: messages keep their path
#define MSGS_MAGIC_V1 0x4D4D4D01
struct MMMsgV1 { int16_t ch; uint8_t key[6]; char from[32]; char text[MM_TEXT_LEN]; uint32_t ms; uint32_t ts; int16_t snr4; uint8_t hops; bool out, unread; };
void UITask::msgStored() {
  // newest message: remember when it happened by the radio's clock
  MMMsg& m = g_model.msg(0);
  if (the_mesh) m.ts = the_mesh->getRTCClock()->getCurrentTime();
  _msgsDirtyAt = millis() | 1;
}
void UITask::saveMsgs() {
  File f = SPIFFS.open(MSGS_FILE, "w");
  if (!f) return;
  uint32_t magic = MSGS_MAGIC; int32_t n = g_model.nMsgs, head = g_model.msgHead;
  f.write((uint8_t*)&magic, 4); f.write((uint8_t*)&n, 4); f.write((uint8_t*)&head, 4);
  f.write((uint8_t*)g_model.msgs, sizeof(g_model.msgs));
  f.close();
}
void UITask::loadMsgs() {
  File f = SPIFFS.open(MSGS_FILE, "r");
  if (!f) return;
  uint32_t magic = 0; int32_t n = 0, head = 0;
  bool ok = f.read((uint8_t*)&magic, 4) == 4 && (magic == MSGS_MAGIC || magic == MSGS_MAGIC_V1) && f.read((uint8_t*)&n, 4) == 4 && f.read((uint8_t*)&head, 4) == 4
      && n >= 0 && n <= MM_MAX_MSGS && head >= 0 && head < MM_MAX_MSGS;
  if (ok && magic == MSGS_MAGIC) ok = f.read((uint8_t*)g_model.msgs, sizeof(g_model.msgs)) == sizeof(g_model.msgs);
  else if (ok) {   // older file without paths: bring the messages over
    for (int i = 0; i < MM_MAX_MSGS && ok; i++) {
      MMMsgV1 o; ok = f.read((uint8_t*)&o, sizeof(o)) == sizeof(o);
      MMMsg& m = g_model.msgs[i]; memset(&m, 0, sizeof(m));
      m.ch = o.ch; memcpy(m.key, o.key, 6); memcpy(m.from, o.from, sizeof(m.from)); memcpy(m.text, o.text, sizeof(m.text));
      m.ms = o.ms; m.ts = o.ts; m.snr4 = o.snr4; m.hops = o.hops; m.out = o.out; m.unread = o.unread; m.pathSz = 1;
    }
  }
  f.close();
  if (!ok) { g_model.nMsgs = 0; g_model.msgHead = 0; return; }
  g_model.nMsgs = n; g_model.msgHead = head;
  uint32_t now = the_mesh ? the_mesh->getRTCClock()->getCurrentTime() : 0, ms = millis();
  for (int i = 0; i < MM_MAX_MSGS; i++) {
    MMMsg& m = g_model.msgs[i];
    m.unread = false;
    uint32_t age = (now > m.ts && m.ts > 1600000000) ? now - m.ts : 0;
    if (age > 400 * 86400) age = 400 * 86400;
    m.ms = ms - age * 1000;           // unsigned wrap is fine: "ago" subtracts it back out
  }
}

void UITask::doAction(const MMAction& a) {
  if (!the_mesh || a.type == ACT_NONE) return;
  switch (a.type) {
    case ACT_SEND_CHAN: {
      ChannelDetails cd;
      if (!the_mesh->getChannel(a.ch, cd)) { _view->toast("No such channel"); break; }
      uint32_t ts = the_mesh->getRTCClock()->getCurrentTimeUnique();
      if (the_mesh->sendGroupMessage(ts, cd.channel, _node_prefs->node_name, a.text, strlen(a.text))) {
        onPhoneSent(a.ch, nullptr, a.text, strlen(a.text));
        _view->toast("Sent");
      } else _view->toast("Send failed");
      break;
    }
    case ACT_SEND_DM: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Contact not on radio"); break; }
      uint32_t ts = the_mesh->getRTCClock()->getCurrentTimeUnique(), ack = 0, timeout = 0;
      int r = the_mesh->sendMessage(*c, ts, 0, a.text, ack, timeout);
      if (r == MSG_SEND_FAILED) _view->toast("Send failed");
      else {
        onPhoneSent(-1, a.key, a.text, strlen(a.text)); noteDmAck(ack); _view->toast(r == MSG_SEND_SENT_FLOOD ? "Sent (flood)" : "Sent");
        DmRetry* d = &_retry[0];                                        // keep it, in case it needs a retry
        for (auto& x : _retry) { if (!x.on) { d = &x; break; } if (x.due < d->due) d = &x; }
        d->on = true; memcpy(d->key, a.key, 6); d->ts = ts; d->ack = ack; d->attempt = 0; d->waiting = true;
        d->due = millis() + (timeout ? timeout : 10000) + 1500;
        snprintf(d->text, sizeof(d->text), "%s", a.text);
      }
      break;
    }
    case ACT_SEND_LOC: {
      MMModel& m = g_model;
      if (!m.gpsFix) { _view->toast("No GPS fix yet"); break; }
      static char t[48]; snprintf(t, sizeof(t), MM_LOC_PREFIX "%.5f,%.5f", m.lat / 1e6, m.lon / 1e6);
      MMAction d = a; d.type = ACT_SEND_DM; d.text = t; doAction(d);
      break;
    }
    case ACT_ASK_LOC: askLoc(a.key, true); break;
    case ACT_TRACK_SET: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      char nm[32] = ""; if (c) cleanText(nm, sizeof(nm), c->name);
      MMWhere& w = g_model.whereFor(a.key, nm);
      w.trackMin = (uint8_t)a.ch; w.nextAsk = millis();       // first ask right away
      saveTracked();
      char t[48];
      if (w.trackMin) snprintf(t, sizeof(t), "Tracking %s every %d min", w.name, w.trackMin); else snprintf(t, sizeof(t), "Stopped tracking %s", w.name);
      _view->toast(t);
      break;
    }
    case ACT_LOC_ALLOW: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Not in your contacts"); break; }
      if (a.ch) c->flags |= MM_CFLAG_LOC; else c->flags &= ~MM_CFLAG_LOC;
      // answer requests from contacts marked this way (the radio's default is to answer nobody)
      if (a.ch && (_node_prefs->telemetry_mode_base == TELEM_MODE_DENY || _node_prefs->telemetry_mode_loc == TELEM_MODE_DENY)) {
        if (_node_prefs->telemetry_mode_base == TELEM_MODE_DENY) _node_prefs->telemetry_mode_base = TELEM_MODE_ALLOW_FLAGS;
        if (_node_prefs->telemetry_mode_loc == TELEM_MODE_DENY) _node_prefs->telemetry_mode_loc = TELEM_MODE_ALLOW_FLAGS;
        the_mesh->savePrefs();
      }
      meshmapMarkContactsDirty();
      for (int i = 0; i < g_model.nContacts; i++) if (!memcmp(g_model.contacts[i].key, a.key, 6)) g_model.contacts[i].flags = c->flags;
      char nm[32]; cleanText(nm, sizeof(nm), c->name);
      char t[56]; snprintf(t, sizeof(t), a.ch ? "%s can see your location" : "%s can't see your location", nm);
      _view->toast(t);
      break;
    }
    case ACT_DEL_WHERE: {   // take a person's pin off the map (a tracked contact keeps being tracked: the next answer brings it back)
      MMModel& m = g_model;
      for (int i = 0; i < m.nWhere; i++) if (!memcmp(m.where[i].key, a.key, 6)) {
        if (m.where[i].trackMin) { m.where[i].ms = 0; m.where[i].nTrail = 0; m.where[i].trailHead = 0; }
        else { memmove(&m.where[i], &m.where[i + 1], sizeof(MMWhere) * (m.nWhere - i - 1)); m.nWhere--; }
        break;
      }
      _view->toast("Pin removed");
      break;
    }
    case ACT_FIND_ROUTE: {   // MeshCore's path discovery: a flood request; the answer brings back a fresh route
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Not in your contacts"); break; }
      uint8_t req[9]; req[0] = REQ_TYPE_GET_TELEMETRY_DATA; req[1] = ~(TELEM_PERM_BASE); memset(&req[2], 0, 3); esp_fill_random(&req[5], 4);
      uint32_t tag = 0, est = 0; uint8_t save = c->out_path_len; c->out_path_len = OUT_PATH_UNKNOWN;
      int r = the_mesh->sendRequest(*c, req, sizeof(req), tag, est);
      c->out_path_len = save;
      _view->toast(r == MSG_SEND_FAILED ? "Couldn't send it" : "Looking for a route...");
      break;
    }
    case ACT_SHARE_NEAR: {   // send this contact's advert to radios in range
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Not in your contacts"); break; }
      _view->toast(the_mesh->shareContactZeroHop(*c) ? "Sent to radios in range" : "Couldn't send it");
      break;
    }
    case ACT_SET_AUTOADD: {   // which kinds of node get saved by themselves
      uint8_t bits = a.ch & 15;
      _node_prefs->manual_add_contacts |= 1;                          // per-type choice
      _node_prefs->autoadd_config = (_node_prefs->autoadd_config & 1) | (bits << 1);
      the_mesh->savePrefs(); g_model.autoAdd = bits;
      break;
    }
    case ACT_SET_ADVLOC:
      _node_prefs->advert_loc_policy = a.ch ? ADVERT_LOC_SHARE : ADVERT_LOC_NONE; the_mesh->savePrefs(); g_model.advLoc = a.ch;
      _view->toast(a.ch ? "Your adverts now include your location" : "Your location stays private");
      break;
    case ACT_SET_SCOPE: {   // default region: the key is the first 16 bytes of SHA-256("#name"), like the apps use
      const char* nm = a.text ? a.text : "";
      if (!nm[0]) { memset(_node_prefs->default_scope_name, 0, sizeof(_node_prefs->default_scope_name)); memset(_node_prefs->default_scope_key, 0, sizeof(_node_prefs->default_scope_key)); }
      else {
        snprintf(_node_prefs->default_scope_name, sizeof(_node_prefs->default_scope_name), "%s", nm);
        char tag[34]; snprintf(tag, sizeof(tag), "#%s", nm);
        mesh::Utils::sha256(_node_prefs->default_scope_key, sizeof(_node_prefs->default_scope_key), (const uint8_t*)tag, strlen(tag));
      }
      the_mesh->savePrefs(); snprintf(g_model.scopeName, sizeof(g_model.scopeName), "%s", _node_prefs->default_scope_name);
      _view->toast(nm[0] ? "Region set" : "Region cleared: floods go everywhere");
      break;
    }
    case ACT_SET_PIN:   // 0 = a new random PIN each restart
      _node_prefs->ble_pin = a.ts; the_mesh->savePrefs();
      g_model.pinFixed = a.ts != 0; g_model.fixedPin = a.ts;
      _view->toast("Saved. It's used from the next restart.");
      break;
    case ACT_SOUND:   // ch: 0/1 off/on, 2 volume changed, 3 play it
      saveSettings2();
      if (a.ch == 1 || a.ch == 3 || a.ch == 2) chime(g_model.alertVol);
      break;
    case ACT_KEY_SAVE: {   // Settings > Backup: the identity onto the SD card
      uint8_t key[64]; the_mesh->self_id.writeTo(key, sizeof(key));
      File f = SD.open("/meshscout-key.bin", FILE_WRITE);
      if (!f) { _view->toast("Couldn't write to the SD card"); break; }
      size_t n = f.write(key, sizeof(key)); f.close(); memset(key, 0, sizeof(key));
      if (n != 64) { _view->toast("Couldn't write to the SD card"); break; }
      uint32_t now = the_mesh->getRTCClock()->getCurrentTime();
      if (now > CLOCK_VALID) { time_t t = now; struct tm tm; gmtime_r(&t, &tm); strftime(g_model.keySaved, sizeof(g_model.keySaved), "Saved %b %d (UTC %H:%M)", &tm); }
      else strcpy(g_model.keySaved, "Saved to the SD card");
      _view->toast("Key saved: meshscout-key.bin");
      break;
    }
    case ACT_KEY_LOAD: {   // restore the identity from the SD card, then restart as it
      File f = SD.open("/meshscout-key.bin", FILE_READ);
      if (!f) { _view->toast("No meshscout-key.bin on the SD card"); break; }
      uint8_t key[64]; size_t n = f.read(key, sizeof(key)); f.close();
      if (n != 64 || !mesh::LocalIdentity::validatePrivateKey(key)) { memset(key, 0, sizeof(key)); _view->toast("That file isn't a valid key"); break; }
      mesh::LocalIdentity id; id.readFrom(key, 64); memset(key, 0, sizeof(key));
      IdentityStore ids(SPIFFS, "/identity");
      if (!ids.save("_main", id)) { _view->toast("Couldn't save it"); break; }
      _view->toast("Key restored. Restarting...");
      delay(1500); ESP.restart();
      break;
    }
    case ACT_RESET_PATH: {   // forget the saved route: the next message goes by flood and finds a fresh one
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Not in your contacts"); break; }
      the_mesh->resetPathTo(*c); meshmapMarkContactsDirty();
      for (int i = 0; i < g_model.nContacts; i++) if (!memcmp(g_model.contacts[i].key, a.key, 6)) g_model.contacts[i].route = 0;
      _view->toast("Route reset: next message finds a new one");
      break;
    }
    case ACT_DEL_SELECTED: {   // Contacts > Select > Delete N
      MMModel& m = g_model; int done = 0;
      for (int k = 0; k < _view->nSel; k++) {
        const uint8_t* key = _view->selKeys[k];
        ContactInfo* c = the_mesh->lookupContactByPubKey(key, 6);
        if (!c || !the_mesh->removeContact(*c)) continue;
        done++;
        for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, key, 6)) { memmove(&m.contacts[i], &m.contacts[i + 1], sizeof(MMContact) * (m.nContacts - i - 1)); m.nContacts--; break; }
        for (int i = 0; i < m.nNodes; i++) if (!memcmp(m.nodes[i].key, key, 6)) m.nodes[i].inContacts = false;
        for (int i = 0; i < m.nWhere; i++) if (!memcmp(m.where[i].key, key, 6)) { memmove(&m.where[i], &m.where[i + 1], sizeof(MMWhere) * (m.nWhere - i - 1)); m.nWhere--; break; }
      }
      if (done) meshmapMarkContactsDirty();
      _view->nSel = 0; _view->selMode = false; _view->screen = SCR_NODES;
      char t[40]; snprintf(t, sizeof(t), "Deleted %d contact%s", done, done == 1 ? "" : "s"); _view->toast(t);
      break;
    }
    case ACT_ADD_BY_KEY: {   // "64-hex-key name": add a person by their code
      if (!a.text || strlen(a.text) < 66) break;
      ContactInfo nc; memset(&nc, 0, sizeof(nc));
      uint8_t pk[PUB_KEY_SIZE];
      if (!mesh::Utils::fromHex(pk, PUB_KEY_SIZE, String(a.text).substring(0, 64).c_str())) { _view->toast("That code didn't work"); break; }
      if (the_mesh->lookupContactByPubKey(pk, PUB_KEY_SIZE)) { _view->toast("Already in your contacts"); break; }
      nc.id = mesh::Identity(pk);
      char nm[32]; cleanText(nm, sizeof(nm), a.text + 65); strncpy(nc.name, nm, sizeof(nc.name) - 1);
      nc.type = ADV_TYPE_CHAT; nc.out_path_len = OUT_PATH_UNKNOWN;   // no route yet: first messages go by flood
      nc.lastmod = the_mesh->getRTCClock()->getCurrentTime();
      if (!the_mesh->addContact(nc)) { _view->toast("Contact list full"); break; }
      meshmapMarkContactsDirty(); _nextPlaces = 0;
      char t[48]; snprintf(t, sizeof(t), "Added %s", nm); _view->toast(t);
      break;
    }
    case ACT_DEL_CONTACT: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) { _view->toast("Already gone"); break; }
      char nm[32]; cleanText(nm, sizeof(nm), c->name);
      if (the_mesh->removeContact(*c)) {
        meshmapMarkContactsDirty();
        MMModel& m = g_model;
        for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, a.key, 6)) { memmove(&m.contacts[i], &m.contacts[i + 1], sizeof(MMContact) * (m.nContacts - i - 1)); m.nContacts--; break; }
        for (int i = 0; i < m.nNodes; i++) if (!memcmp(m.nodes[i].key, a.key, 6)) m.nodes[i].inContacts = false;
        for (int i = 0; i < m.nWhere; i++) if (!memcmp(m.where[i].key, a.key, 6)) { bool tr = m.where[i].trackMin; memmove(&m.where[i], &m.where[i + 1], sizeof(MMWhere) * (m.nWhere - i - 1)); m.nWhere--; if (tr) saveTracked(); break; }
        char t[48]; snprintf(t, sizeof(t), "Deleted %s", nm); _view->toast(t);
        _view->screen = SCR_NODES;
      } else _view->toast("Couldn't delete it");
      break;
    }
    case ACT_ADVERT_ZERO:
    case ACT_ADVERT_FLOOD: {
      mesh::Packet* pkt;
      if (_node_prefs->advert_loc_policy == ADVERT_LOC_NONE) pkt = the_mesh->createSelfAdvert(_node_prefs->node_name);
      else pkt = the_mesh->createSelfAdvert(_node_prefs->node_name, sensors.node_lat, sensors.node_lon);
      if (!pkt) { _view->toast("Advert failed"); break; }
      if (a.type == ACT_ADVERT_FLOOD) { the_mesh->sendFlood(pkt); _view->toast("Flood advert sent"); }
      else { the_mesh->sendZeroHop(pkt); _view->toast("Advert sent"); }
      break;
    }
    case ACT_CALIBRATE:
      _view->screen = SCR_CAL; _view->calStep = 0;
      break;
    case ACT_SWITCH_FW: {
      const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, NULL);
      if (p && esp_ota_set_boot_partition(p) == ESP_OK) {
        _view->toast("Switching to Meshtastic", 5000);
        g_model.nowMs = millis(); _view->draw();
        xSemaphoreTake(_pushLock, pdMS_TO_TICKS(500)); _tft->push(_fbmem, _fb->width(), _fb->height()); xSemaphoreGive(_pushLock);
        delay(600);
        esp_restart();
      } else _view->toast("No Meshtastic found");
      break;
    }
    case ACT_BRIGHTNESS:
      if (_tft) _tft->setBrightness(g_settings.bright);
      saveSettings();
      break;
    case ACT_PING_CLEAR: {
      MMModel& m = g_model;
      m.nPings = 0; m.pingHead = 0; m.lastResult[0] = 0;
      savePings();
#ifdef MESHMAP_TDECK
      mmHistClear(m);
#endif
      _view->toast("All pings deleted");
      _dirty = true;
      break;
    }
    case ACT_SET_CLOCK:
      if (a.ts > CLOCK_VALID) {
        the_mesh->getRTCClock()->setCurrentTime(a.ts);
        _clockSure = true; _clkLastEpoch = a.ts; _clkLastMs = millis();
        sync(); _view->toast("Clock set");
      }
      break;
    case ACT_SAVER_PREVIEW:
      _evTail = _evHead;           // nothing left over to wake it straight away
      setSaver(true);
      break;
    case ACT_SET_TARGET: {
      MMModel& m = g_model;
      memcpy(m.target, a.key, 6);
      snprintf(m.targetName, sizeof(m.targetName), "%s", a.text ? a.text : "");
      saveSettings();
      char t[48];
      if (m.hasTarget()) snprintf(t, sizeof(t), "Mapping %s", m.targetName); else strcpy(t, "Mapping any repeater");
      _view->toast(t);
      break;
    }
    case ACT_ROOM_OPEN: {   // opened a room: log in with its saved password, if there is one
      if (_view->roomLoggedIn(a.key) || _roomPending) break;
      const char* sp = savedPass(a.key);
      memcpy(g_model.roomKey, a.key, 6); g_model.roomMsg[0] = 0; g_model.roomState = 0;
      if (sp) { _roomRetried = false; _roomTried[0] = 0; roomLogin(a.key, sp, true); }
      break;
    }
    case ACT_ROOM_LOGIN:   // the password you typed wins over an automatic login still waiting
      _roomPending = false; _roomRetried = false; _roomTried[0] = 0;
      roomLogin(a.key, a.text ? a.text : "", false);
      break;
    case ACT_SAVE_SETTINGS:
      saveSettings();
      break;
    case ACT_PING:
      startPing();
      break;
    case ACT_REP_OPEN: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) {   // heard but not a contact yet: add it first
        for (int i = 0; i < 12 && !c; i++) {
          if (!_pending[i].used || memcmp(_pending[i].c.id.pub_key, a.key, 6)) continue;
          ContactInfo nc = _pending[i].c; nc.lastmod = the_mesh->getRTCClock()->getCurrentTime();
          if (the_mesh->addContact(nc)) { meshmapMarkContactsDirty(); _pending[i].used = false; g_model.node(a.key).inContacts = true; }
          c = the_mesh->lookupContactByPubKey(a.key, 6);
        }
      }
      if (!c) { _view->toast("Wait for its next advert"); break; }
      MMRep& r = g_model.rep;
      const bool askPass = a.ch == 1;   // room admin: the saved password is the room's guest one, so ask
      if (memcmp(r.key, a.key, 6) || (askPass && !r.admin)) {   // a different repeater (or a guest session): fresh session
        memset(&r, 0, sizeof(r)); memcpy(r.key, a.key, 6);
        cleanText(r.name, sizeof(r.name), c->name);
      }
      _view->screen = SCR_REPEATER;
      if ((r.state == 0 || r.state == 3) && !_repKind && !askPass) {
        const char* sp = savedPass(r.key);
        if (sp) {
          snprintf(_repPass, sizeof(_repPass), "%s", sp);
          _repRetried = false; _repAuto = true; r.state = 1;
          if (!repSend(1)) { r.state = 3; _repAuto = false; }
        }
      }
      break;
    }
    case ACT_REP_LOGIN:
      if (_repKind) break;
      snprintf(_repPass, sizeof(_repPass), "%s", a.text ? a.text : "");
      _repRetried = false;
      _repAuto = false;
      g_model.rep.state = 1;
      if (!repSend(1)) g_model.rep.state = 3;
      break;
    case ACT_PIN_TOGGLE:
      g_model.setPin(a.key, !g_model.isPinned(a.key));
      savePins();
      break;
    case ACT_REP_STATUS: if (!_repKind) repSend(2); break;
    case ACT_REP_NEIGH: if (!_repKind) repSend(3); break;
    case ACT_REP_CLI:
      if (_repKind || !a.text || !a.text[0]) break;
      snprintf(_repCmd, sizeof(_repCmd), "%s", a.text);
      repSend(4);
      break;
    case ACT_JOIN_HASHTAG: {
      // same as the phone app: lowercase, no spaces, leading '#', key = first 16 bytes of sha256(name)
      char name[32]; int j = 0;
      name[j++] = '#';
      for (const char* p = a.text; *p && j < 31; p++) {
        char ch = *p;
        if (ch == ' ' || ch == '#') continue;
        if (ch >= 'A' && ch <= 'Z') ch += 32;
        name[j++] = ch;
      }
      name[j] = 0;
      if (j < 2) { _view->toast("Enter a channel name"); break; }
      uint8_t key[32];
      mesh::Utils::sha256(key, 32, (const uint8_t*)name, strlen(name));
      addChannel(name, key);
      dropJoinedFound(the_mesh); _dirty = true;
      break;
    }
    case ACT_ADD_PUBLIC:
      addChannel("Public", PUBLIC_PSK);
      break;
    case ACT_NODE: {
      ContactInfo* c = the_mesh->lookupContactByPubKey(a.key, 6);
      if (!c) {
        for (int i = 0; i < 12; i++) {
          if (!_pending[i].used || memcmp(_pending[i].c.id.pub_key, a.key, 6)) continue;
          ContactInfo nc = _pending[i].c;
          nc.lastmod = the_mesh->getRTCClock()->getCurrentTime();
          if (the_mesh->addContact(nc)) {
            meshmapMarkContactsDirty();
            _pending[i].used = false;
            MMNode& n = g_model.node(a.key); n.inContacts = true;
            char t[48]; snprintf(t, sizeof(t), "Added %s", n.name);
            _view->toast(t);
            c = the_mesh->lookupContactByPubKey(a.key, 6);
          } else { _view->toast("Contact list full"); break; }
          break;
        }
        if (!c) { _view->toast("Wait for its next advert"); break; }
      }
      _nextPlaces = 0;                                      // refresh the contact list now (Rooms tab, ping targets)
      if (c->type == 1) _view->openConv(true, -1, a.key);   // chat node: open a DM
      else if (c->type == 3) {                              // room server: open it and log in (saved password, or ask)
        _view->chatsMode = 2; _view->openConv(true, -1, a.key);
        if (!_view->roomLoggedIn(a.key) && !_roomPending) {
          memcpy(g_model.roomKey, a.key, 6); g_model.roomMsg[0] = 0; g_model.roomState = 0;
          const char* sp = savedPass(a.key);
          if (sp) { _roomRetried = false; _roomTried[0] = 0; roomLogin(a.key, sp, true); }
        }
      }
      break;
    }
    case ACT_SET_NAME:
      if (a.text && a.text[0]) {
        snprintf(_node_prefs->node_name, sizeof(_node_prefs->node_name), "%s", a.text);
        the_mesh->savePrefs();
        sync();
        _view->toast("Name saved");
      }
      break;
    case ACT_APPLY_RADIO:
      if (a.preset == 0) { _node_prefs->freq = 910.525f; _node_prefs->bw = 62.5f; _node_prefs->sf = 7; _node_prefs->cr = 5; }   // MeshCore's USA/Canada preset
      else if (a.preset == 1 && a.freq > 100 && a.bw > 0 && a.sf >= 7 && a.sf <= 12 && a.cr >= 5 && a.cr <= 8) {
        _node_prefs->freq = a.freq; _node_prefs->bw = a.bw; _node_prefs->sf = a.sf; _node_prefs->cr = a.cr;
      }
      if (a.power >= 1 && a.power <= MAX_LORA_TX_POWER) _node_prefs->tx_power_dbm = a.power;
      if (a.hash >= 1 && a.hash <= 3) _node_prefs->path_hash_mode = a.hash - 1;
      the_mesh->savePrefs();
      radio_driver.setParams(_node_prefs->freq, _node_prefs->bw, _node_prefs->sf, _node_prefs->cr);
      radio_driver.setTxPower(_node_prefs->tx_power_dbm);
      sync();
      _view->toast("Radio set");
      break;
    case ACT_PING_DEL: {
      bool any = false;
      ringRemoveIf(g_model, [&](const MMPing& q, int) { bool d = q.lat == a.lat && q.lon == a.lon && q.ts == a.ts; any |= d; return d; });
      if (any) savePings();
#ifdef MESHMAP_TDECK
      mmHistDelete(g_model, a.lat, a.lon, a.ts);
#endif
      _view->toast("Ping deleted");
      break;
    }
    case ACT_THEME:
      g_saved.theme = a.ch >= 0 && a.ch < mmThemeCount() ? a.ch : 0;
      mmSetTheme(g_saved.theme);
      saveSettings();
      break;
    case ACT_ROTATE: {
      g_saved.rot = a.ch & 3;                         // the direction picked on the Rotate page
      g_model.rot = g_saved.rot;
      if (_tft) _tft->setRotation(g_saved.rot);
      _view->setOrientation((g_saved.rot & 1) == 0);
      saveSettings();
      _view->screen = SCR_CAL; _view->calStep = 0;   // touch has to match the new way up
      break;
    }
    case ACT_GPS_TOGGLE:
      setGps(!gpsEnabled());
      _view->toast(gpsEnabled() ? "GPS on" : "GPS off");
      sync();
      break;
    case ACT_AUTO_TOGGLE: {
      MMModel& m = g_model;
      m.autoPing = !m.autoPing;
      if (m.autoPing) {
        uint32_t t = the_mesh->getRTCClock()->getCurrentTime();
        m.driveTs = t > CLOCK_VALID ? t : 0;           // a new drive starts now (for "this drive only")
        if (!m.gpsFix) { _view->toast(m.gpsOn ? "Auto on: pings once GPS has a fix" : "Auto on: turn GPS on", 3000); break; }
        _view->toast("Auto ping: now, then every 75 m", 2500);
        if (!m.pinging) startPing();                      // don't wait for the first 75 m
      } else _view->toast("Auto ping off", 2500);
      break;
    }
    default: break;
  }
}

void UITask::finishCal() {
  int tx[3], ty[3];
  for (int i = 0; i < 3; i++) MMView::calTarget(i, tx[i], ty[i]);
  int (*r)[2] = _calRaw;
  bool swap = abs(r[1][1] - r[0][1]) > abs(r[1][0] - r[0][0]);
  float a0 = swap ? r[0][1] : r[0][0], a1 = swap ? r[1][1] : r[1][0];
  float b0 = swap ? r[0][0] : r[0][1], b2 = swap ? r[2][0] : r[2][1];
  if (fabsf(a1 - a0) < 30 || fabsf(b2 - b0) < 20) {   // taps too close together: try again
    _view->calStep = 0;
    _view->toast("Missed - let's try again");
    return;
  }
  g_saved.swap = swap;
  g_saved.ax = (tx[1] - tx[0]) / (a1 - a0); g_saved.bx = tx[0] - g_saved.ax * a0;
  g_saved.ay = (ty[2] - ty[0]) / (b2 - b0); g_saved.by = ty[0] - g_saved.ay * b0;
  g_haveCal = true;
  saveSettings();
  _view->screen = SCR_HOME;
  _view->toast("Touch ready");
}

// Touch is read and tracked here every 15 ms, but anything that touches the screens is
// queued and done in processInput() while holding the UI lock (the render task draws on
// the other core). That way the radio loop never waits for a frame to finish drawing.
void UITask::queue(uint8_t type, int16_t x, int16_t y) {
  if (type == EV_DRAG && _evHead != _evTail) {   // finger still moving: add to the waiting drag, so none is lost
    Ev& l = _ev[(_evHead + 15) % 16];
    if (l.type == EV_DRAG) { l.x += x; l.y += y; return; }
  }
  int n = (_evHead + 1) % 16;
  if (n == _evTail) return;          // full: drop
  _ev[_evHead].type = type; _ev[_evHead].x = x; _ev[_evHead].y = y;
  _evHead = n;
}

void UITask::handleTouch() {
  if (!_touch.ok || !_view) return;
  int rx, ry;
  bool t = _touch.get(rx, ry);
  MMScreen scr = _view->screen;
  if (t) {
    _upCount = 0;
    int x, y; mapTouch(rx, ry, x, y);
    if (!_down) {
      _down = true; _dragging = false; _sx = x; _sy = y; _lastX = x; _lastY = y; _downScr = scr;
      _rawSumX = 0; _rawSumY = 0; _rawN = 0;
      _wakeTouch = !_screenOn || (_view && _view->saver);
      wake();
      if (!_wakeTouch && scr == SCR_KEYBOARD) queue(EV_TAP, x, y);   // keys act on press
    } else {
      _lastInput = millis();
      if (!_dragging && (abs(y - _sy) > 10 || (scr == SCR_MAP && abs(x - _sx) > 10)) && scr != SCR_KEYBOARD && scr != SCR_CAL) _dragging = true;
      if (_dragging) { if (x != _lastX || y != _lastY) queue(EV_DRAG, x - _lastX, y - _lastY); _lastX = x; _lastY = y; }
    }
    if (_rawN < 64) { _rawSumX += rx; _rawSumY += ry; _rawN++; }
    return;
  }
  if (!_down) return;
  if (++_upCount < 2) return;   // debounce release
  _down = false;
  if (_wakeTouch) { _wakeTouch = false; return; }
  if (scr == SCR_CAL) { if (_rawN) queue(EV_CAL, _rawSumX / _rawN, _rawSumY / _rawN); return; }
  // Keys already acted on press. If the press changed the screen (Send closes the keyboard),
  // the release must not count as a second tap on whatever is under the finger now.
  if (_downScr == SCR_KEYBOARD || scr == SCR_KEYBOARD || _dragging || scr != _downScr) { _dirty = true; return; }
  queue(EV_TAP, _sx, _sy);
}

void UITask::processInput() {
  while (_evTail != _evHead) {
    Ev e = _ev[_evTail]; _evTail = (_evTail + 1) % 16;
    g_model.nowMs = millis();
    if (e.type == EV_TAP) doAction(_view->tap(e.x, e.y));
    else if (e.type == EV_DRAG) _view->drag(e.y, e.x);
    else if (e.type == EV_CAL && _view->screen == SCR_CAL) {
      _calRaw[_view->calStep][0] = e.x; _calRaw[_view->calStep][1] = e.y;
      if (++_view->calStep >= 3) finishCal();
    } else if (e.type == EV_BTN_CLICK) {
#ifdef MESHMAP_TDECK
      if (_screenOn) doAction(_view->ballClick());   // trackball click: tap whatever is highlighted
#else
      if (_screenOn) { if (_view->screen == SCR_CAL) _view->screen = SCR_HOME; else _view->nextTab(); }   // click skips touch setup
#endif
    }
    else if (e.type == EV_BTN_LONG) { _view->screen = SCR_CAL; _view->calStep = 0; }
    else if (e.type == EV_LOCK) {
      if (g_settings.saverKind) { _evTail = _evHead; setSaver(true); }
      else _lastInput = millis() - (g_settings.sleepS ? g_settings.sleepS : 60) * 1000UL - 1000;   // screen off on the next check
      if (!g_settings.sleepS && !g_settings.saverKind) { _screenOn = false; xSemaphoreTake(_pushLock, portMAX_DELAY); _tft->turnOff(); xSemaphoreGive(_pushLock); }
      return;
    }
    else if (e.type == EV_SWITCH) { MMAction a; a.type = ACT_SWITCH_FW; doAction(a); }
    else if (e.type == EV_KEY) doAction(_view->key((char)e.x));
    else if (e.type == EV_BALL) _view->ball(e.x, e.y);
    _dirty = true;
  }
}

void UITask::renderTask(void* arg) {
  UITask* self = (UITask*)arg;
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    xSemaphoreTake(self->_lock, portMAX_DELAY);
    g_model.nowMs = millis();
    { char b[28]; snprintf(b, sizeof(b), "draw screen %d", (int)self->_view->screen); meshmapStageRender(b); }
    self->_view->draw();
    xSemaphoreGive(self->_lock);          // taps can be handled while the frame is sent
    xSemaphoreTake(self->_pushLock, portMAX_DELAY);
    meshmapStageRender("push");
    self->_tft->push(self->_fbmem, self->_fb->width(), self->_fb->height());
    meshmapStageRender("idle");
    xSemaphoreGive(self->_pushLock);
  }
}

void UITask::loop() {
  uint32_t now = millis();
  g_model.nowMs = now;
  stageUI("ui loop");

#if defined(PIN_USER_BTN)
  int ev = user_btn.check();
  if (ev == BUTTON_EVENT_CLICK) { if (_screenOn && !(_view && _view->saver)) queue(EV_BTN_CLICK, 0, 0); wake(); }
#ifdef MESHMAP_TDECK
  else if (ev == BUTTON_EVENT_LONG_PRESS) { if (!_screenOn) wake(); else queue(EV_LOCK, 0, 0); }   // hold the trackball: lock (screensaver, or screen off)
#else
  else if (ev == BUTTON_EVENT_LONG_PRESS) { wake(); queue(EV_BTN_LONG, 0, 0); }
#endif
  else if (ev == BUTTON_EVENT_DOUBLE_CLICK) {
    wake(); MMAction a; a.type = ACT_ADVERT_ZERO;
    if (_view && xSemaphoreTake(_lock, pdMS_TO_TICKS(400))) { doAction(a); xSemaphoreGive(_lock); }
  }
#endif

#if defined(MESHMAP_DUALBOOT) && !defined(MESHMAP_TDECK)
  {   // hold the "35" button 3 s: switch to Meshtastic
    static uint32_t held = 0;
    if (digitalRead(35) == LOW) {
      if (!held) { held = now | 1; wake(); if (_view) _view->toast("Hold 3 s for Meshtastic", 3000); }
      else if (now - held > 3000 && _view) { held = 0; queue(EV_SWITCH, 0, 0); }
    } else held = 0;
  }
#endif
  if (now >= _nextTouch) { _nextTouch = now + 15; stageUI("touch"); handleTouch(); }
#ifdef MESHMAP_TDECK
  _keys.poll();
  if (now >= _nextKeys) {
    _nextKeys = now + 20;
    stageUI("keys");
    char c = _keys.ok ? _keys.key() : 0;
    int bx, by; bool bc; _keys.ball(bx, by, bc);
    {   // keyboard light: on / off / on for 10 s after each key press (always off with the screen)
      static uint32_t litUntil = 0; static int8_t lit = -1;
      if (c) litUntil = now + 10000;
      bool want = _screenOn && (g_settings.kbLight == 0 || (g_settings.kbLight == 2 && (int32_t)(litUntil - now) > 0));
      if (want != (lit == 1)) { _keys.light(want ? 200 : 0); lit = want ? 1 : 0; }
    }
    if (c || bx || by) {
      bool wasOn = _screenOn && !(_view && _view->saver);   // the key that ends the screensaver isn't typed either
      wake(); _lastInput = now;
      if (wasOn) {                      // the key that wakes the screen is not typed
        if (c) queue(EV_KEY, (uint8_t)c, 0);
        if (bx || by) queue(EV_BALL, bx, by);
      }
    }
  }
#endif
  stageUI("sync");
  if (now >= _nextSync) { _nextSync = now + 1000; sync(); if (_view && _view->screen != SCR_KEYBOARD) _dirty = true; }

  if (_msgsDirtyAt && now - _msgsDirtyAt > 3000) { _msgsDirtyAt = 0; saveMsgs(); }
  if (_namesDirtyAt && now - _namesDirtyAt > 10000) { _namesDirtyAt = 0; saveNames(); }
  MMModel& m = g_model;
  if (m.pinging && now - m.pingStartMs >= m.pingWindowMs) finishPing();
  if (m.autoPing && m.gpsFix && !m.pinging && now - _lastPingMs > 30000 &&
      (_lastPingMs == 0 || distM(_lastPingLat, _lastPingLon, m.lat, m.lon) > 75)) startPing();
  stageUI("track");
  if (now >= _nextTrack && m.gpsFix) {
    _nextTrack = now + 5000;
    if (m.nTrack == 0) m.addTrack(m.lat, m.lon);
    else {
      int k = (m.trackHead - 1 + MM_MAX_TRACK) % MM_MAX_TRACK;
      if (distM(m.track[k][0], m.track[k][1], m.lat, m.lon) > 15) m.addTrack(m.lat, m.lon);
    }
  }
  stageUI("places");
  if (now >= _nextPlaces && the_mesh) {
    _nextPlaces = now + 20000;
    ContactsIterator it = the_mesh->startContactsIterator();
    ContactInfo c; int n = 0, nc = 0;
    while (it.hasNext(the_mesh, c)) {
      if (nc < MM_MAX_CONTACTS) {
        memcpy(m.contacts[nc].key, c.id.pub_key, 6); m.contacts[nc].type = c.type;
        m.contacts[nc].flags = c.flags; m.contacts[nc].lat = c.gps_lat; m.contacts[nc].lon = c.gps_lon;
        m.contacts[nc].route = c.out_path_len == OUT_PATH_UNKNOWN ? 0 : (c.out_path_len & 63) + 1;
        cleanText(m.contacts[nc].name, sizeof(m.contacts[nc].name), c.name); nc++;
      }
      if (n >= MM_MAX_PLACES) continue;
      if ((c.type == 2 || c.type == 3) && (c.gps_lat || c.gps_lon)) {
        m.places[n].lat = c.gps_lat; m.places[n].lon = c.gps_lon; m.places[n].type = c.type; memcpy(m.places[n].key, c.id.pub_key, 6);
        cleanText(m.places[n].name, sizeof(m.places[n].name), c.name);
        n++;
      }
    }
    m.nPlaces = n;
    m.nContacts = nc;
  }

  stageUI("battery");
  if (now >= _nextBatt) {
    _nextBatt = now + 10000;
    snprintf(m.dbg, sizeof(m.dbg), "heap %uk, ui stack %u, loop stack %u", (unsigned)(ESP.getFreeHeap() / 1024),
             _renderTaskH ? (unsigned)uxTaskGetStackHighWaterMark(_renderTaskH) : 0, (unsigned)uxTaskGetStackHighWaterMark(NULL));
    g_model.battMv = getBattMilliVolts();
#ifdef AUTO_SHUTDOWN_MILLIVOLTS
    // Only after 2 minutes, and 3 low readings in a row: a missing battery on USB, or
    // one bad ADC read, must never power the radio off. Readings under 2.8 V mean no battery.
    static uint8_t lowCount = 0;
    bool low = now > 120000 && g_model.battMv > 2800 && g_model.battMv < AUTO_SHUTDOWN_MILLIVOLTS && !board.isExternalPowered();
    lowCount = low ? lowCount + 1 : 0;
    if (lowCount >= 3) {
      if (_view && xSemaphoreTake(_lock, pdMS_TO_TICKS(2000))) { _view->toast("Low battery - powering off", 5000); _view->draw(); xSemaphoreTake(_pushLock, pdMS_TO_TICKS(500)); if (_tft) _tft->push(_fbmem, _fb->width(), _fb->height()); xSemaphoreGive(_pushLock); }
      delay(3000);
      _board->powerOff();
    }
#endif
  }

  if (now >= _nextAckCheck) {
    _nextAckCheck = now + 2000;
    for (int i = 0; i < g_model.nMsgs && i < 40; i++) {
      MMMsg& m = g_model.msg(i);
      bool retrying = false; for (auto& d : _retry) if (d.on && d.ack == m.ts) retrying = true;
      if (m.out && m.ch < 0 && m.hops == 0 && m.ts && !retrying && now - m.ms > 90000) { m.hops = 2; _msgsDirtyAt = millis() | 1; _dirty = true; }
    }
  }
  stageUI("discover");
  // discover request goes out a moment after the channel ping, once its repeats are back
  if (_repKind && (int32_t)(now - _repUntil) >= 0) repTimeout();
  retryTick(now);
  locTick(now);
  if (!g_addDefaulted && the_mesh && _node_prefs) {   // don't save everyone who adverts: only contacts you add (the phone app can switch it back)
    g_addDefaulted = 1;
    _node_prefs->manual_add_contacts |= 1;
    the_mesh->savePrefs();
    saveSettings2();
  }
  if (_roomPending && (int32_t)(now - _roomUntil) >= 0) {
    _roomPending = false; g_model.roomState = 3;
    ContactInfo* c = the_mesh->lookupContactByPubKey(g_model.roomKey, 6);
    if (c && c->out_path_len != OUT_PATH_UNKNOWN && !_roomRetried) {   // stale route: forget it and try once through the mesh
      the_mesh->resetPathTo(*c); _roomRetried = true;
      char pw[32]; snprintf(pw, sizeof(pw), "%s", _roomPass);
      roomLogin(g_model.roomKey, pw, _repAuto);
      if (_roomPending) snprintf(g_model.roomMsg, sizeof(g_model.roomMsg), "No answer direct, trying through the mesh...");
    } else snprintf(g_model.roomMsg, sizeof(g_model.roomMsg), "No answer (tried %s). Wrong password or out of range", _roomTried);
    _dirty = true;
  }
  if (_neighAt && (int32_t)(now - _neighAt) >= 0 && !_repKind) { _neighAt = 0; repSend(3); }
  if (_discoverAt && (int32_t)(now - _discoverAt) >= 0) {
    _discoverAt = 0;
    if (g_model.pinging) {
      uint8_t req[10] = {0x80, 1 << 2, _pingTag[0], _pingTag[1], _pingTag[2], _pingTag[3], 0, 0, 0, 0};
      mesh::Packet* pkt = the_mesh->createControlData(req, sizeof(req));
      if (pkt) { the_mesh->sendZeroHop(pkt); _sentOk = true; }
    }
  }

  if (!_view || !_tft) { stageUI("outside UI (no view)"); return; }
  stageUI("screen work");
  // everything below touches the screen: only when the render task isn't drawing
  if (!xSemaphoreTake(_lock, 0)) { stageUI("outside UI (mesh/GPS/BLE)"); return; }
  processInput();
  if (_wakeReq) {
    _wakeReq = false;
    if (_view->saver) setSaver(false);
    if (!_screenOn) {
      setCpuFrequencyMhz(240);
      xSemaphoreTake(_pushLock, portMAX_DELAY);
      _screenOn = true; _tft->turnOn(); _tft->setBrightness(g_settings.bright);
      xSemaphoreGive(_pushLock);
    }
  }
  stageUI("sleep check");
  // sleep. _lastInput can be a few ms newer than now: compare signed.
  {
    int32_t idle = (int32_t)(millis() - _lastInput);
    uint32_t sv = MM_SAVER_S[g_settings.saverIdx < MM_N_SAVER ? g_settings.saverIdx : 1];
    if (_screenOn && !_view->saver && g_settings.saverKind && _view->screen != SCR_CAL && _view->screen != SCR_KEYBOARD &&
        (!g_settings.sleepS || sv < g_settings.sleepS) && idle > (int32_t)sv * 1000) setSaver(true);
  }
  if (_screenOn && g_settings.sleepS && _view->screen != SCR_CAL &&
      (int32_t)(millis() - _lastInput) > (int32_t)g_settings.sleepS * 1000) {
    if (_view->saver) { _view->saver = false; }
    _screenOn = false;
    xSemaphoreTake(_pushLock, portMAX_DELAY);
    _tft->turnOff();
    xSemaphoreGive(_pushLock);
    setCpuFrequencyMhz(80);    // screen off: back to the stock low-power speed
  }
  xSemaphoreGive(_lock);
  if (!_screenOn) { stageUI("outside UI (screen off)"); return; }

  if (_view->saver) { if (now - _lastDraw >= (uint32_t)_view->saverInterval()) _dirty = true; }
  else if (_view->screen == SCR_HOME && now - _lastDraw >= 250) _dirty = true;
  if (_view->screen == SCR_MAP && g_model.pinging && now - _lastDraw >= 500) _dirty = true;
  if (_view->screen == SCR_MAP && _view->mapPreview && now - _lastDraw >= 170) _dirty = true;   // drag stopped: draw it properly
  if (_dirty && now - _lastDraw >= 40u) {
    _dirty = false;
    _lastDraw = now;
    stageUI("notify render");
    if (_renderTaskH) xTaskNotifyGive(_renderTaskH);   // drawn on the other core
    else {                                             // no screen task: draw here
      xSemaphoreTake(_lock, portMAX_DELAY);
      g_model.nowMs = millis();
      _view->draw();
      xSemaphoreGive(_lock);
      xSemaphoreTake(_pushLock, portMAX_DELAY);
      _tft->push(_fbmem, _fb->width(), _fb->height());
      xSemaphoreGive(_pushLock);
    }
  }
  stageUI("outside UI (mesh/GPS/BLE)");
}
