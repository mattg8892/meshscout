#ifdef MESHMAP_TDECK
#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <PNGdec.h>
#include <utility>
#include <new>
#include "sd_tiles.h"

extern SPIClass spi;
void meshmapStageRender(const char* s);                  // the radio's bus, shared with the screen and the card
#define SD_CS 39

// decoded tiles kept in PSRAM (128 KB each)
#define TILE_SLOTS 20
#define MISS_SLOTS 512
#define MAX_PNG (200 * 1024)
struct Slot { int z = -1, x = 0, y = 0; uint32_t used = 0; uint16_t* px = nullptr; };
static Slot s_slots[TILE_SLOTS];
static uint32_t s_miss[MISS_SLOTS]; static int s_missHead = 0;
static uint32_t s_tick = 0;
static uint8_t* s_png = nullptr;      // file bytes
static PNG* s_dec = nullptr;        // ~45 KB: lives in PSRAM, internal RAM is tight on the T-Deck
static uint16_t* s_dst = nullptr;
static bool s_recolor = false;
// Dark tile -> light tile: flip how bright each pixel is but keep its color (navy -> pale blue-grey, white roads -> dark grey)
static inline uint16_t toLight(uint16_t c) {
  int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
  int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
  int k = 255 - (mx + mn);
  r += k; g += k; b += k;
  r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
  // softer (roads dark grey, not black) and a touch warmer, like paper
  r = 56 + r * 190 / 255; g = 54 + g * 186 / 255; b = 48 + b * 180 / 255;
  return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static uint32_t tkey(int z, int x, int y) { return ((uint32_t)z << 27) ^ ((uint32_t)x << 13) ^ (uint32_t)y ^ ((uint32_t)x >> 19) * 2654435761u; }

static void drawLine(PNGDRAW* d) {
  if (d->y < 256 && d->iWidth == 256) {
    uint16_t* row = s_dst + d->y * 256;
    s_dec->getLineAsRGB565(d, row, PNG_RGB565_LITTLE_ENDIAN, 0xffffffff);
    if (s_recolor) for (int i = 0; i < 256; i++) row[i] = toLight(row[i]);
  }
}
// PNGdec's callback returns void in older versions and int in newer ones: accept either
template <typename R> struct DrawCb;
template <> struct DrawCb<void> { static void f(PNGDRAW* d) { drawLine(d); } };
template <> struct DrawCb<int> { static int f(PNGDRAW* d) { drawLine(d); return 1; } };
using DrawRet = decltype(std::declval<PNG_DRAW_CALLBACK*>()(nullptr));

bool SDTiles::begin() {
  pinMode(SD_CS, OUTPUT); digitalWrite(SD_CS, HIGH);
  // the card shares the bus with the screen and radio: start slow (LilyGO's own examples
  // use well under 1 MHz to start), then read at the speed that worked
  static const uint32_t speeds[] = {4000000, 1000000, 400000};
  for (uint32_t hz : speeds) {
    cardOk = SD.begin(SD_CS, spi, hz);
    if (cardOk) break;
    SD.end();
    spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);   // in case SD.end() released the shared bus
    delay(50);
  }
  if (!cardOk) { snprintf(status, sizeof(status), "SD card not readable (format it FAT32)"); return false; }
  snprintf(status, sizeof(status), "SD card %u GB, no /maps folder", (unsigned)(SD.cardSize() / 1000000000ULL));
  if (SD.exists("/maps/meshmap")) strcpy(style, "meshmap");
  else {
    File root = SD.open("/maps");
    if (root && root.isDirectory()) {
      for (File f = root.openNextFile(); f; f = root.openNextFile()) {
        if (f.isDirectory() && f.name()[0] != '.') {
          const char* n = strrchr(f.name(), '/'); n = n ? n + 1 : f.name();
          snprintf(style, sizeof(style), "%s", n); f.close(); break;
        }
        f.close();
      }
    }
    if (root) root.close();
  }
  if (!style[0]) return false;
  hasLight = SD.exists("/maps/meshmap-light");
  if (!strcmp(style, "meshmap") && !SD.exists("/maps/meshmap/8") && hasLight) strcpy(style, "meshmap-light");
  char p[48];
  for (int z = 0; z <= 19; z++) {
    snprintf(p, sizeof(p), "/maps/%s/%d", style, z);
    if (SD.exists(p)) { if (z < zMin) zMin = z; if (z > zMax) zMax = z; }
  }
  if (zMax < 0) return false;
  if (zMax > MAX_Z) zMax = MAX_Z;   // a full pack's zoom 14 is ignored
  zReal = zMax; zMax += EXTRA_Z;    // two more steps in: the most detailed tiles, enlarged
  if (zMin < zMax - 11) zMin = zMax - 11;
  snprintf(status, sizeof(status), "SD map \"%s\" zoom %d-%d", style, zMin, zMax);    // keep the zoom list short enough to step through
  for (int i = 0; i < MISS_SLOTS; i++) s_miss[i] = 0xFFFFFFFF;
  return true;
}

void SDTiles::setLight(bool light) {
  if (!cardOk) return;
  if (!hasLight) {   // only the dark pack: light mode recolors it as tiles load
    bool want = light && !strcmp(style, "meshmap");
    if (want == recolor) return;
    recolor = s_recolor = want;
    for (auto& sl : s_slots) sl.z = -1;                   // reload what's on screen in the new look
    return;
  }
  bool isLight = !strcmp(style, "meshmap-light");
  if (light == isLight) return;
  if (!light && !SD.exists("/maps/meshmap")) return;      // only a light pack on the card
  if (isLight || !strcmp(style, "meshmap")) strcpy(style, light ? "meshmap-light" : "meshmap");
  else return;                                            // someone else's map pack: leave it alone
  for (auto& sl : s_slots) sl.z = -1;                     // forget tiles from the other style
  for (int i = 0; i < MISS_SLOTS; i++) s_miss[i] = 0xFFFFFFFF;
  char p[48]; int lo = 99, hi = -1;
  for (int z = 0; z <= 19; z++) { snprintf(p, sizeof(p), "/maps/%s/%d", style, z); if (SD.exists(p)) { if (z < lo) lo = z; if (z > hi) hi = z; } }
  if (hi > MAX_Z) hi = MAX_Z;
  if (hi >= 0) { zReal = hi; zMax = hi + EXTRA_Z; zMin = lo < zMax - 11 ? zMax - 11 : lo; }
}

const uint16_t* SDTiles::get(int z, int x, int y) {
  if (zMax < 0 || z < zMin || z > zReal) return nullptr;   // past zReal: the map enlarges a parent tile
  s_tick++;
  for (auto& s : s_slots) if (s.z == z && s.x == x && s.y == y && s.px) { s.used = s_tick; return s.px; }
  uint32_t k = tkey(z, x, y);
  for (int i = 0; i < MISS_SLOTS; i++) if (s_miss[i] == k) return nullptr;     // known to be missing
  // free (or oldest) slot
  Slot* slot = &s_slots[0];
  for (auto& s : s_slots) { if (s.z < 0) { slot = &s; break; } if (s.used < slot->used) slot = &s; }
  if (!slot->px) slot->px = (uint16_t*)ps_malloc(256 * 256 * 2);
  if (!s_png) s_png = (uint8_t*)ps_malloc(MAX_PNG);
  if (!s_dec) { void* mem = ps_malloc(sizeof(PNG)); if (mem) s_dec = new (mem) PNG(); }
  if (!s_dec) return nullptr;
  if (!slot->px || !s_png) return nullptr;
  char p[64];
  snprintf(p, sizeof(p), "/maps/%s/%d/%d/%d.png", style, z, x, y);
  meshmapStageRender("sd tile read");
  bool ok = false;
  File f = SD.open(p, FILE_READ);
  if (f) {
    int len = f.size();
    if (len > 0 && len <= MAX_PNG && f.read(s_png, len) == len) {
      s_dst = slot->px;
      if (s_dec->openRAM(s_png, len, DrawCb<DrawRet>::f) == PNG_SUCCESS) {
        if (s_dec->getWidth() == 256 && s_dec->getHeight() == 256) ok = s_dec->decode(nullptr, 0) == PNG_SUCCESS;
        s_dec->close();
      }
    }
    f.close();
  }
  if (!ok) { s_miss[s_missHead] = k; s_missHead = (s_missHead + 1) % MISS_SLOTS; if (f) failed++; slot->z = -1; return nullptr; }
  meshmapStageRender("draw map");
  loaded++;
  slot->z = z; slot->x = x; slot->y = y; slot->used = s_tick;
  return slot->px;
}

// ---------- ping log ----------
#define HIST_DIR "/meshscout"
#define HIST_FILE "/meshscout/pings.bin"
static bool s_histOk = false;
static MMHist toHist(const MMPing& p) {
  MMHist h; memset(&h, 0, sizeof(h));
  h.lat = p.lat; h.lon = p.lon; h.ts = p.ts; h.bestSnr4 = p.bestSnr4; h.heard = p.heard;
  return h;
}
void mmHistClear(MMModel& m) {
  m.nHist = 0; m.histHeard = 0; m.histDel = 0; m.histBase = 0;
  if (SD.cardType() && SD.exists(HIST_FILE)) SD.remove(HIST_FILE);
  File f = SD.open(HIST_FILE, FILE_WRITE); if (f) f.close();   // an empty log, so new pings keep being saved
}
int mmSdReadText(const char* path, char* buf, int cap) {
  if (!SD.cardType() || !SD.exists(path)) return 0;
  File f = SD.open(path, FILE_READ);
  if (!f) return 0;
  int n = f.read((uint8_t*)buf, cap - 1); f.close();
  if (n < 0) n = 0;
  buf[n] = 0; return n;
}
int mmHistLoad(MMModel& m) {
  if (!SD.cardType()) return 0;
  if (!SD.exists(HIST_DIR)) SD.mkdir(HIST_DIR);
  if (!SD.exists(HIST_FILE)) {          // first run: start the log with the pings already in memory, oldest first
    File f = SD.open(HIST_FILE, FILE_WRITE);
    if (!f) return 0;
    for (int i = m.nPings - 1; i >= 0; i--) { MMHist h = toHist(m.ping(i)); f.write((const uint8_t*)&h, sizeof(h)); }
    f.close();
  }
  if (!m.hist) {
    m.hist = (MMHist*)ps_malloc(sizeof(MMHist) * MM_HIST_MAX);
    if (!m.hist) return 0;
    m.histCap = MM_HIST_MAX;
  }
  File f = SD.open(HIST_FILE, FILE_READ);
  if (!f) return 0;
  uint32_t total = f.size() / sizeof(MMHist);
  uint32_t n = total > (uint32_t)m.histCap ? m.histCap : total;
  f.seek((total - n) * sizeof(MMHist));                 // the newest ones
  int got = f.read((uint8_t*)m.hist, n * sizeof(MMHist)) / sizeof(MMHist);
  f.close();
  int heard = 0;
  for (int i = 0; i < got; i++) if (m.hist[i].heard) heard++;
  int del = 0;
  for (int i = 0; i < got; i++) if (m.hist[i].flags & 1) { del++; if (m.hist[i].heard) heard--; }
  m.histHeard = heard; m.histDel = del; m.histBase = total - n; m.nHist = got;
  s_histOk = true;
  return got;
}
void mmHistAppend(MMModel& m, const MMPing& p) {
  if (!s_histOk) return;
  MMHist h = toHist(p);
  File f = SD.open(HIST_FILE, FILE_APPEND);
  if (f) { f.write((const uint8_t*)&h, sizeof(h)); f.close(); }
  if (!m.hist) return;
  if (m.nHist >= m.histCap) {
    int cut = m.histCap / 10;
    for (int i = 0; i < cut; i++) { if (m.hist[i].flags & 1) m.histDel--; else if (m.hist[i].heard) m.histHeard--; }
    memmove(m.hist, m.hist + cut, sizeof(MMHist) * (m.histCap - cut)); m.nHist -= cut; m.histBase += cut;
  }
  m.hist[m.nHist] = h; m.nHist = m.nHist + 1;
  if (h.heard) m.histHeard++;
}
static void histMark(MMModel& m, int i, File& f) {   // flag hist[i] deleted, in memory and in the file
  MMHist& h = m.hist[i];
  if (h.flags & 1) return;
  h.flags |= 1; m.histDel++;
  if (h.heard) m.histHeard--;
  if (f) { f.seek((m.histBase + i) * sizeof(MMHist)); f.write((const uint8_t*)&h, sizeof(h)); }
}
void mmHistDelete(MMModel& m, int32_t lat, int32_t lon, uint32_t ts) {
  if (!s_histOk || !m.hist) return;
  File f = SD.open(HIST_FILE, "r+");
  for (int i = m.nHist - 1; i >= 0; i--) {
    const MMHist& h = m.hist[i];
    if (h.lat == lat && h.lon == lon && h.ts == ts && !(h.flags & 1)) { histMark(m, i, f); break; }
  }
  if (f) f.close();
}
void mmHistThin(MMModel& m, int32_t lat, int32_t lon, int keepOld, float radiusM) {
  if (!s_histOk || !m.hist || keepOld < 0) return;
  float coslat = cosf(lat / 1e6f * 0.0174533f), dLat = radiusM / 110540.0f * 1e6f;
  int kept = 0; File f;
  for (int i = m.nHist - 1; i >= 0; i--) {          // newest first
    const MMHist& h = m.hist[i];
    if ((h.flags & 1) || fabsf((float)(h.lat - lat)) > dLat) continue;
    float dy = (h.lat - lat) / 1e6f * 110540.0f, dx = (h.lon - lon) / 1e6f * 111320.0f * coslat;
    if (dx * dx + dy * dy > radiusM * radiusM) continue;
    if (kept < keepOld) { kept++; continue; }
    if (!f) f = SD.open(HIST_FILE, "r+");
    histMark(m, i, f);
  }
  if (f) f.close();
}
#endif
