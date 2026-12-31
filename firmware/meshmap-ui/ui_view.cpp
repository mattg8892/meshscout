#include <math.h>
#include "ui_view.h"
#include <stdio.h>
#include <ctype.h>
#include "fonts_aa.h"
#include "map_data.h"
#include "splash.h"
#include "qrcodegen.h"
#include <ctype.h>
#include <stdlib.h>
#ifdef ESP32
  #include <esp32-hal-psram.h>
  static void* bigAlloc(size_t n) { void* p = ps_malloc(n); return p ? p : malloc(n); }   // PSRAM first
#else
  static void* bigAlloc(size_t n) { return malloc(n); }
#endif

// MeshScout screens, built to the layout spec (DEFAULT_LAYOUT_SPEC.md): 24 px status bar,
// 34 px bottom navigation, DM Sans 11-22 px, 16 px line icons, 24 px minimum touch targets.
// Every theme uses the same layout; a theme is only its colors and the logo tint.

#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
#define HEX(h) RGB(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255)
static const float MM_BW[4] = {62.5f, 125.0f, 250.0f, 500.0f};   // LoRa bandwidths, kHz

// ---------- themes ----------
// background, cards, secondary cards, lines, text, dim text, accent, unread red, green, yellow, orange, logo
struct MMTheme { const char* name; const char* desc; uint32_t c[12]; bool light; };
static const MMTheme THEMES[] = {
  {"Default", "Blue on clean slate", {0xE8EDF4, 0xFFFFFF, 0xE2EAF7, 0xC8D2E1, 0x141C28, 0x5C667A, 0x1666E8, 0xE83844, 0x12964F, 0xBE8200, 0xD76900, 0x12964F}, true},
  {"Night", "Midnight navy, ice blue", {0x0D1626, 0x152238, 0x20314D, 0x394B65, 0xEDF4FF, 0xA8B8CE, 0x73B9FF, 0xFF7785, 0x67D39C, 0xFFD06A, 0xFFA361, 0x73B9FF}, false},
  {"Neon", "Electric chartreuse yellow", {0x101211, 0x191D19, 0x252C22, 0x455039, 0xF4F7EE, 0xABB4A4, 0xCCFF00, 0xFF6D7B, 0x59DD90, 0xFFD84A, 0xFF9C50, 0xCCFF00}, false},
  {"Kirby", "Soft blush, raspberry", {0xFCE4F0, 0xFFF9FC, 0xFFEAF4, 0xE8AFCB, 0x392137, 0x80556E, 0xC72A78, 0xBF3055, 0x247A62, 0x926000, 0xB44C27, 0xC72A78}, true},
  {"Military", "Muted olive, field gray", {0x242B23, 0x303A2D, 0x3E4935, 0x5F6B50, 0xF3F0DE, 0xBCC5AA, 0xB5C789, 0xF08079, 0xA7D87A, 0xEDC872, 0xF2AA72, 0xB5C789}, false},
  {"Survivalist", "Sand, burnt orange", {0xE8D8BC, 0xFBF1DD, 0xE4CFAE, 0xBCA27C, 0x38291F, 0x6F5C48, 0xA94822, 0xA82E2C, 0x436D37, 0x82580D, 0xA94822, 0xA94822}, true},
  {"Teal", "Deep sea, bright teal", {0x07191A, 0x0D2628, 0x143436, 0x24504F, 0xEAFBF8, 0x93B8B3, 0x1ED7C3, 0xFF6F7A, 0x5FE0A0, 0xFFD45E, 0xFFA15C, 0x1ED7C3}, false},
  {"Desert", "Desert tan, coyote brown", {0xCDB892, 0xE6D6B4, 0xD8C49E, 0xA89168, 0x2E2418, 0x5E4E38, 0x7A5A2E, 0xA3322C, 0x4E6B2E, 0x8A6410, 0xA65A1E, 0x7A5A2E}, true},
  // not a choice: the map's own colors (streets, coverage, pings look the same in every theme)
  {"Map", "", {0x081619, 0x0E262A, 0x163A3C, 0x1E4848, 0xF0FAF6, 0x8AB2A8, 0x50E896, 0xFF505A, 0x78F5A5, 0xFFD23C, 0xFF8C32, 0x50E896}, false},
};
static const int N_THEMES = 8;          // the ones you can pick
static const int MAP_THEME = 8;
static int s_theme = 0;
static bool s_light = true;
static uint16_t BG, CARD, SECOND, LINE, TXT, DIM, ACC, RED, GREEN, YEL, ORANGE, LOGO;
// older names, still used by the map code
#define BAR CARD
#define CARD2 SECOND
#define PINK RED
#define PURPLE ACC
void mmSetTheme(int id) {
  if (id < 0 || id > MAP_THEME) id = 0;
  s_theme = id;
  const MMTheme& t = THEMES[id];
  uint16_t* dst[12] = {&BG, &CARD, &SECOND, &LINE, &TXT, &DIM, &ACC, &RED, &GREEN, &YEL, &ORANGE, &LOGO};
  for (int k = 0; k < 12; k++) *dst[k] = HEX(t.c[k]);
  s_light = t.light;
  MMFrameBuffer::pixelMode() = false; MMFrameBuffer::box().on = false;
}
int mmTheme() { return s_theme; }
int mmThemeCount() { return N_THEMES; }
const char* mmThemeName(int id) { return THEMES[id < 0 || id >= N_THEMES ? 0 : id].name; }
static struct ThemeInit { ThemeInit() { mmSetTheme(0); } } s_themeInit;

// ---------- fonts (DM Sans, sizes from the spec) ----------
static const AAFont *F11 = &AA_F11, *F11B = &AA_F11B, *F12 = &AA_F12, *F12B = &AA_F12B, *F13B = &AA_F13B, *F14 = &AA_F14,
                    *F14B = &AA_F14B, *F15B = &AA_F15B, *F16 = &AA_F16, *F16B = &AA_F16B, *F22B = &AA_F22B;
// older names
#define TINY F11
#define SMALL F12
#define F9 F16
#define B9 F16B
#define B12 F22B
#define B18 F22B

#ifndef MESHMAP_BUILD
#define MESHMAP_BUILD 0
#endif
static int VW = 320, VH = 240;
#define W VW
#define H VH
#define PORTRAIT (VH > VW)
#define TOP 24                          // status bar
#define NAVH 34                         // bottom navigation
static bool s_mapFull = false;          // Live map screensaver: the map fills the screen, no controls
static bool s_mapBig = false;           // big map: the map fills the screen, with a few floating buttons
#define TABY (VH - NAVH)
#define KB_TOP (PORTRAIT ? 96 : 48)
#define KB_ROWH (PORTRAIT ? 56 : 48)
#define KW(w) ((w) * VW / 320)

// ---------- colors ----------
static uint16_t blend(uint16_t c, uint16_t over, float a) {   // a = 1: c, 0: over
  if (a >= 1) return c; if (a <= 0) return over;
  return MMFrameBuffer::mix(over, c, (uint8_t)(a * 255));
}
// a name always gets the same color, picked from the theme's own colors
uint16_t mmHue(const char* name) {
  uint32_t h = 2166136261u;
  for (const char* p = name; *p; p++) { h ^= (uint8_t)*p; h *= 16777619u; }
  const uint16_t pal[5] = {GREEN, ACC, RED, ORANGE, YEL};
  return pal[h % 5];
}
static uint16_t laneColor(int k) { const uint16_t c[5] = {GREEN, ACC, RED, YEL, DIM}; return c[k < 0 || k > 4 ? 4 : k]; }
static int laneOf(uint8_t t) { return t == PT_ADVERT ? 0 : (t == PT_GRP_TXT || t == PT_GRP_DATA) ? 1 : t == PT_TXT ? 2 : t == PT_ACK ? 3 : 4; }
uint16_t mmTypeColor(uint8_t t) { return laneColor(laneOf(t)); }
const char* mmTypeName(uint8_t t) {
  static const char* n[] = {"Request", "Response", "DM", "Ack", "Advert", "Channel", "Chan data", "Anon req",
                            "Path", "Trace", "Multipart", "Control", "Type 12", "Type 13", "Type 14", "Raw"};
  return n[t & 15];
}
static uint16_t snrCol(float snr) { return snr >= 5 ? GREEN : snr >= -5 ? YEL : snr >= -12 ? ORANGE : RED; }

// ---------- text ----------
// y is the baseline. The spec places text by its middle (Pillow anchor "m"): see txt().
#ifdef MM_AUDIT
void (*mmAuditText)(int x, int y, int w, const AAFont* f, const char* str, int cx0, int cx1, int cy0, int cy1) = nullptr;
#endif
void MMView::text(int x, int y, const char* str, uint16_t c, const AAFont* f) {
  if (!f) f = F12;
  if (pageOn) { int b = y + f->lineH - f->ascent; if (b > pageBot) pageBot = b; }
#ifdef MM_AUDIT
  if (mmAuditText && *str) mmAuditText(x, y, textW(str, f), f, str, g.cx0, g.cx1, g.cy0, g.cy1);
#endif
  for (const char* p = str; *p; p++) {
    uint8_t ch = (uint8_t)*p;
    if (ch < f->first || ch > f->last) ch = '?' <= f->last ? '?' : f->first;
    const AAGlyph& gl = f->glyphs[ch - f->first];
    if (gl.w && x + gl.xo < g.cx1 && x + gl.xo + gl.w > g.cx0) {
      const uint8_t* b = f->bits + gl.off;
      int gx = x + gl.xo, gy = y + gl.yo, n = 0;
      for (int yy = 0; yy < gl.h; yy++)
        for (int xx = 0; xx < gl.w; xx++, n++) {
          uint8_t a = (n & 1) ? (b[n >> 1] & 15) : (b[n >> 1] >> 4);
          if (!a) continue;
          if (a == 15) g.drawPixel(gx + xx, gy + yy, c);
          else g.blendPixel(gx + xx, gy + yy, c, a * 17);
        }
    }
    x += gl.adv;
  }
}
int MMView::textW(const char* str, const AAFont* f) {
  if (!f) f = F12;
  int adv = 0;
  for (const char* p = str; *p; p++) {
    uint8_t ch = (uint8_t)*p;
    if (ch < f->first || ch > f->last) ch = '?' <= f->last ? '?' : f->first;
    adv += f->glyphs[ch - f->first].adv;
  }
  return adv;
}
static void ellipsize(MMView& v, char* b, int maxW, const AAFont* f);
void MMView::textFit(int x, int y, int maxW, const char* str, uint16_t c, const AAFont* f) {
  char b[MM_TEXT_LEN + 4];
  strncpy(b, str, MM_TEXT_LEN); b[MM_TEXT_LEN] = 0;
  if (textW(b, f) > maxW) {
    int n = strlen(b);
    while (n > 0) { b[n] = 0; strcat(b, "..."); if (textW(b, f) <= maxW) break; b[n] = 0; n--; }
  }
  text(x, y, b, c, f);
}
void MMView::textCenter(int cx, int y, const char* str, uint16_t c, const AAFont* f) { text(cx - textW(str, f) / 2, y, str, c, f); }
// Text placed by its vertical middle, like the spec: align 0 left, 1 center, 2 right; maxW clips with "..."
void MMView::txt(int x, int ymid, const char* s, const AAFont* f, uint16_t c, int align, int maxW) {
  char b[MM_TEXT_LEN + 4];
  strncpy(b, s, MM_TEXT_LEN); b[MM_TEXT_LEN] = 0;
  if (maxW > 0 && textW(b, f) > maxW) {
    int n = strlen(b);
    while (n > 0) { b[n] = 0; strcat(b, "..."); if (textW(b, f) <= maxW) break; b[n] = 0; n--; }
  }
  int w = textW(b, f), asc = f->ascent, desc = f->lineH - f->ascent;
  int base = ymid + (asc - desc) / 2;
  int xx = align == 1 ? x - w / 2 : align == 2 ? x - w : x;
  text(xx, base, b, c, f);
}
int MMView::para(int cx, int y, int w, const char* str, const AAFont* f, uint16_t c, int lh, int maxLines) {   // centered, wrapped; returns the y under it
  char ln[4][64]; int nl = wrap(str, w, f, ln, maxLines > 4 ? 4 : maxLines);
  for (int k = 0; k < nl; k++) txt(cx, y + k * lh, ln[k], f, c, 1, w);
  return y + nl * lh;
}
int MMView::wrap(const char* str, int maxW, const AAFont* f, char lines[][64], int maxLines) {
  int n = 0; const char* p = str;
  while (*p && n < maxLines) {
    char cur[64] = ""; int len = 0; const char* lastFit = p; int lastLen = 0;
    const char* q = p;
    while (*q && len < 62) {
      cur[len++] = *q; cur[len] = 0;
      if (textW(cur, f) > maxW) { len--; cur[len] = 0; break; }
      q++;
      if (*q == ' ' || *q == 0) { lastFit = q; lastLen = len; }
    }
    if (*q && lastLen > 0 && lastFit > p) { cur[lastLen] = 0; q = lastFit; }
    if (len == 0) { cur[0] = *q; cur[1] = 0; q++; }
    strcpy(lines[n++], cur);
    while (*q == ' ') q++;
    p = q;
  }
  if (*p && n > 0) { int l = strlen(lines[n - 1]); if (l > 3) strcpy(lines[n - 1] + l - 3, "..."); }
  return n;
}

// ---------- shapes ----------
void MMView::rect(int x, int y, int w, int h, int fill, int stroke, int r) {   // fill/stroke -1 = none
  if (w <= 0 || h <= 0) return;
  if (fill >= 0) { if (r) g.fillRoundRect(x, y, w, h, r, (uint16_t)fill); else g.fillRect(x, y, w, h, (uint16_t)fill); }
  if (stroke >= 0) { if (r) g.drawRoundRect(x, y, w, h, r, (uint16_t)stroke); else g.drawRect(x, y, w, h, (uint16_t)stroke); }
}
// 16 px one-color line icons (the spec's set)
void MMView::icon(const char* name, int x, int y, uint16_t c) {
  auto L = [&](const int8_t* p, int n, int sw = 1) {
    for (int i = 0; i + 1 < n; i++) {
      g.drawLine(x + p[i * 2], y + p[i * 2 + 1], x + p[i * 2 + 2], y + p[i * 2 + 3], c);
      if (sw > 1) { g.drawLine(x + p[i * 2] + 1, y + p[i * 2 + 1], x + p[i * 2 + 2] + 1, y + p[i * 2 + 3], c); }
    }
  };
  auto E = [&](int a, int b, int z, int t, bool fill = false) {   // circle in the box a,b - z,t
    int r = (z - a) / 2;
    if (fill) g.fillCircle(x + (a + z) / 2, y + (b + t) / 2, r, c); else g.drawCircle(x + (a + z) / 2, y + (b + t) / 2, r, c);
  };
  #define PL(...) { static const int8_t p[] = {__VA_ARGS__}; L(p, sizeof(p) / 2); }
  #define PL2(...) { static const int8_t p[] = {__VA_ARGS__}; L(p, sizeof(p) / 2, 2); }
  if (!strcmp(name, "home")) PL(1,7, 8,1, 15,7, 13,7, 13,14, 10,14, 10,10, 6,10, 6,14, 3,14, 3,7, 1,7)
  else if (!strcmp(name, "chat")) PL(2,3, 14,3, 14,11, 7,11, 3,14, 3,11, 2,11, 2,3)
  else if (!strcmp(name, "map")) { E(4, 1, 12, 9); PL(4,6, 8,14, 12,6) E(7, 4, 9, 6, true); }
  else if (!strcmp(name, "nodes")) { PL(8,4, 4,11, 12,11, 8,4) E(6, 0, 10, 4); E(1, 10, 5, 14); E(11, 10, 15, 14); }
  else if (!strcmp(name, "tools")) PL(10,1, 7,2, 6,5, 9,8, 3,14, 1,13, 1,11, 7,5, 7,3, 10,1, 10,4, 12,6, 15,5, 14,1)
  else if (!strcmp(name, "expand")) { PL2(1,5, 1,1, 5,1) PL2(10,1, 14,1, 14,5) PL2(14,10, 14,14, 10,14) PL2(5,14, 1,14, 1,10) }
  else if (!strcmp(name, "shrink")) { PL2(5,1, 5,5, 1,5) PL2(10,1, 10,5, 14,5) PL2(14,10, 10,10, 10,14) PL2(1,10, 5,10, 5,14) }
  else if (!strcmp(name, "settings")) {
    for (int i = 0; i < 32; i++) {
      float a0 = -1.5708f + i * 0.19635f, a1 = a0 + 0.19635f;
      float r0 = (i % 4 == 1 || i % 4 == 2) ? 7 : 5.5f, r1 = ((i + 1) % 4 == 1 || (i + 1) % 4 == 2) ? 7 : 5.5f;
      g.drawLine(x + 8 + (int)lroundf(r0 * cosf(a0)), y + 8 + (int)lroundf(r0 * sinf(a0)), x + 8 + (int)lroundf(r1 * cosf(a1)), y + 8 + (int)lroundf(r1 * sinf(a1)), c);
    }
    E(6, 6, 10, 10);
  }
  else if (!strcmp(name, "search")) { E(2, 2, 10, 10); PL2(10,10, 14,14) }
  else if (!strcmp(name, "plus")) { PL2(3,8, 13,8) g.drawLine(x + 8, y + 3, x + 8, y + 13, c); g.drawLine(x + 8, y + 3 + 0, x + 8, y + 13, c); g.drawLine(x + 7, y + 3, x + 7, y + 13, c); }
  else if (!strcmp(name, "minus")) PL2(3,8, 13,8)
  else if (!strcmp(name, "left")) PL2(10,3, 5,8, 10,13)
  else if (!strcmp(name, "right")) PL2(6,3, 11,8, 6,13)
  else if (!strcmp(name, "send")) { PL(1,2, 15,8, 1,14, 5,8, 1,2) PL(5,8, 14,8) }
  else if (!strcmp(name, "center")) { E(3, 3, 13, 13); E(6, 6, 10, 10); PL(8,0, 8,3) PL(8,13, 8,16) PL(0,8, 3,8) PL(13,8, 16,8) }
  else if (!strcmp(name, "sun")) { E(5, 5, 11, 11); PL(8,0, 8,3) PL(8,13, 8,16) PL(0,8, 3,8) PL(13,8, 16,8) PL(2,2, 4,4) PL(12,12, 14,14) PL(2,14, 4,12) PL(12,4, 14,2) }
  else if (!strcmp(name, "moon")) PL(10,1, 5,2, 2,6, 2,10, 6,14, 11,14, 14,11, 10,11, 7,8, 7,4, 10,1)
  else if (!strcmp(name, "sleep")) { PL(5,3, 11,3, 5,10, 11,10) PL(10,11, 14,11, 10,15, 14,15) }
  else if (!strcmp(name, "advert") || !strcmp(name, "flood") || !strcmp(name, "radio")) {
    E(6, 1, 10, 5); PL2(8,5, 8,14) PL(4,14, 12,14) PL(4,2, 2,5, 4,8) PL(12,2, 14,5, 12,8)
    if (!strcmp(name, "flood")) { PL(1,1, 0,5, 1,10) PL(15,1, 16,5, 15,10) }
  }
  else if (!strcmp(name, "touch")) { PL(5,14, 3,10, 5,9, 7,11, 7,3, 9,2, 10,3, 10,8, 12,8, 14,10, 13,14, 5,14) PL(3,2, 1,4, 3,6) }
  else if (!strcmp(name, "rotate")) { PL(3,7, 3,4, 6,2, 12,2, 15,5, 12,5) PL(13,9, 13,12, 10,14, 4,14, 1,11, 4,11) }
  else if (!strcmp(name, "theme")) { g.drawRoundRect(x + 1, y + 2, 15, 13, 2, c); g.drawLine(x + 8, y + 2, x + 8, y + 14, c); g.fillRect(x + 2, y + 3, 6, 11, c); }
  else if (!strcmp(name, "switch")) { PL(1,5, 14,5, 11,2) PL(15,11, 2,11, 5,14) }
  else if (!strcmp(name, "refresh")) { PL(13,6, 11,2, 5,2, 2,5, 2,10, 6,14, 12,12, 14,9) PL(13,2, 13,6, 9,6) }
  else if (!strcmp(name, "trash")) { PL(3,4, 13,4, 12,14, 4,14, 3,4) PL(1,4, 15,4) PL(6,4, 6,2, 10,2, 10,4) PL(7,6, 7,12) PL(10,6, 10,12) }
  else if (!strcmp(name, "close")) { PL2(4,4, 12,12) PL2(12,4, 4,12) }
  else if (!strcmp(name, "person")) { g.drawCircle(x + 8, y + 5, 3, c); g.drawCircle(x + 8, y + 5, 4, c); g.drawCircleHelper(x + 8, y + 16, 7, 1 | 2, c); g.drawCircleHelper(x + 8, y + 16, 6, 1 | 2, c); g.drawFastHLine(x + 1, y + 16, 15, c); }
  else if (!strcmp(name, "info")) { g.drawCircle(x + 8, y + 8, 7, c); g.fillRect(x + 7, y + 4, 2, 2, c); g.fillRect(x + 7, y + 7, 2, 6, c); }
  else if (!strcmp(name, "back")) PL2(10,3, 5,8, 10,13)
  else if (!strcmp(name, "star") || !strcmp(name, "staro")) {
    int px[10], py[10];
    for (int i = 0; i < 10; i++) { float a = -1.5708f + i * 0.62832f, rr = (i & 1) ? 3.2f : 7.5f; px[i] = x + 8 + (int)lroundf(rr * cosf(a)); py[i] = y + 8 + (int)lroundf(rr * sinf(a)); }
    for (int i = 0; i < 10; i++) {
      int j = (i + 1) % 10;
      if (name[4] == 'o') g.drawLine(px[i], py[i], px[j], py[j], c); else g.fillTriangle(x + 8, y + 8, px[i], py[i], px[j], py[j], c);
    }
  }
  else if (!strcmp(name, "logo")) {   // MeshScout mark: three linked nodes
    g.drawLine(x + 8, y + 4, x + 3, y + 12, c); g.drawLine(x + 9, y + 4, x + 4, y + 12, c);
    g.drawLine(x + 8, y + 4, x + 13, y + 12, c); g.drawLine(x + 7, y + 4, x + 12, y + 12, c);
    g.drawLine(x + 4, y + 13, x + 12, y + 13, c); g.drawLine(x + 4, y + 12, x + 12, y + 12, c);
    g.fillCircle(x + 8, y + 3, 3, c); g.fillCircle(x + 8, y + 3, 1, CARD);
    g.fillCircle(x + 3, y + 13, 3, c); g.fillCircle(x + 3, y + 13, 1, CARD);
    g.fillCircle(x + 13, y + 13, 3, c); g.fillCircle(x + 13, y + 13, 1, CARD);
  }
  else if (!strcmp(name, "qr")) {
    g.drawRect(x + 1, y + 1, 6, 6, c); g.fillRect(x + 3, y + 3, 2, 2, c);
    g.drawRect(x + 9, y + 1, 6, 6, c); g.fillRect(x + 11, y + 3, 2, 2, c);
    g.drawRect(x + 1, y + 9, 6, 6, c); g.fillRect(x + 3, y + 11, 2, 2, c);
    g.fillRect(x + 9, y + 9, 2, 2, c); g.fillRect(x + 13, y + 9, 2, 2, c); g.fillRect(x + 11, y + 11, 2, 2, c); g.fillRect(x + 9, y + 13, 2, 2, c); g.fillRect(x + 13, y + 13, 2, 2, c);
  }
  else if (!strcmp(name, "target")) { E(2, 2, 14, 14); E(5, 5, 11, 11); E(7, 7, 9, 9, true); }
  else if (!strcmp(name, "signal")) { g.fillRect(x + 1, y + 10, 3, 4, c); g.fillRect(x + 6, y + 7, 3, 7, c); g.fillRect(x + 11, y + 3, 3, 11, c); }
  else E(3, 3, 13, 13);
  #undef PL
  #undef PL2
}

// ---------- touch targets ----------
// Everything you can press is recorded while drawing: taps and the trackball use the same list.
void MMView::hit(uint8_t id, int16_t arg, int x, int y, int w, int h, bool focusable, bool seg) {
  if (nTgt >= MM_MAX_TGT) return;
  if (pageOn) {   // scrolling page: where it is on screen now, and only the part that shows
    if (y + h > pageBot) pageBot = y + h;
    y += g.oy;
    if (y < g.py0) { h -= g.py0 - y; y = g.py0; }
    if (y + h > g.py1) h = g.py1 - y;
    if (h <= 2) return;
  } else {   // a clipped list (messages, chats, contacts...): only the part you can see, so a row scrolled under the header never covers back
    if (y < g.cy0) { h -= g.cy0 - y; y = g.cy0; }
    if (y + h > g.cy1) h = g.cy1 - y;
    if (h <= 2) return;
  }
  tgts[nTgt++] = {(int16_t)x, (int16_t)y, (int16_t)w, (int16_t)h, seg, focusable, id, arg};
}
void MMView::tgt(int x, int y, int w, int h, bool seg) { hit(H_NONE, 0, x, y, w, h, true, seg); }

// ---------- building blocks ----------
void MMView::avatar(int x, int y, int size, const char* name, bool hash, int color) {
  uint16_t c = color >= 0 ? (uint16_t)color : mmHue(name);
  g.fillCircle(x + size / 2, y + size / 2, size / 2, c);
  char ini[2] = {hash ? '#' : name[0], 0};
  if (!hash && ini[0] >= 'a' && ini[0] <= 'z') ini[0] -= 32;
  if (!ini[0]) ini[0] = '?';
  txt(x + size / 2, y + size / 2, ini, F15B, CARD, 1);
}
void MMView::card(int x, int y, int w, int h, uint16_t c) { rect(x, y, w, h, c, LINE, 6); }
void MMView::button(int x, int y, int w, int h, const char* label, uint16_t bg, uint16_t fg) {   // older call sites
  rect(x, y, w, h, bg, LINE, 6);
  txt(x + w / 2, y + h / 2, label, F14B, fg, 1, w - 6);
  tgt(x, y, w, h);
}
// spec button: primary = accent fill, else card with a line border; optional icon before the label
void MMView::btn(uint8_t id, int16_t arg, int x, int y, int w, int h, const char* label, bool primary, const char* ic, const AAFont* f, int color) {
  uint16_t fg = primary ? CARD : (color >= 0 ? (uint16_t)color : TXT);
  rect(x, y, w, h, primary ? ACC : CARD, primary ? ACC : LINE, 6);
  if (!f) f = F14B;
  if (ic) {
    int ww = 16 + 4 + textW(label, f), st = x + (w - ww) / 2;
    icon(ic, st, y + (h - 16) / 2, fg);
    txt(st + 20, y + h / 2, label, f, fg, 0, w - 24);
  } else txt(x + w / 2, y + h / 2, label, f, fg, 1, w - 6);
  hit(id, arg, x, y, w, h);
}
void MMView::iconBtn(uint8_t id, int16_t arg, int x, int y, const char* ic, int w, int h, bool on) {
  rect(x, y, w, h, on ? ACC : CARD, on ? ACC : LINE, 5);
  icon(ic, x + (w - 16) / 2, y + (h - 16) / 2, on ? CARD : ACC);
  hit(id, arg, x, y, w, h);
}
void MMView::segmented(int y, const char* const* labels, int n, int sel, uint8_t id) {
  int x = 5, w = W - 10 - segRight, h = 26;
  rect(x, y, w, h, SECOND, LINE, 8);
  for (int i = 0; i < n; i++) {
    int a = x + i * w / n, b = x + (i + 1) * w / n;
    bool on = i == sel;
    if (on) rect(a + 1, y + 1, b - a - 2, h - 2, ACC, -1, 7);
    const AAFont* f = on ? F14B : F14;
    if (textW(labels[i], f) > b - a - 6) f = on ? F12B : F12;
    if (textW(labels[i], f) > b - a - 4) f = on ? F11B : F11;
    txt((a + b) / 2, y + h / 2, labels[i], f, on ? CARD : TXT, 1, b - a - 3);
    hit(id, i, a, y, b - a, h, true, true);
  }
}
void MMView::input(uint8_t id, int x, int y, int w, int h, const char* value, const char* placeholder, const char* ic, bool clear, bool cursor) {
  rect(x, y, w, h, CARD, cursor ? ACC : LINE, 6);
  int a = x + 7;
  if (ic) { icon(ic, x + 6, y + (h - 16) / 2, DIM); a = x + 27; }
  int room = w - (a - x) - (clear ? 28 : 6);
  if (value && value[0]) {
    // long text: show the end, so what you're typing stays in view
    const char* s = value;
    while (*s && textW(s, F14) > room - 4) s++;
    txt(a, y + h / 2, s, F14, TXT, 0);
    if (cursor) g.fillRect(a + textW(s, F14) + 1, y + 6, 2, h - 12, ACC);
  } else {
    txt(a, y + h / 2, placeholder, F14, DIM, 0, room);
    if (cursor) g.fillRect(a, y + 6, 2, h - 12, ACC);
  }
  if (clear && value && value[0]) { icon("close", x + w - 21, y + (h - 16) / 2, DIM); hit(id, 1, x + w - 24, y, 24, h, false); }
  hit(id, 0, x, y, w - (clear && value && value[0] ? 24 : 0), h);
}
// title row on secondary screens: back arrow + 22 px title
void MMView::title(const char* s, int y) {
  const bool pg = pageOn; const int16_t o = g.oy;
  if (pg) { pageOn = false; g.oy = 0; g.py0 = TOP; g.noClip(); }   // the title stays put; the page scrolls under it
  icon("left", 6, y + 4, ACC); hit(H_BACK, 0, 1, y, 24, 24);
  txt(28, y + 12, s, F22B, TXT, 0, W - 33);
  if (pg && o) g.drawFastHLine(0, y + 23, W, LINE);   // scrolled: a line under the title
  if (pg) { pageOn = true; g.oy = o; g.py0 = y + 24; g.noClip(); }
}
// slider with a 24 px arrow button on each side
void MMView::slider(uint8_t id, int x, int y, int w, float frac, const char* label, const char* val, int rowh) {
  txt(x, y + 7, label, F14B, TXT, 0, w - textW(val, F13B) - 8);
  txt(x + w, y + 7, val, F13B, ACC, 2);
  int cy = y + (PORTRAIT ? 20 : 15);
  iconBtn(id, -1, x, cy, "left");
  iconBtn(id, 1, x + w - 24, cy, "right");
  int tx = x + 29, tw = w - 58, mid = cy + 12;
  if (frac < 0) frac = 0; if (frac > 1) frac = 1;
  rect(tx, mid - 2, tw, 4, LINE, -1, 2);
  rect(tx, mid - 2, (int)lroundf(tw * frac) > 0 ? (int)lroundf(tw * frac) : 1, 4, ACC, -1, 2);
  int k = tx + (int)lroundf(tw * frac);
  g.fillCircle(k, mid, 6, CARD); g.fillCircle(k, mid, 5, ACC);
  hit(id, 0, tx, cy, tw, 24, false);
  g.drawFastHLine(x, y + rowh - 1, w, LINE);
}

void MMView::ago(uint32_t ms, char* out) {
  uint32_t s = (m.nowMs - ms) / 1000;
  if (s < 60) sprintf(out, "%us", (unsigned)s);
  else if (s < 3600) sprintf(out, "%um", (unsigned)(s / 60));
  else if (s < 86400) sprintf(out, "%uh", (unsigned)(s / 3600));
  else sprintf(out, "%ud", (unsigned)(s / 86400));
}
void MMView::toast(const char* t, uint32_t ms) {
  strncpy(toastTxt, t, sizeof(toastTxt) - 1); toastTxt[sizeof(toastTxt) - 1] = 0;
  toastUntil = m.nowMs + ms;
}
void MMView::setOrientation(bool portrait) {
  VW = portrait ? 240 : 320; VH = portrait ? 320 : 240;
  g.setRotation(portrait ? 1 : 0);
  g.noClip();
  for (int i = 0; i < 10; i++) scroll[i] = 0;
}
void MMView::calTarget(int i, int& x, int& y) {
  int t[3][2] = {{30, 30}, {VW - 30, 30}, {30, VH - 30}};
  x = t[i % 3][0]; y = t[i % 3][1];
}

// ---------- conversations ----------
bool MMView::msgInThread(MMMsg& mm) {
  return thDM ? (mm.ch < 0 && !memcmp(mm.key, thKey, 6)) : (mm.ch == thCh);
}
void MMView::buildConvs() {
  nConvs = 0;
  for (int i = 0; i < m.nChans && nConvs < MM_MAX_CHANS + 16; i++) {
    MMConv& c = convs[nConvs++];
    c.dm = false; c.ch = m.chans[i].idx; memset(c.key, 0, 6);
    strncpy(c.name, m.chans[i].name, 31); c.name[31] = 0;
    c.last = -1; c.unread = 0;
  }
  for (int i = 0; i < m.nMsgs; i++) {
    MMMsg& mm = m.msg(i);
    MMConv* c = nullptr;
    for (int k = 0; k < nConvs; k++) {
      if (mm.ch >= 0 ? (!convs[k].dm && convs[k].ch == mm.ch) : (convs[k].dm && !memcmp(convs[k].key, mm.key, 6))) { c = &convs[k]; break; }
    }
    if (!c) {
      if (nConvs >= MM_MAX_CHANS + 16) continue;
      c = &convs[nConvs++];
      c->dm = mm.ch < 0; c->ch = mm.ch; memcpy(c->key, mm.key, 6);
      if (c->dm) { strncpy(c->name, mm.out ? "Direct" : mm.from, 31); c->name[31] = 0; }
      else { strncpy(c->name, m.chanName(mm.ch), 31); c->name[31] = 0; }
      c->last = -1; c->unread = 0;
    }
    if (c->last < 0) c->last = i;
    if (c->dm && !mm.out && strcmp(c->name, "Direct") == 0) { strncpy(c->name, mm.from, 31); }
    if (mm.unread) c->unread++;
  }
  // a DM is named after the contact (or a heard node), the same as its chat title; "Direct" only if we know nothing
  for (int k = 0; k < nConvs; k++) {
    MMConv& c = convs[k]; if (!c.dm) continue;
    const char* nm = nullptr;
    for (int i = 0; i < m.nContacts && !nm; i++) if (!memcmp(m.contacts[i].key, c.key, 6) && m.contacts[i].name[0]) nm = m.contacts[i].name;
    for (int i = 0; i < m.nNodes && !nm; i++) if (!memcmp(m.nodes[i].key, c.key, 6) && m.nodes[i].name[0]) nm = m.nodes[i].name;
    if (nm) { strncpy(c.name, nm, 31); c.name[31] = 0; }
  }
  for (int a = 1; a < nConvs; a++) {
    MMConv t = convs[a]; int b = a - 1;
    auto key = [](const MMConv& c) { return c.last < 0 ? 100000 : c.last; };
    while (b >= 0 && key(convs[b]) > key(t)) { convs[b + 1] = convs[b]; b--; }
    convs[b + 1] = t;
  }
}
int MMView::unreadTotal() {
  int n = 0;
  for (int i = 0; i < m.nMsgs; i++) if (m.msg(i).unread) n++;
  return n;
}
void MMView::openConv(bool dm, int16_t ch, const uint8_t* key) {
  thDM = dm; thCh = ch; if (key) memcpy(thKey, key, 6); else memset(thKey, 0, 6);
  scroll[SCR_THREAD] = 0; msgInfo = -1;
  kb[0] = 0; kbLen = 0; kbPass = kbCli = kbName = kbChan = kbSearch = false;
  screen = SCR_THREAD;
}
static const char* chanTitle(const char* n, char* out, int cap) {
  snprintf(out, cap, (n[0] == '#' || !strcmp(n, "Public")) ? "%s" : "#%s", n);
  return out;
}

// ---------- frame ----------
void MMView::draw() {
  g.noClip();
  nTgt = 0;
  if (saver) { drawSaver(); g.noClip(); return; }
  listY0 = listY1 = -1;
  navTrack();
  g.fillScreen(BG);
  if (screen != focusScr) { focus = -1; focusScr = screen; }
  // Every page scrolls (lists scroll on their own): drawn shifted by the scroll, between the top bar and the nav
  pageOn = pageScroll();
  if (screen != lastScr) { if (pageOn) scroll[screen] = 0; lastScr = screen; }
  if (pageOn) {
    if (scroll[screen] > maxScroll[screen]) scroll[screen] = maxScroll[screen];
    if (scroll[screen] < 0) scroll[screen] = 0;
    pageBot = 0; g.oy = -scroll[screen]; g.py0 = TOP; g.py1 = TABY; g.noClip();
  }
  switch (screen) {
    case SCR_HOME: drawHome(); break;
    case SCR_CHATS: drawChats(); break;
    case SCR_NODES: drawNodes(); break;
    case SCR_MAP: drawMap(); break;
    case SCR_TOOLS: drawTools(); break;
    case SCR_THEME: drawTheme(); break;
    case SCR_MAPSET: drawMapSet(); break;
    case SCR_RADIOCUSTOM: drawRadioCustom(); break;
    case SCR_THREAD: drawThread(); break;
    case SCR_KEYBOARD: drawKeyboard(); return;
    case SCR_CAL: drawCal(); return;
    case SCR_SETUP: drawSetup(); break;
    case SCR_NEWCHAT: drawNewChat(); break;
    case SCR_CONTACTS: drawContacts(); break;
    case SCR_REPEATER: drawRepeater(); break;
    case SCR_NODEINFO: drawNodeInfo(); break;
    case SCR_ROTATE: drawRotate(); break;
    case SCR_DELCONTACT: drawDelContact(); break;
    case SCR_SWITCHFW: drawSwitchFw(); break;
    case SCR_ABOUT: drawAbout(); break;
    case SCR_ADDMENU: drawAddMenu(); break;
    case SCR_DISPLAY: drawDisplay(); break;
    case SCR_QR: drawQR(); break;
    case SCR_PINGTARGET: drawPingTarget(); break;
    case SCR_CONTROLS: drawControls(); break;
    case SCR_CLOCK: drawClock(); break;
    case SCR_CLEARPINGS: drawClearPings(); break;
    default: break;
  }
  if (pageOn) {
    const int top = g.py0;
    maxScroll[screen] = pageBot + 6 - TABY > 0 ? pageBot + 6 - TABY : 0;
    listY0 = top; listY1 = TABY;   // the trackball scrolls it like a list
    g.pageReset(); pageOn = false;
    if (maxScroll[screen] > 0) {   // thin scroll bar on the right
      int track = TABY - top - 4, len = track * track / (track + maxScroll[screen]); if (len < 12) len = 12;
      int pos = top + 2 + (track - len) * scroll[screen] / maxScroll[screen];
      g.fillRoundRect(W - 3, pos, 2, len, 1, DIM);
    }
  }
  g.noClip();
  if (screen != SCR_MAP) s_mapBig = false;
  if (screen == SCR_MAP && s_mapBig) return;   // big map: no status bar or nav
  drawStatus();
  drawTabs();
  if (hwNav && focus >= 0 && focusId) {   // find the highlighted button again by what it is (rows move when a list scrolls)
    int best = -1, bd = 1 << 30;
    for (int i = 0; i < nTgt; i++) if (tgts[i].focusable && tgts[i].id == focusId && tgts[i].arg == focusArg) { best = i; break; }
    if (best < 0)   // scrolled out of view: the nearest one on screen
      for (int i = 0; i < nTgt; i++) { if (!tgts[i].focusable || tgts[i].id == H_NAV) continue; int d = abs(tgts[i].y + tgts[i].h / 2 - focusY); if (d < bd) { bd = d; best = i; } }
    focus = best;
  }
  if (hwNav && focus >= 0 && focus < nTgt) {   // trackball highlight: 2 px accent outline
    const Tgt& t = tgts[focus];
    g.drawRoundRect(t.x, t.y, t.w, t.h, 5, ACC); g.drawRoundRect(t.x + 1, t.y + 1, t.w - 2, t.h - 2, 4, ACC);
  }
  drawToast();
}

void MMView::drawStatus() {
  g.fillRect(0, 0, W, TOP, CARD);
  icon("logo", 5, 4, LOGO);
  int x = W - 7;
  int pct = m.battMv ? (int)((m.battMv - 3300) * 100 / 900) : -1;
  if (pct > 100) pct = 100;
  if (m.battMv && pct < 0) pct = 0;
  char b[16];
  if (pct >= 0) { sprintf(b, "%d%%", pct); txt(x, 12, b, F12B, pct > 15 ? TXT : RED, 2); x -= textW(b, F12B) + 9; }
  // phone link pill: "app" when the phone app is connected
  const char* ph = m.phone ? "app" : "BLE";
  rect(x - 35, 4, 35, 16, SECOND, -1, 8);
  txt(x - 17, 12, ph, F11B, m.phone ? GREEN : DIM, 1);
  x -= 35 + 5;
  if (m.clockOk) {    // the time, next to the battery
    char c[12]; clockStr(c, nullptr);
    if (c[0] != '-') { txt(x, 12, c, F12B, TXT, 2); x -= textW(c, F12B) + 7; }
  } else {   // unset clock: adverts look years old to other radios
    int cw = textW("clock?", F11B) + 10;
    rect(x - cw, 4, cw, 16, SECOND, -1, 8); txt(x - cw / 2, 12, "clock?", F11B, ORANGE, 1);
    if (screen != SCR_CLOCK) hit(H_CLOCK, 0, x - cw - 4, 0, cw + 8, 24, false);   // tap: set the clock
    x -= cw + 5;
  }
  { const AAFont* nf = textW(m.nodeName, F16B) <= x - 30 ? F16B : textW(m.nodeName, F14B) <= x - 30 ? F14B : F12B;   // long name: a size or two down before "..."
    txt(25, 12, m.nodeName, nf, TXT, 0, x - 30); }
  g.drawFastHLine(0, 23, W, LINE);
}

void MMView::drawTabs() {
  static const char* names[MM_TABS] = {"Home", "Chat", "Map", "Contacts", "Tools"};
  static const char* icons[MM_TABS] = {"home", "chat", "map", "person", "tools"};
  g.fillRect(0, TABY, W, NAVH, CARD);
  g.drawFastHLine(0, TABY, W, LINE);
  int active = (screen == SCR_REPEATER || screen == SCR_NODEINFO || screen == SCR_DELCONTACT || screen == SCR_ADDMENU) ? SCR_NODES : screen == SCR_SWITCHFW ? SCR_TOOLS : (screen == SCR_THREAD || screen == SCR_NEWCHAT || screen == SCR_CONTACTS) ? SCR_CHATS
             : (screen == SCR_SETUP || screen == SCR_THEME || screen == SCR_RADIOCUSTOM || screen == SCR_DISPLAY || screen == SCR_QR || screen == SCR_CONTROLS || screen == SCR_ROTATE || screen == SCR_SWITCHFW || screen == SCR_ABOUT) ? SCR_TOOLS : (screen == SCR_MAPSET || screen == SCR_PINGTARGET || screen == SCR_CLEARPINGS) ? SCR_MAP : (int)screen;
  for (int i = 0; i < MM_TABS; i++) {
    int x = i * W / MM_TABS, x2 = (i + 1) * W / MM_TABS, w = x2 - x, cx = (x + x2) / 2;
    bool on = i == active;
    if (on) { int pw = textW(names[i], F11B) + 8; if (pw < w - 6) pw = w - 6; rect(cx - pw / 2, TABY + 2, pw, 30, ACC, -1, 14); }   // wide enough for "Contacts" in portrait
    uint16_t c = on ? CARD : DIM;
    icon(icons[i], cx - 8, TABY + 3, c);
    txt(cx, TABY + 26, names[i], on ? F11B : F11, c, 1);
    hit(H_NAV, i, x, TABY, w, NAVH, s.ballMode == 1);
  }
  int u = unreadTotal();
  if (u) {
    char b[8]; sprintf(b, "%d", u > 99 ? 99 : u);
    int cx = W / MM_TABS + W / MM_TABS / 2 + 13, cy = TABY + 7;
    g.fillCircle(cx, cy, 7, RED); txt(cx, cy, b, F11B, 0xFFFF, 1);
  }
}

void MMView::drawToast() {
  if (!toastTxt[0] || m.nowMs > toastUntil) return;
  int w = textW(toastTxt, F14B) + 24; if (w > W - 10) w = W - 10;
  int x = (W - w) / 2, ty = screen == SCR_MAP ? TABY - 66 : TABY - 34;
  rect(x, ty, w, 26, CARD, ACC, 8);
  txt(W / 2, ty + 13, toastTxt, F14B, TXT, 1, w - 12);
}

// ---------- home ----------
void MMView::drawHome() {
  const int x = 5, cw = W - 10, top = 29, ch = PORTRAIT ? 124 : 109;
  homeCardH = ch;
  rect(x, top, cw, ch, CARD, LINE, 7);
  txt(x + 7, top + 13, "Traffic monitor", F16B, TXT, 0);
  iconBtn(H_PAGESET, 9, x + cw - 27, top + 2, "settings");   // Home settings: the display
  char b[48];
  sprintf(b, "%d/min", m.packetsInLast(60000));
  txt(x + cw - 34, top + 13, b, F13B, ACC, 2);
  const int gx = x + 58, gr = x + cw - 7, gy = top + 32, laneh = PORTRAIT ? 14 : 12;
  txt(gx, top + 27, "now", F11, DIM, 0); txt(gr, top + 27, "2 min", F11, DIM, 2);
  static const char* const LN[5] = {"Advert", "Channel", "DM", "Ack", "Other"};
  for (int k = 0; k < 5; k++) {
    int yy = gy + k * laneh;
    txt(x + 7, yy + laneh / 2, LN[k], F11, DIM, 0);
    rect(gx, yy + 1, gr - gx, laneh - 2, SECOND, -1, 2);
  }
  // a block per packet: enters at the left ("now") and slides right over 2 minutes; stronger = more saturated
  const uint32_t WIN = 120000;
  g.setClip(gx, gy, gr - gx, laneh * 5);
  for (int i = m.nPkts - 1; i >= 0; i--) {
    const MMPkt& p = m.pkt(i);
    uint32_t age = m.nowMs - p.ms;
    if (age > WIN) continue;
    int k = laneOf(p.type), yy = gy + k * laneh;
    int bx = gx + 3 + (int)((uint64_t)age * (gr - gx - 10) / WIN);
    float q = (p.snr4 / 4.0f + 15) / 25; q = q < 0.3f ? 0.3f : q > 1 ? 1 : q;
    q = roundf(q * 4) / 4;                                 // a few steps, like the spec
    rect(bx, yy + 3, 5, laneh - 6, blend(laneColor(k), SECOND, q), -1, 0);
    if (age < 2500) g.drawRect(bx - 1, yy + 2, 7, laneh - 4, TXT);
  }
  g.noClip();
  if (m.nPkts && m.nowMs - m.pkt(0).ms <= WIN) {
    const MMPkt& p = m.pkt(0);
    sprintf(b, "last: %s %+.1f dB %d dBm", mmTypeName(p.type), p.snr4 / 4.0f, p.rssi);
    txt(x + 7, top + ch - 9, b, F11, TXT, 0, cw - 14);
  } else txt(x + 7, top + ch - 9, "Listening for traffic...", F11, DIM, 0, cw - 14);

  // recent messages
  int y = top + ch + 4; const int rh = PORTRAIT ? 40 : 30, rows = PORTRAIT ? 3 : 2;
  int shown = 0;
  for (int i = 0; i < m.nMsgs && shown < rows; i++) {
    MMMsg& mm = m.msg(i);
    int yy = y + shown * (rh + 2);
    homeRows[shown] = i;
    rect(x, yy, cw, rh, CARD, LINE, 6);
    const char* who = mm.out ? m.nodeName : mm.from;
    avatar(x + 5, yy + (rh - 24) / 2, 24, mm.ch >= 0 && mm.out ? "#" : who, false);
    char nm[40], ag[16];
    if (mm.ch >= 0) { char tt[40]; snprintf(nm, sizeof(nm), "%s", mm.out ? chanTitle(m.chanName(mm.ch), tt, sizeof(tt)) : mm.from); }
    else snprintf(nm, sizeof(nm), "%s", mm.out ? "You" : mm.from);
    ago(mm.ms, ag);
    txt(x + 35, rh == 30 ? yy + 9 : yy + 12, nm, F16B, TXT, 0, cw - 76);
    txt(x + 35, rh == 30 ? yy + 22 : yy + 29, mm.text, F11, mm.unread ? TXT : DIM, 0, cw - 42);
    txt(x + cw - 6, rh == 30 ? yy + 8 : yy + 12, ag, F11, DIM, 2);
    if (mm.unread) g.fillCircle(x + cw - 8, yy + rh - 8, 3, RED);
    hit(H_ROW, shown, x, yy, cw, rh);
    shown++;
  }
  for (int k = shown; k < 6; k++) homeRows[k] = -1;
  if (!shown) {
    txt(W / 2, y + 22, "No messages yet", F16B, DIM, 1);
    txt(W / 2, y + 40, "Chats you get show up here", F11, DIM, 1);
  }
}

// ---------- chats ----------
static bool hasText(const char* hay, const char* needle) {   // case-insensitive "contains"
  if (!needle[0]) return true;
  for (const char* h = hay; *h; h++) {
    const char *a = h, *b = needle;
    while (*a && *b && ((*a | 32) == (*b | 32))) { a++; b++; }
    if (!*b) return true;
  }
  return false;
}
bool MMView::isRoomKey(const uint8_t* key) const {
  for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 3 && !memcmp(m.contacts[i].key, key, 6)) return true;
  return false;
}
bool MMView::roomLoggedIn(const uint8_t* key) const {
  for (int i = 0; i < m.nRoomOk; i++) if (!memcmp(m.roomOk[i], key, 6)) return true;
  return false;
}
// rows for the current Chats tab: DMs and Channels are conversations; Rooms and Contacts are contacts
int MMView::chatRows(int* idx) {
  int n = 0;
  if (chatsMode == 3) {
    for (int i = 0; i < m.nContacts; i++)
      if (m.contacts[i].type == 1 && hasText(m.contacts[i].name, search)) idx[n++] = i;
    return n;
  }
  buildConvs();
  if (chatsMode == 2) {   // rooms: the newest post first, then rooms with nothing yet
    for (int k = 0; k < nConvs; k++) if (convs[k].dm && convs[k].last >= 0)
      for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 3 && !memcmp(m.contacts[i].key, convs[k].key, 6)) idx[n++] = i;
    for (int i = 0; i < m.nContacts; i++) {
      if (m.contacts[i].type != 3) continue;
      bool dup = false; for (int k = 0; k < n; k++) if (idx[k] == i) dup = true;
      if (!dup) idx[n++] = i;
    }
    return n;
  }
  for (int i = 0; i < nConvs; i++) if (convs[i].dm == (chatsMode == 0) && !(convs[i].dm && isRoomKey(convs[i].key))) idx[n++] = i;
  return n;
}
// a scrolling list: clips to y0..y1 and keeps the scroll in range
int MMView::listBegin(int scr, int y0, int y1, int total) {
  maxScroll[scr] = total - (y1 - y0) > 0 ? total - (y1 - y0) : 0;
  int& sc = scroll[scr];
  if (sc > maxScroll[scr]) sc = maxScroll[scr];
  if (sc < 0) sc = 0;
  g.setClip(0, y0, W, y1 - y0);
  listY0 = y0; listY1 = y1;
  return sc;
}
void MMView::drawChats() {
  static const char* const TABS[3] = {"DMs", "Channels", "Rooms"};
  if (chatsMode > 2) chatsMode = 0;
  segRight = 30; segmented(29, TABS, 3, chatsMode, H_SEG); segRight = 0;
  iconBtn(H_PAGESET, 2, W - 30, 30, "settings");   // Chat settings
  { // unread count on each tab (the Chat button below shows the total)
    int un[4] = {0, 0, 0, 0};
    for (int i = 0; i < m.nMsgs; i++) { const MMMsg& mm = m.msg(i); if (!mm.unread || mm.out) continue; if (mm.ch >= 0) un[1]++; else if (isRoomKey(mm.key)) un[2]++; else un[0]++; }
    for (int i = 0; i < 3; i++) if (un[i]) {
      char nb[6]; snprintf(nb, sizeof(nb), "%d", un[i] > 99 ? 99 : un[i]);
      const int sw = (W - 40) / 3, bxr = 5 + (i + 1) * sw - 4, bw2 = textW(nb, F11B) + 8;
      rect(bxr - bw2, 26, bw2, 13, RED, -1, 6); txt(bxr - bw2 / 2, 32, nb, F11B, 0xFFFF, 1);
    }
  }
  const int x = 5, cw = W - 10;
  int y0 = 59;
  if (chatsMode == 3) {
    input(H_SEARCH, x, y0, cw, 28, search, hwNav ? "Type to search contacts" : "Search contacts", "search", true, hwNav);
    y0 += 32;
  }
  static int idx[MM_MAX_CONTACTS + MM_MAX_CHANS + 16];
  int n = chatRows(idx);
  const int rh = chatsMode == 3 ? 36 : 43;
  // Channels: a "join or add" row, then hashtag channels heard nearby that you're not on
  // the Join button sits beside the first channel (a row of its own only when there are none)
  const int join0 = chatsMode == 1 && n == 0 ? 1 : 0, jw = cw / 4;
  const int nF = s.suggest ? m.nFound : 0;
  int extra = chatsMode == 1 ? join0 + (nF || !s.suggest ? 1 + nF : 0) + (s.suggest && m.privMsgs ? 1 : 0) : 0;
  int sc = listBegin(SCR_CHATS, y0, TABY - 2, (n + extra) * rh);
  char b[MM_TEXT_LEN + 40], ag[16];
  for (int k = 0; k < n + extra; k++) {
    int yy = y0 + k * rh - sc;
    if (yy + rh < y0 || yy > TABY) continue;
    if (k >= n) {
      int e = k - n + (join0 ? 0 : 1);
      if (e == 0) {   // + Join or add (no channels yet)
        rect(x, yy, cw, rh - 4, -1, LINE, 6);
        icon("plus", x + 12, yy + (rh - 4) / 2 - 8, ACC);
        txt(x + 36, yy + (rh - 4) / 2, "Join or add a channel", F14B, ACC, 0, cw - 44);
        hit(H_NEWCHAT, 0, x, yy, cw, rh - 4);
      } else if ((nF || !s.suggest) && e == 1) {   // section header, with the on/off switch
        txt(x + 2, yy + rh - 12, s.suggest ? (PORTRAIT ? "Heard nearby" : "Heard nearby, not added") : (PORTRAIT ? "Suggestions off" : "Channel suggestions are off"), F11B, DIM, 0, cw - 64);
        btn(H_SUGGEST, 0, x + cw - 56, yy + rh - 25, 56, 24, s.suggest ? "Hide" : "Show", false, nullptr, F11B);
      } else if (nF && e - 2 < nF) {
        const MMFound& f = m.found[e - 2];
        rect(x, yy, cw, 39, SECOND, LINE, 6);
        avatar(x + 6, yy + 6, 26, f.name, true);
        ago(f.ms, ag);
        txt(x + 39, yy + 11, f.name, F16B, TXT, 0, cw - 66 - textW(ag, F11) - 6 - 39);
        snprintf(b, sizeof(b), "%s: %s", f.from, f.text);
        txt(x + 39, yy + 27, b, F11, DIM, 0, cw - 110);
        txt(x + cw - 66, yy + 11, ag, F11, DIM, 2);
        btn(H_FOUNDADD, e - 2, x + cw - 58, yy + 7, 52, 25, "Add", true, nullptr, F13B);
      } else {   // private channels: heard, but can't be read without the key
        snprintf(b, sizeof(b), "Private channels: %u message%s heard", (unsigned)m.privMsgs, m.privMsgs == 1 ? "" : "s");
        txt(x + 2, yy + 12, b, F11, DIM, 0, cw - 4);
        txt(x + 2, yy + 26, "Can't be read without their key", F11, DIM, 0, cw - 4);
      }
      continue;
    }
    if (chatsMode == 3) {
      MMContact& c = m.contacts[idx[k]];
      rect(x, yy, cw, 32, CARD, LINE, 6);
      avatar(x + 5, yy + 3, 26, c.name, false);
      char kh[16]; sprintf(kh, "%02X%02X", c.key[0], c.key[1]);
      txt(x + 38, yy + 16, c.name, F16B, TXT, 0, cw - 48 - textW(kh, F11) - 8);
      txt(x + cw - 8, yy + 16, kh, F11, DIM, 2);
      hit(H_ROW, k, x, yy, cw, 32);
      continue;
    }
    if (chatsMode == 2) {   // a room: its newest post, or whether you're logged in
      MMContact& c = m.contacts[idx[k]];
      int last = -1, unread = 0;
      for (int i = 0; i < m.nMsgs; i++) { MMMsg& mm = m.msg(i); if (mm.ch < 0 && !memcmp(mm.key, c.key, 6)) { if (last < 0) last = i; if (mm.unread) unread++; } }
      rect(x, yy, cw, 39, CARD, LINE, 6);
      avatar(x + 6, yy + 6, 26, c.name, false, ORANGE);
      bool in = roomLoggedIn(c.key);
      { int rr = 8; if (last >= 0) { ago(m.msg(last).ms, ag); rr += textW(ag, F11) + 6; } if (in) rr += textW("in", F11B) + 14;
        txt(x + 39, yy + 11, c.name, F16B, TXT, 0, cw - 39 - rr); }
      if (last >= 0) {
        MMMsg& mm = m.msg(last);
        snprintf(b, sizeof(b), "%s: %s", mm.out ? "You" : mm.from, mm.text);
        txt(x + 39, yy + 27, b, F11, unread ? TXT : DIM, 0, cw - 46 - (unread ? 20 : 0));
        ago(mm.ms, ag); txt(x + cw - 8, yy + 11, ag, F11, DIM, 2);
      } else txt(x + 39, yy + 27, in ? "Logged in - no posts yet" : "Tap to log in", F11, DIM, 0, cw - 46);
      if (in) { int pw = textW("in", F11B) + 10; rect(x + cw - 8 - pw - (last >= 0 ? 26 : 0), yy + 4, pw, 14, SECOND, -1, 7); txt(x + cw - 8 - pw / 2 - (last >= 0 ? 26 : 0), yy + 11, "in", F11B, GREEN, 1); }
      if (unread) {
        char u[8]; sprintf(u, "%d", unread > 99 ? 99 : unread);
        rect(x + cw - 22, yy + 20, 16, 15, RED, -1, 7); txt(x + cw - 14, yy + 27, u, F11B, 0xFFFF, 1);
      }
      hit(H_ROW, k, x, yy, cw, 39);
      continue;
    }
    MMConv& c = convs[idx[k]];
    int rw = chatsMode == 1 && k == 0 ? cw - jw - 4 : cw;
    if (rw != cw) {   // Join or add, next to the first channel
      int jx = x + rw + 4;
      rect(jx, yy, jw, 39, SECOND, ACC, 6);
      icon("plus", jx + jw / 2 - 8, yy + 5, ACC);
      txt(jx + jw / 2, yy + 29, "Join", F12B, ACC, 1, jw - 4);
      hit(H_NEWCHAT, 0, jx, yy, jw, 39);
    }
    const int cw = rw;
    rect(x, yy, cw, 39, CARD, LINE, 6);
    char nm[40];
    if (c.dm) snprintf(nm, sizeof(nm), "%s", c.name); else chanTitle(c.name, nm, sizeof(nm));
    avatar(x + 6, yy + 6, 26, nm, !c.dm);
    { int rr = 8; if (c.last >= 0) { ago(m.msg(c.last).ms, ag); rr += textW(ag, F11) + 6; }
      txt(x + 39, yy + 11, nm, F16B, TXT, 0, cw - 39 - rr); }
    if (c.last >= 0) {
      MMMsg& mm = m.msg(c.last);
      if (c.dm || mm.out) snprintf(b, sizeof(b), "%s%s", mm.out ? "You: " : "", mm.text);
      else snprintf(b, sizeof(b), "%s: %s", mm.from, mm.text);
      txt(x + 39, yy + 27, b, F11, c.unread ? TXT : DIM, 0, cw - 46 - (c.unread ? 20 : 0));
      ago(mm.ms, ag);
      txt(x + cw - 8, yy + 11, ag, F11, DIM, 2);
    } else txt(x + 39, yy + 27, "No messages yet", F11, DIM, 0, cw - 46);
    if (c.unread) {
      char u[8]; sprintf(u, "%d", c.unread > 99 ? 99 : c.unread);
      rect(x + cw - 22, yy + 20, 16, 15, RED, -1, 7); txt(x + cw - 14, yy + 27, u, F11B, 0xFFFF, 1);
    }
    hit(H_ROW, k, x, yy, cw, 39);
  }
  g.noClip();
  if (!n && chatsMode != 1) {
    const char* a = chatsMode == 0 ? "No direct messages yet" : chatsMode == 2 ? "No rooms yet" : (search[0] ? "No contacts match" : "No contacts yet");
    const char* c2 = chatsMode == 0 ? "Open someone in Contacts to start one" : chatsMode == 2 ? "Add a room server from Contacts > Heard" : (search[0] ? "Try fewer letters" : "Add people from Nodes > Adverts");
    txt(W / 2, y0 + 34, a, F16B, DIM, 1); txt(W / 2, y0 + 52, c2, F11, DIM, 1);
  }
}

// ---------- conversation ----------
void MMView::drawThread() {
  rect(0, 24, W, 27, CARD, -1, 0);
  icon("left", 6, 29, ACC); hit(H_BACK, 0, 1, 25, 24, 24);
  char title[40] = "";
  const bool room = thDM && isRoomKey(thKey), roomIn = room && roomLoggedIn(thKey);
  if (room) for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, thKey, 6)) snprintf(title, sizeof(title), "%s", m.contacts[i].name);
  if (title[0]) {}
  else if (thDM) {
    for (int i = 0; i < m.nContacts && !title[0]; i++) if (!memcmp(m.contacts[i].key, thKey, 6)) snprintf(title, sizeof(title), "%s", m.contacts[i].name);   // the contact's name, even before they've written
    for (int i = 0; i < m.nNodes && !title[0]; i++) if (!memcmp(m.nodes[i].key, thKey, 6) && m.nodes[i].name[0]) snprintf(title, sizeof(title), "%s", m.nodes[i].name);
    for (int i = 0; i < m.nMsgs && !title[0]; i++) { MMMsg& mm = m.msg(i); if (msgInThread(mm) && !mm.out) snprintf(title, sizeof(title), "%s", mm.from); }
    if (!title[0]) strcpy(title, "Direct message");
  } else chanTitle(m.chanName(thCh), title, sizeof(title));
  if (room) {
    const char* st = roomIn ? "Logged in" : m.roomState == 1 && !memcmp(m.roomKey, thKey, 6) ? "Logging in..." : "Room";
    int pw = textW(st, F11B) + 12;
    rect(W - pw - 6, 30, pw, 16, SECOND, -1, 8); txt(W - 6 - pw / 2, 38, st, F11B, roomIn ? GREEN : DIM, 1);
    txt(28, 37, title, F22B, TXT, 0, W - 40 - pw);
  } else txt(28, 37, title, F22B, TXT, 0, W - 34);
  if (thDM) hit(H_THNAME, 0, 28, 25, W - 100 < textW(title, F22B) + 8 ? W - 100 : textW(title, F22B) + 8, 24);   // name: their contact page
  g.drawFastHLine(0, 50, W, LINE);

  const int iy = TABY - 33, top = 52, bot = iy - 3 - (room && !roomIn ? 17 : 0);
  const int maxB = W - 52 < 252 ? W - 52 : 252;
  g.setClip(0, top, W, bot - top);
  int y = bot + scroll[SCR_THREAD], total = 0;
  char lines[6][64], meta[40], ag[16];
  for (int i = 0; i < m.nMsgs; i++) {
    MMMsg& mm = m.msg(i);
    if (!msgInThread(mm)) continue;
    mm.unread = false;
    int32_t locLa = 0, locLo = 0; const bool isLoc = mmParseLoc(mm.text, locLa, locLo);
    int n, bw = 0;
    if (isLoc) {   // a shared location: tap the bubble to see it on the map
      strcpy(lines[0], mm.out ? "My location" : "Location");
      snprintf(lines[1], sizeof(lines[1]), "%.5f, %.5f", locLa / 1e6, locLo / 1e6);
      if (mm.out) { strcpy(lines[2], "Tap to view on map"); } else distStr(locLa, locLo, lines[2], sizeof(lines[2]));
      n = 3; bw = 0; for (int k = 0; k < n; k++) { int w = textW(lines[k], k ? F14 : F16B) + (k ? 0 : 22); if (w > bw) bw = w; }
    } else { n = wrap(mm.text, maxB - 14, F16, lines, 6); for (int k = 0; k < n; k++) { int w = textW(lines[k], F16); if (w > bw) bw = w; } }
    bw += 14;
    bool showName = !mm.out && (!thDM || room);
    int bh = n * 17 + 10, blockH = (showName ? 14 : 0) + bh + 16;
    y -= blockH; total += blockH;
    if (y > bot || y + blockH < top) continue;
    ago(mm.ms, ag);
    if (mm.out && mm.ch >= 0) {
      if (mm.hops) snprintf(meta, sizeof(meta), "%s - %d rptr", ag, mm.hops);
      else snprintf(meta, sizeof(meta), "%s - %s", ag, m.nowMs - mm.ms < 30000 ? "..." : "no rptr");
    } else if (mm.out) {   // direct message: delivery confirmation (hops = state, snr4 = trip time in 0.1 s)
      if (mm.hops == 1) snprintf(meta, sizeof(meta), "%s - delivered %d.%ds", ag, mm.snr4 / 10, mm.snr4 % 10);
      else if (mm.hops == 2) snprintf(meta, sizeof(meta), "%s - no ACK", ag);
      else snprintf(meta, sizeof(meta), "%s%s", ag, mm.ts ? " - ..." : "");
    } else if (mm.hops == 0xFF) snprintf(meta, sizeof(meta), "%s - direct", ag);
    else snprintf(meta, sizeof(meta), "%s - %d hop%s", ag, mm.hops, mm.hops == 1 ? "" : "s");
    int yy = y;
    if (showName) { txt(9, yy + 6, mm.from, F11B, mmHue(mm.from), 0, W - 20); yy += 14; }
    if (isLoc) {
      int bx = mm.out ? W - 7 - bw : 7;
      rect(bx, yy, bw, bh, mm.out ? SECOND : CARD, mm.out ? -1 : ACC, 8);
      icon("map", bx + 6, yy + 4, ACC);
      txt(bx + 28, yy + 13, lines[0], F16B, TXT, 0);
      txt(bx + 7, yy + 30, lines[1], F14, TXT, 0);
      txt(bx + 7, yy + 47, lines[2], F14, ACC, 0);
      hit(H_MSGLOC, i, bx, yy, bw, bh);
      if (mm.out) txt(W - 9, yy + bh + 7, meta, F11, mm.ch < 0 ? (mm.hops == 1 ? GREEN : mm.hops == 2 ? ORANGE : DIM) : DIM, 2);
      else txt(9, yy + bh + 7, meta, F11, DIM, 0);
    } else if (mm.out) {
      int bx = W - 7 - bw;
      rect(bx, yy, bw, bh, SECOND, -1, 8);
      for (int k = 0; k < n; k++) txt(bx + 7, yy + 13 + k * 17, lines[k], F16, TXT, 0);
      uint16_t mc = mm.ch < 0 ? (mm.hops == 1 ? GREEN : mm.hops == 2 ? ORANGE : DIM) : DIM;
      txt(W - 9, yy + bh + 7, meta, F11, mc, 2);
    } else {
      rect(7, yy, bw, bh, CARD, msgInfo == i ? ACC : LINE, 7);
      for (int k = 0; k < n; k++) txt(14, yy + 13 + k * 17, lines[k], F16, TXT, 0);
      txt(9, yy + bh + 7, meta, F11, DIM, 0);
      hit(H_MSGINFO, i, 7, yy, bw, bh);   // tap: who it came through
    }
  }
  maxScroll[SCR_THREAD] = total - (bot - top) > 0 ? total - (bot - top) : 0;
  if (scroll[SCR_THREAD] > maxScroll[SCR_THREAD]) scroll[SCR_THREAD] = maxScroll[SCR_THREAD];
  if (scroll[SCR_THREAD] < 0) scroll[SCR_THREAD] = 0;
  g.noClip();
  if (!total) txt(W / 2, (top + bot) / 2, room && !roomIn ? "Log in to read the posts" : "Say hi!", F16B, DIM, 1);
  if (room && !roomIn) {   // log in to the room: password (or Guest), then its posts arrive
    bool mine = !memcmp(m.roomKey, thKey, 6);
    const char* note = mine && m.roomMsg[0] ? m.roomMsg : "Room server: log in to read and post";
    { char ln[2][64]; int nl = wrap(note, W - 16, F11, ln, 2);   // up to 2 lines, above the password box
      for (int k = 0; k < nl; k++) txt(8, iy - 10 - (nl - 1 - k) * 13, ln[k], F11, mine && m.roomState == 3 ? RED : DIM, 0, W - 16); }
    int bw = 54, iw = W - 10 - 2 * bw - 8;
    char dots[24]; int l = hwNav ? (int)strlen(roomPass) : kbLen; if (l > 20) l = 20; memset(dots, '*', l); dots[l] = 0;
    input(H_RPASS, 5, iy, iw, 28, dots, hwNav ? "Type the password" : "Password", nullptr, false, hwNav);
    btn(H_RLOGIN, 0, 5 + iw + 4, iy, bw, 28, "Log in", true, nullptr, F13B);
    btn(H_RGUEST, 0, W - 5 - bw, iy, bw, 28, "Guest", false, nullptr, F13B);
    return;
  }
  // compose line: on the T-Deck you type straight into it
  const bool locOk = thDM && !room;                 // people only: rooms and channels don't get the location button
  input(H_COMPOSE, 5, iy, W - (locOk ? 70 : 40), 28, kb, hwNav ? "Type a message" : "Write a message", nullptr, false, hwNav || kbLen > 0);
  if (locOk) iconBtn(H_LOCMENU, 0, W - 62, iy, "map", 28, 28, locMenu);
  iconBtn(H_SEND, 0, W - 31, iy, "send", 26, 28);
  if (locOk && locMenu) {   // send my location, in a card above the compose line
    const int ch = 74, cy = iy - ch - 4, cx = 5, cwid = W - 10;
    rect(cx, cy, cwid, ch, CARD, ACC, 8);
    txt(cx + 8, cy + 11, "Location", F13B, TXT, 0);
    txt(cx + cwid - 8, cy + 11, m.gpsFix ? "GPS fix" : "No GPS fix", F11, m.gpsFix ? GREEN : ORANGE, 2);
    btn(H_LOCSEND, 0, cx + 6, cy + 24, cwid - 12, 40, "Send my location", true, "map", F14B, m.gpsFix ? -1 : DIM);
  }
  if (msgInfo >= 0 && msgInfo < m.nMsgs) drawMsgInfo(m.msg(msgInfo), iy);
}

// one hop of a message's path: the repeater whose key starts with that byte (or the byte, if unknown/several)
void MMView::hopName(uint8_t b, char* out, int n) {
  const char* names[4]; int hits = 0;
  auto add = [&](const char* nm) { if (!nm || !nm[0]) return; for (int k = 0; k < hits && k < 4; k++) if (!strcmp(names[k], nm)) return; if (hits < 4) names[hits] = nm; hits++; };
  for (int i = 0; i < m.nNodes; i++) if (m.nodes[i].key[0] == b && m.nodes[i].type == 2) add(m.nodes[i].name);
  for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].key[0] == b && m.contacts[i].type == 2) add(m.contacts[i].name);
  if (hits == 1) snprintf(out, n, "%s", names[0]);
  else if (hits > 1) snprintf(out, n, "%02X (%d?)", b, hits);
  else snprintf(out, n, "%02X", b);
}
// tapped message: when, how strong, and the repeaters it came through
void MMView::drawMsgInfo(const MMMsg& mm, int iy) {
  char note[96] = "", ag[16], l1[64];
  ago(mm.ms, ag);
  snprintf(l1, sizeof(l1), "%s - SNR %+.1f dB", ag, mm.snr4 / 4.0f);
  const bool list = mm.hops && mm.hops != 0xFF && mm.pathN;   // the repeaters, one per line, in the order it came through
  if (mm.hops == 0xFF) strcpy(note, "Came straight to you on a saved route (no path to show)");
  else if (mm.hops == 0) strcpy(note, "Heard directly: no repeaters in between");
  else if (!mm.pathN) snprintf(note, sizeof(note), "%d hops (path not saved for older messages)", mm.hops);
  const int cwid = W - 10, cx = 5, lh = 15, top = 52;
  char lines[4][64]; int n = 0, rows = 0, cols = 1;
  const int nItems = list ? mm.pathN + (mm.pathN < mm.hops ? 1 : 0) : 0;
  if (list) {
    int maxRows = (iy - 4 - top - (PORTRAIT ? 52 : 38)) / lh; if (maxRows < 2) maxRows = 2;
    cols = nItems <= maxRows ? 1 : 2;
    rows = (nItems + cols - 1) / cols;
  } else { n = wrap(note, cwid - 16, F14, lines, 4); rows = n; }
  const int ch = (list && !PORTRAIT ? 32 : 46) + rows * (list ? lh : 16) + 6, cy = iy - ch - 4;
  rect(cx, cy, cwid, ch, CARD, ACC, 8);
  char t[48]; if (mm.hops != 0xFF && mm.hops) snprintf(t, sizeof(t), "Path - %d hop%s", mm.hops, mm.hops == 1 ? "" : "s"); else strcpy(t, "Message details");
  txt(cx + 8, cy + 11, t, F14B, TXT, 0, cwid - 40);
  icon("close", cx + cwid - 22, cy + 3, DIM);
  txt(cx + 8, cy + 29, list ? (PORTRAIT ? l1 : "") : l1, F11, DIM, 0, cwid - 16);
  if (list && !PORTRAIT) txt(cx + cwid - 30, cy + 11, l1, F11, DIM, 2);   // landscape: when / SNR beside the title
  if (list) {
    const int colw = (cwid - 16) / cols, y0 = cy + (PORTRAIT ? 46 : 32);
    char one[32], num[6];
    for (int k = 0; k < nItems; k++) {
      int c = k / rows, r = k % rows, xx = cx + 8 + c * colw, yy = y0 + r * lh;
      if (k < mm.pathN) { hopName(mm.path[k], one, sizeof(one)); snprintf(num, sizeof(num), "%d", k + 1); }
      else { snprintf(one, sizeof(one), "+%d more, not saved", mm.hops - mm.pathN); strcpy(num, ""); }
      txt(xx + 12, yy, num, F12B, ACC, 2);
      bool known = k < mm.pathN && !(strlen(one) == 2 && isxdigit((unsigned char)one[0]) && isxdigit((unsigned char)one[1]));   // a bare ID = a repeater this radio doesn't know
      txt(xx + 17, yy, one, F12, known ? TXT : DIM, 0, colw - 21);
    }
  } else for (int k = 0; k < n; k++) txt(cx + 8, cy + 46 + k * 16, lines[k], F14, TXT, 0, cwid - 16);
  hit(H_MSGCLOSE, 0, cx, cy, cwid, ch);
}

// ---------- nodes ----------
int MMView::sortNodes(int* order) {
  int n = m.nNodes;
  for (int i = 0; i < n; i++) order[i] = i;
  for (int a = 1; a < n; a++) {
    int t = order[a], b = a - 1;
    bool pt = m.isPinned(m.nodes[t].key);
    while (b >= 0) {
      bool pb = m.isPinned(m.nodes[order[b]].key);
      if (pb && !pt) break;
      if (pb == pt && m.nodes[order[b]].ms >= m.nodes[t].ms) break;
      order[b + 1] = order[b]; b--;
    }
    order[b + 1] = t;
  }
  return n;
}
// Adverts: everyone who isn't a repeater, newest first. Repeaters: pinned first, then heard newest first,
// then saved ones not heard since boot.
// Contacts rows. People / Repeaters / Rooms: saved contacts of that kind (shown with what we last heard
// from them), plus for repeaters and rooms the ones heard nearby. Heard: anything heard that isn't saved yet.
static bool typeInTab(uint8_t t, int tab) { return tab == 0 ? (t == 1 || t == 4 || t == 0) : tab == 1 ? t == 2 : tab == 2 ? t == 3 : true; }
int MMView::nodeRows(int16_t* kind, int16_t* idx) {
  int n = nodeRowsAll(kind, idx);
  if (!cSearch[0]) return n;
  int k = 0;   // keep the rows whose name has the search text (any case)
  for (int r = 0; r < n; r++) {
    const char* nm = kind[r] == 1 ? m.contacts[idx[r]].name : m.nodes[idx[r]].name;
    if (strcasestr(nm, cSearch)) { kind[k] = kind[r]; idx[k] = idx[r]; k++; }
  }
  return k;
}
int MMView::nodeRowsAll(int16_t* kind, int16_t* idx) {
  int order[MM_MAX_NODES]; int nn = sortNodes(order), n = 0;
  const int cap = MM_MAX_NODES + MM_MAX_CONTACTS - 1;
  if (nodesMode == 3) {
    for (int i = 0; i < nn && n < cap; i++) if (!m.nodes[order[i]].inContacts) { kind[n] = 0; idx[n++] = order[i]; }
    return n;
  }
  for (int pass = 0; pass < 2; pass++) {   // starred first
    for (int i = 0; i < nn && n < cap; i++) {
      MMNode& nd = m.nodes[order[i]];
      if (!typeInTab(nd.type, nodesMode) || m.isPinned(nd.key) != (pass == 0)) continue;
      if (nodesMode == 0 && !nd.inContacts) continue;   // people you haven't added live under Heard
      kind[n] = 0; idx[n++] = order[i];
    }
    for (int i = 0; i < m.nContacts && n < cap; i++) {
      MMContact& c = m.contacts[i];
      if (!typeInTab(c.type, nodesMode) || m.isPinned(c.key) != (pass == 0)) continue;
      bool heard = false;
      for (int k = 0; k < nn; k++) if (!memcmp(m.nodes[order[k]].key, c.key, 6)) { heard = true; break; }
      if (heard) continue;
      kind[n] = 1; idx[n++] = i;
    }
  }
  return n;
}
void MMView::drawNodes() {
  static const char* const TABS[4] = {"People", "Repeaters", "Rooms", "Heard"};
  static const char* const TABSP[4] = {"People", "Rptrs", "Rooms", "Heard"};   // portrait: "Repeaters" doesn't fit
  if (selMode && nodesMode == 3) selMode = false;
  segRight = 30; segmented(29, PORTRAIT ? TABSP : TABS, 4, nodesMode, H_SEG); segRight = 0;
  iconBtn(H_PAGESET, 1, W - 30, 30, "settings");   // Contacts settings
  const int x = 5, cw = W - 10, y0 = 59, rh = PORTRAIT ? 52 : 35, barH = 32;
  static int16_t kind[MM_MAX_NODES + MM_MAX_CONTACTS], idx[MM_MAX_NODES + MM_MAX_CONTACTS];
  int n = nodeRows(kind, idx);
  const int by = TABY - barH - 3;
  int sc = listBegin(SCR_NODES, y0, by - 4, n * (rh + 2));   // the list ends above the bottom buttons
  char meta[48], snr[16], ag[16];
  static const char* tn[] = {"node", "person", "repeater", "room", "sensor"};
  for (int r = 0; r < n; r++) {
    int yy = y0 + r * (rh + 2) - sc;
    if (yy + rh < y0 || yy > TABY) continue;
    const uint8_t* key; const char* name; uint8_t type; bool heard = kind[r] == 0, inC = true;
    MMNode* nd = heard ? &m.nodes[idx[r]] : nullptr;
    if (heard) { key = nd->key; name = nd->name; type = nd->type; inC = nd->inContacts; }
    else { MMContact& c = m.contacts[idx[r]]; key = c.key; name = c.name; type = c.type; }
    bool pin = m.isPinned(key), add = !inC && !selMode, sel = selMode && inC && isSel(key);
    uint16_t sc2 = DIM;
    if (heard) {
      ago(nd->ms, ag);
      if (nd->hops == 0xFF || nd->hops == 0) snprintf(meta, sizeof(meta), "%s - direct - %s", tn[type < 5 ? type : 0], ag);
      else snprintf(meta, sizeof(meta), "%s - %d hop%s - %s", tn[type < 5 ? type : 0], nd->hops, nd->hops == 1 ? "" : "s", ag);
      float s = nd->snr4 / 4.0f; snprintf(snr, sizeof(snr), "%+.1f dB", s); sc2 = snrCol(s);
    } else { snprintf(meta, sizeof(meta), "%s - not heard yet", tn[type < 5 ? type : 0]); strcpy(snr, "-"); }
    rect(x, yy, cw, rh, sel ? SECOND : CARD, sel ? ACC : LINE, 6);
    static const char* ini[] = {"?", "C", "R", "S", "E"};
    if (selMode && inC) {   // a tick circle instead of the avatar
      g.drawCircle(x + 18, yy + 17, 10, sel ? ACC : DIM);
      if (sel) { g.fillCircle(x + 18, yy + 17, 10, ACC); g.drawLine(x + 13, yy + 17, x + 17, yy + 21, CARD); g.drawLine(x + 17, yy + 21, x + 24, yy + 13, CARD); }
    } else avatar(x + 5, yy + 4, 26, ini[type < 5 ? type : 0], false, type == 2 ? GREEN : type == 1 ? ACC : ORANGE);
    const int start = x + 36;
    if (PORTRAIT) {
      txt(start, yy + 11, name, F16B, TXT, 0, cw - 43 - (pin ? 20 : 0));
      if (pin) icon("star", x + cw - 22, yy + 4, YEL);
      txt(start, yy + 28, meta, F11, DIM, 0, cw - 42 - (add ? 50 : 0));
      txt(start, yy + 43, snr, F11B, sc2, 0);
      if (add) btn(H_ADD, r, x + cw - 49, yy + 26, 45, 24, "+Add", true, nullptr, F12B);
      hit(H_ROW, r, x, yy, cw - (add ? 49 : 0), rh, !add);
    } else {
      int end = x + cw - (add ? 47 : 5);
      int nmax = end - start - (pin ? 18 : 0);
      txt(start, yy + 10, name, F16B, TXT, 0, nmax);
      if (pin) { int nw = textW(name, F16B); if (nw > nmax) nw = nmax; icon("star", start + nw + 3, yy + 3, YEL); }
      txt(start, yy + 25, meta, F11, DIM, 0, end - start - 53);
      txt(end - 3, yy + 25, snr, F11B, sc2, 2);
      if (add) btn(H_ADD, r, x + cw - 45, yy + 5, 40, 24, "+Add", true, nullptr, F11B);
      hit(H_ROW, r, x, yy, cw - (add ? 47 : 0), rh, !add);
    }
  }
  g.noClip();
  if (!n) {
    static const char* const E1[4] = {"No people yet", "No repeaters yet", "No rooms yet", "Nothing new heard"};
    static const char* const E2[4] = {"Tap + to add someone", "They show up as their adverts arrive", "Room servers show up as their adverts arrive", "Nodes you hear but haven't added show up here"};
    txt(W / 2, y0 + 40, cSearch[0] ? "No matches" : E1[nodesMode], F16B, DIM, 1);
    txt(W / 2, y0 + 58, E2[nodesMode], F11, DIM, 1, W - 20);
  }
  // bottom buttons: Select and + normally; while selecting: All / Delete N / Done
  rect(0, by - 3, W, barH + 6, BAR, -1, 0); g.drawFastHLine(0, by - 4, W, LINE);
  if (selMode) {
    const int bw = (cw - 8) / 3;
    btn(H_SELALL, 0, x, by, bw, barH - 4, "All", false, nullptr, F14B);
    char db[20]; snprintf(db, sizeof(db), nSel ? "Delete %d" : "Delete", nSel);
    rect(x + bw + 4, by, bw, barH - 4, nSel ? RED : SECOND, nSel ? RED : LINE, 6);
    txt(x + bw + 4 + bw / 2, by + (barH - 4) / 2, db, F14B, nSel ? 0xFFFF : DIM, 1, bw - 4);
    hit(H_SELDEL, 0, x + bw + 4, by, bw, barH - 4);
    btn(H_SELDONE, 0, x + 2 * (bw + 4), by, cw - 2 * (bw + 4), barH - 4, "Done", true, nullptr, F14B);
  } else {
    const int pw = 44;
    rect(x + cw - pw, by, pw, barH - 2, ACC, ACC, (barH - 2) / 2);
    icon("plus", x + cw - pw / 2 - 8, by + (barH - 2) / 2 - 8, CARD); hit(H_PLUS, 0, x + cw - pw, by, pw, barH - 2);
    if (nodesMode != 3 && n) btn(H_SELECT, 0, x + cw - pw - 84, by, 78, barH - 2, "Select", false, nullptr, F14B);
    if (cSearch[0]) {   // what's being searched, tap to clear
      char sb[40]; snprintf(sb, sizeof(sb), "\"%s\"  x", cSearch);
      btn(H_CSEARCH, 1, x, by, x + cw - pw - 92 - x, barH - 2, sb, true, "search", F12B);
    } else btn(H_CSEARCH, 0, x, by, 40, barH - 2, "", false, "search", F12B);
  }
}

// + on Contacts: the ways to add someone
void MMView::drawAddMenu() {
  title("Add a contact", 24);
  static const char* const L[5] = {"From Heard", "Type their code", "Show my QR code", "Advert nearby", "Advert flood"};
  static const char* const S[5] = {"Heard, not added yet", "Their 64-character key", "They scan it with their app", "Nearby radios add you", "Whole mesh (sparingly)"};
  static const char* const I[5] = {"nodes", "plus", "qr", "advert", "flood"};
  const int x = 5, cw = W - 10, rh = PORTRAIT ? 44 : 26;
  int y = 53;
  for (int i = 0; i < 5; i++, y += rh + 3) {
    rect(x, y, cw, rh, CARD, LINE, 6);
    icon(I[i], x + 8, y + rh / 2 - 8, ACC);
    if (PORTRAIT) { txt(x + 32, y + 14, L[i], F14B, TXT, 0, cw - 40); txt(x + 32, y + 31, S[i], F11, DIM, 0, cw - 40); }
    else { txt(x + 32, y + rh / 2, L[i], F14B, TXT, 0, 130); txt(x + 168, y + rh / 2, S[i], F11, DIM, 0, cw - 172); }
    hit(H_ADDOPT, i, x, y, cw, rh);
  }
}

static const float ZOOM_MPP[] = {2.5f, 6, 15, 40, 100, 250};   // meters per pixel
#define NZOOM 6
#define MAP_TOP ((s_mapFull || s_mapBig) ? 0 : TOP)
#define MAP_BOT ((s_mapFull || s_mapBig) ? VH : TABY - 32)   // the Ping / Auto row sits below
#define MAP_END ((s_mapFull || s_mapBig) ? VH : TABY)

static uint16_t snrColor(int snr4, uint8_t heard) {
  if (!heard) return RED;
  float s = snr4 / 4.0f;
  return s >= 0 ? GREEN : s >= -8 ? YEL : ORANGE;
}

int MMView::nZoom() {
  if (tiles && tiles->zMax >= 0) return tiles->zMax - tiles->zMin + 1;
  return NZOOM;
}

// Draw the SD card street map under everything else. Returns how many tiles were drawn.
int MMView::drawTiles(double lat0, double lon0, int z, int cx, int cy) {
  double world = 256.0 * (double)(1L << z);
  double latR = lat0 * 0.017453292519943;
  double pcx = (lon0 + 180.0) / 360.0 * world;
  double pcy = (1.0 - __builtin_log(__builtin_tan(latR) + 1.0 / __builtin_cos(latR)) / 3.14159265358979) / 2.0 * world;
  long ox = (long)pcx - cx, oy = (long)pcy - cy;           // global pixel of screen (0,0)
  int drawn = 0; long nT = 1L << z;
  long tx0 = (ox >= 0 ? ox / 256 : -((-ox + 255) / 256)), tx1 = (ox + W - 1) / 256;
  long ty0 = (oy + MAP_TOP) / 256, ty1 = (oy + MAP_END - 1) / 256;
  for (long ty = ty0; ty <= ty1; ty++) {
    if (ty < 0 || ty >= nT) continue;
    for (long tx = tx0; tx <= tx1; tx++) {
      long wx = ((tx % nT) + nT) % nT;
      const uint16_t* t = tiles->get(z, (int)wx, (int)ty);
      int up = 0, qx = 0, qy = 0;
      // missing (empty land or open water): stretch a less detailed tile, up to 4 levels out
      for (int k = 1; !t && k <= 4 && z - k >= tiles->zMin; k++) {
        t = tiles->get(z - k, (int)(wx >> k), (int)(ty >> k));
        if (t) { up = k; int span = 256 >> k; qx = (int)(wx & ((1 << k) - 1)) * span; qy = (int)(ty & ((1 << k) - 1)) * span; }
      }
      if (!t) continue;
      drawn++;
      long sx = tx * 256 - ox, sy = ty * 256 - oy;     // tile's top-left on screen
      int x0 = sx < 0 ? -sx : 0, x1 = sx + 256 > W ? W - sx : 256;
      int y0 = sy < MAP_TOP ? MAP_TOP - sy : 0, y1 = sy + 256 > MAP_END ? MAP_END - sy : 256;
      for (int yy = y0; yy < y1; yy++) {
        uint16_t* dst = g.buf + (sy + yy) * W + sx;
        if (!up) memcpy(dst + x0, t + yy * 256 + x0, (x1 - x0) * 2);
        else {   // enlarged: blend the 4 nearest source pixels so it looks soft, not blocky
          const int sc = 1 << up, fy256 = ((yy & (sc - 1)) * 256 + 128) / sc - 128;
          int sy0 = qy + (yy >> up), sy1 = sy0, wy = fy256;
          if (wy < 0) { sy0--; wy += 256; } else sy1++;
          if (sy0 < 0) sy0 = 0; if (sy1 > 255) sy1 = 255;
          const uint16_t *r0 = t + sy0 * 256, *r1 = t + sy1 * 256;
          for (int xx = x0; xx < x1; xx++) {
            int fx = ((xx & (sc - 1)) * 256 + 128) / sc - 128, sx0 = qx + (xx >> up), sx1 = sx0, wx = fx;
            if (wx < 0) { sx0--; wx += 256; } else sx1++;
            if (sx0 < 0) sx0 = 0; if (sx1 > 255) sx1 = 255;
            uint16_t a = r0[sx0], b = r0[sx1], c = r1[sx0], d = r1[sx1];
            if (a == b && a == c && a == d) { dst[xx] = a; continue; }
            auto ch = [&](int sh, int mk) {
              int A = (a >> sh) & mk, B = (b >> sh) & mk, C = (c >> sh) & mk, D = (d >> sh) & mk;
              int top = A * (256 - wx) + B * wx, bot = C * (256 - wx) + D * wx;
              return ((top * (256 - wy) + bot * wy) >> 16) & mk;
            };
            dst[xx] = (uint16_t)((ch(11, 31) << 11) | (ch(5, 63) << 5) | ch(0, 31));
          }
        }
      }
    }
  }
  return drawn;
}

void MMView::drawMap() {
  // pings: the full SD history when there is one, else the last 200 in memory. i = 0 is the newest.
  struct PP { int32_t lat, lon; uint32_t ts; uint8_t heard; int8_t bestSnr4; bool del; };
  const int NP = m.hist && m.nHist ? m.nHist : m.nPings;
  auto P0 = [&](int i) -> PP {
    if (m.hist && m.nHist) { const MMHist& h = m.hist[NP - 1 - i]; return {h.lat, h.lon, h.ts, h.heard, h.bestSnr4, (h.flags & 1) != 0}; }
    MMPing& q = m.ping(i); return {q.lat, q.lon, q.ts, q.heard, q.bestSnr4, false};
  };
  auto P = [&](int i) -> PP { PP p = P0(i); if (m.driveOnly && p.ts && p.ts < m.driveTs) p.del = true; return p; };   // "this drive": hide older pings
  const bool lt = s.mapLight;
  if (tiles) tiles->setLight(lt);
  const uint16_t MAPBG = lt ? RGB(242, 239, 232) : RGB(8, 22, 30), GRID = lt ? RGB(222, 218, 208) : RGB(18, 42, 54);
  g.fillRect(0, MAP_TOP, W, MAP_END - MAP_TOP, MAPBG);
  const bool tileMode = tiles && tiles->zMax >= 0;
  if (m.zoom < 0) m.zoom = 0;
  if (m.zoom >= nZoom()) m.zoom = nZoom() - 1;
  const int tz = tileMode ? tiles->zMax - m.zoom : 0;
  float mpp = tileMode ? 156543.03f * __builtin_cosf(m.lat / 1e6f * 0.0174533f) / (float)(1L << tz) : ZOOM_MPP[m.zoom];
  if (tileMode && !mapFollow && mapSet) mpp = 156543.03f * __builtin_cosf(mapLat / 1e6f * 0.0174533f) / (float)(1L << tz);
  else if (tileMode && !m.lat && NP) mpp = 156543.03f * __builtin_cosf(P(0).lat / 1e6f * 0.0174533f) / (float)(1L << tz);
  // center: me, else the last ping. The map only re-centers when I drift 30 px away,
  // so the drawn background can be reused (cached) between frames.
  int32_t meLat = m.lat, meLon = m.lon;
  bool haveCenter = m.gpsFix || (m.lat || m.lon);
  if (!haveCenter && NP) { PP p0 = P(0); meLat = p0.lat; meLon = p0.lon; haveCenter = true; }
  static int cZoom = -1, cW = 0;
  int32_t &cLat = mapLat, &cLon = mapLon;
  if (!mapFollow && mapSet) haveCenter = true;      // dragged: stay where the finger left it
  else if (haveCenter) {
    float cl = __builtin_cosf(meLat / 1e6f * 0.0174533f);
    float dxp = (meLon - cLon) / 1e6f * 111320.0f * cl / mpp, dyp = (meLat - cLat) / 1e6f * 110540.0f / mpp;
    if (cZoom != m.zoom || cW != W || dxp > 30 || dxp < -30 || dyp > 30 || dyp < -30) { cLat = meLat; cLon = meLon; cZoom = m.zoom; cW = W; }
    if (!mapSet) { cLat = meLat; cLon = meLon; mapSet = true; }
  }
  mapMpp = mpp;
  int32_t lat0 = cLat, lon0 = cLon;
  const int cx = W / 2, cy = (MAP_TOP + MAP_BOT) / 2 + 6;
  float coslat = __builtin_cosf(lat0 / 1e6f * 0.0174533f);
  auto proj = [&](int32_t la, int32_t lo, int& x, int& y) {
    x = cx + (int)((lo - lon0) / 1e6f * 111320.0f * coslat / mpp);
    y = cy - (int)((la - lat0) / 1e6f * 110540.0f / mpp);
  };
  // scale: a round distance near 70 px
  float want = 70 * mpp;   // meters
  float feet = want * 3.28084f;
  float stepM; char sl[16];
  if (feet < 2000) {
    static const int fs[] = {25, 50, 100, 200, 250, 500, 1000, 2000};
    int f = fs[0]; for (int v : fs) if (v <= feet) f = v;
    stepM = f / 3.28084f; sprintf(sl, "%d ft", f);
  } else {
    float mi = want / 1609.34f;
    static const float ms[] = {0.25f, 0.5f, 1, 2, 5, 10, 20};
    float v = ms[0]; for (float x : ms) if (x <= mi) v = x;
    stepM = v * 1609.34f;
    if (v < 1) sprintf(sl, "%s mi", v == 0.25f ? "1/4" : "1/2"); else sprintf(sl, "%d mi", (int)v);
  }
  int stepPx = (int)(stepM / mpp);
  // ---- static layer (grid, roads, heat map, track, repeaters, ping dots): drawn once, then cached
  static uint16_t* cache = nullptr;
  static uint32_t cacheKey = 0;
  static int32_t kLat = 0, kLon = 0; static float kMpp = 0; static int kW = 0;   // what the cached picture shows
  if (!cache) cache = (uint16_t*)bigAlloc(320 * 240 * 2);
  uint32_t key = 2166136261u;
  auto mixk = [&](uint32_t v) { key = (key ^ v) * 16777619u; };
  mixk(lat0); mixk(lon0); mixk(m.zoom); mixk(W); mixk(NP); mixk(m.pingHead); mixk(m.histDel); mixk(m.nTrack); mixk(m.trackHead);
  mixk(m.nPlaces); mixk(haveCenter); mixk(tileMode ? 1000 + tz : 0); mixk(lt); mixk(s_mapFull); mixk(s_mapBig); mixk(s.spreadIdx); mixk(s.joinIdx); mixk(m.driveOnly ? m.driveTs : 1);
  const int rows = MAP_END - MAP_TOP, rowStart = MAP_TOP * W;
  if (cache && key == cacheKey) {
    memcpy(g.buf + rowStart, cache, rows * W * 2);
    mapPreview = false;
  } else if (cache && cacheKey && kW == W && kMpp > 0 && fabsf(kMpp / mpp - 1) < 0.02f && panMs && (int32_t)(m.nowMs - panMs) < 150) {
    // finger moving: slide the picture we have, and draw the new part once it stops
    int sx = (int)((kLon - lon0) / 1e6f * 111320.0f * coslat / mpp), sy = (int)((lat0 - kLat) / 1e6f * 110540.0f / mpp);
    if (sx > -W && sx < W)
      for (int r = 0; r < rows; r++) {
        int from = r - sy; if (from < 0 || from >= rows) continue;
        memcpy(g.buf + rowStart + r * W + (sx > 0 ? sx : 0), cache + from * W + (sx < 0 ? -sx : 0), (W - abs(sx)) * 2);
      }
    mapPreview = true;
  } else {
  mapPreview = false;
  const int thSave = s_theme; mmSetTheme(MAP_THEME);        // the map itself (streets, coverage, pings) looks the same in every theme
  g.setClip(0, MAP_TOP, W, MAP_END - MAP_TOP);
  int nTiles = 0;
  if (tileMode && haveCenter) nTiles = drawTiles(lat0 / 1e6, lon0 / 1e6, tz, cx, cy);
  if (stepPx > 8 && !nTiles) {
    for (int x = cx % stepPx; x < W; x += stepPx) g.drawFastVLine(x, MAP_TOP, MAP_END - MAP_TOP, GRID);
    for (int y = MAP_TOP + (cy - MAP_TOP) % stepPx; y < MAP_END; y += stepPx) g.drawFastHLine(0, y, W, GRID);
  }
  if (haveCenter) {
    if (!nTiles) drawBaseMap(lat0 / 1e6f, lon0 / 1e6f, mpp, cx, cy);
    // coverage heat map: each ping is a soft Gaussian blob; overlapping blobs blend their colors.
    // Built on a quarter-size grid, then smoothly (bilinear) scaled up onto the map.
    {
      // blob = about 150 m across on the ground at every zoom (zooming out makes it smaller,
      // never bigger). Small blobs use a finer grid so they stay round.
      // spread: the phone app's "Coverage spread" (radius), here as a soft Gaussian
      float spreadM = MM_SPREAD_MI[s.spreadIdx < MM_N_SPREAD ? s.spreadIdx : 2] * 1609.34f;
      float sigPx = spreadM * 0.36f / mpp;          // fades out at about the spread distance
      const int SC = sigPx >= 30 ? 8 : sigPx >= 8 ? 4 : 2, GW = W / SC + 2, GH = (MAP_END - MAP_TOP) / SC + 2;
      // big scratch buffers live in PSRAM (internal RAM is tight)
      static float *wsum = nullptr, *vsum = nullptr; static uint16_t* gcol = nullptr; static uint8_t* galpha = nullptr;
      if (!wsum) {
        wsum = (float*)bigAlloc(164 * 164 * sizeof(float)); vsum = (float*)bigAlloc(164 * 164 * sizeof(float));
        gcol = (uint16_t*)bigAlloc(164 * 164 * 2); galpha = (uint8_t*)bigAlloc(164 * 164);
      }
      if (wsum && vsum && gcol && galpha) {
      for (int i = 0; i < GW * GH; i++) { wsum[i] = 0; vsum[i] = 0; }
      // blob size: about 150 m across the ground, never under 3 grid cells
      float sigma = sigPx / SC; if (sigma < 0.7f) sigma = 0.7f; if (sigma > 14) sigma = 14;
      int R = (int)(sigma * 2.5f) + 1;
      static float kern[1024];
      int kmax = R * R; if (kmax > 1023) kmax = 1023;
      for (int d2 = 0; d2 <= kmax; d2++) kern[d2] = __builtin_expf(-d2 / (2 * sigma * sigma));
      auto qOf = [&](const PP& p) {
        float snr = p.bestSnr4 / 4.0f, qv = 0;
        if (p.heard) { qv = (snr + 15) / 25; if (qv < 0) qv = 0; if (qv > 1) qv = 1; qv = 0.35f + qv * 0.65f; }
        return qv;
      };
      auto stamp = [&](float fx, float fy, float qv, float wt) {   // add one soft blob at map pixel (fx, fy)
        int gx = (int)(fx / SC), gy = (int)((fy - MAP_TOP) / SC);
        if (gx < -R || gy < -R || gx >= GW + R || gy >= GH + R) return;
        for (int dy = -R; dy <= R; dy++) {
          int yy = gy + dy; if (yy < 0 || yy >= GH) continue;
          for (int dx = -R; dx <= R; dx++) {
            int xx = gx + dx, d2 = dx * dx + dy * dy; if (xx < 0 || xx >= GW || d2 > kmax) continue;
            float w = kern[d2] * wt;
            wsum[yy * GW + xx] += w; vsum[yy * GW + xx] += w * qv;
          }
        }
      };
      // only pings near the screen (the SD history can hold years of them)
      const float spanLat = ((MAP_END - MAP_TOP) / 2 + R * SC + 4) * mpp / 110540.0f * 1e6f, spanLon = (W / 2 + R * SC + 4) * mpp / (111320.0f * coslat) * 1e6f;
      auto near = [&](const PP& p) { return fabsf((float)(p.lat - lat0)) < spanLat && fabsf((float)(p.lon - lon0)) < spanLon; };
      for (int i = 0; i < NP; i++) {
        PP p = P(i); if (p.del || !near(p)) continue;
        int x, y; proj(p.lat, p.lon, x, y);
        stamp(x, y, qOf(p), 1.0f);
      }
      // join back-to-back pings along the drive, so coverage reads as one band instead of beads
      float joinM = MM_JOIN_MI[s.joinIdx < MM_N_JOIN ? s.joinIdx : 3] * 1609.34f;
      if (joinM > 0)
        for (int i = 0; i + 1 < NP; i++) {
          PP a = P(i + 1), b = P(i);                          // a = older, b = the next one
          if (a.del || b.del || (!near(a) && !near(b))) continue;
          if (a.ts && b.ts && (b.ts < a.ts || b.ts - a.ts > 360)) continue;   // more than 6 minutes apart
          float dm = hypotf((b.lat - a.lat) / 1e6f * 110540.0f, (b.lon - a.lon) / 1e6f * 111320.0f * coslat);
          if (dm < 1 || dm > joinM) continue;
          int ax, ay, bx, by; proj(a.lat, a.lon, ax, ay); proj(b.lat, b.lon, bx, by);
          float len = hypotf((float)(bx - ax), (float)(by - ay)), stepPx2 = sigma * SC * 0.8f;
          int n = (int)(len / (stepPx2 > 1 ? stepPx2 : 1));
          if (n > 60) n = 60;
          float qa = qOf(a), qb = qOf(b);
          for (int k = 1; k < n; k++) { float t = k / (float)n; stamp(ax + (bx - ax) * t, ay + (by - ay) * t, qa + (qb - qa) * t, 0.7f); }
        }
      // color per grid point: red (not heard) -> yellow -> green (strong); alpha from density
      for (int i = 0; i < GW * GH; i++) {
        float w = wsum[i];
        if (w < 0.02f) { galpha[i] = 0; gcol[i] = 0; continue; }
        float qv = vsum[i] / w;
        int r, gg, bb;
        if (qv < 0.5f) { float t = qv / 0.5f; r = 255; gg = 60 + (int)(150 * t); bb = 70 - (int)(10 * t); }
        else { float t = (qv - 0.5f) / 0.5f; r = 255 - (int)(195 * t); gg = 210 + (int)(20 * t); bb = 60 + (int)(70 * t); }
        gcol[i] = RGB(r, gg, bb);
        float a = 1 - __builtin_expf(-w * 1.8f);   // soft edge, solid where pings overlap
        galpha[i] = (uint8_t)(a * 175);
      }
      // bilinear upscale: blend every map pixel
      for (int y = MAP_TOP; y < MAP_END; y++) {
        float fy = (y - MAP_TOP) / (float)SC; int y0 = (int)fy; float ty = fy - y0;
        if (y0 + 1 >= GH) continue;
        for (int x = 0; x < W; x++) {
          float fx = x / (float)SC; int x0 = (int)fx; float tx = fx - x0;
          if (x0 + 1 >= GW) continue;
          int i00 = y0 * GW + x0, i10 = i00 + 1, i01 = i00 + GW, i11 = i01 + 1;
          int a00 = galpha[i00], a10 = galpha[i10], a01 = galpha[i01], a11 = galpha[i11];
          if (!(a00 | a10 | a01 | a11)) continue;
          float a = (a00 * (1 - tx) + a10 * tx) * (1 - ty) + (a01 * (1 - tx) + a11 * tx) * ty;
          if (a < 2) continue;
          // blend the colors weighted by their alpha so empty cells don't darken the edge
          float wr = 0, wg = 0, wb = 0, ws = 0;
          const int ids[4] = {i00, i10, i01, i11};
          const float f[4] = {(1 - tx) * (1 - ty) * a00, tx * (1 - ty) * a10, (1 - tx) * ty * a01, tx * ty * a11};
          for (int k = 0; k < 4; k++) {
            if (f[k] <= 0) continue;
            uint16_t c = gcol[ids[k]];
            wr += f[k] * ((c >> 11) & 31); wg += f[k] * ((c >> 5) & 63); wb += f[k] * (c & 31); ws += f[k];
          }
          uint16_t c = (uint16_t)(((int)(wr / ws) << 11) | ((int)(wg / ws) << 5) | (int)(wb / ws));
          g.blendPixel(x, y, c, (uint8_t)a);
        }
      }
      }
    }
    // track
    for (int i = 0; i < m.nTrack; i++) {
      int k = (m.trackHead - 1 - i + MM_MAX_TRACK) % MM_MAX_TRACK, x, y;
      proj(m.track[k][0], m.track[k][1], x, y);
      g.fillRect(x, y, 2, 2, RGB(70, 110, 140));
    }
    // repeaters with a location: full size up close (about 2 miles across the screen), smaller as you zoom
    // out, then just a dot; names only where they don't land on top of each other
    const int pinSz = mpp <= 12 ? 2 : mpp <= 40 ? 1 : 0;
    int16_t lab[24][4]; int nLab = 0;
    for (int i = 0; i < m.nPlaces; i++) {
      int x, y; proj(m.places[i].lat, m.places[i].lon, x, y);
      if (x < -20 || x > W + 20 || y < MAP_TOP - 20 || y > MAP_END + 20) continue;
      uint16_t c = m.places[i].type == 3 ? ORANGE : PURPLE;
      if (pinSz == 2) g.fillTriangle(x, y - 6, x - 5, y + 4, x + 5, y + 4, c);
      else if (pinSz == 1) g.fillTriangle(x, y - 4, x - 3, y + 3, x + 3, y + 3, c);
      else { g.fillCircle(x, y, 2, c); continue; }
      const AAFont* lf = pinSz == 2 ? SMALL : F11;
      int lw = textW(m.places[i].name, lf); if (lw > 90) lw = 90;
      int lx = x + (pinSz == 2 ? 7 : 5), ly = y + (pinSz == 2 ? 4 : 3), lh = pinSz == 2 ? 14 : 12;
      bool clash = false;
      for (int k = 0; k < nLab && !clash; k++) clash = lx < lab[k][2] && lx + lw > lab[k][0] && ly - lh / 2 < lab[k][3] && ly + lh / 2 > lab[k][1];
      if (clash) continue;
      if (nLab < 24) { lab[nLab][0] = lx; lab[nLab][1] = ly - lh / 2; lab[nLab][2] = lx + lw; lab[nLab][3] = ly + lh / 2; nLab++; }
      if (lt) {   // light map: dark name with a white outline, so it reads on pale streets
        for (int o = 0; o < 4; o++) textFit(lx + (o == 0) - (o == 1), ly + (o == 2) - (o == 3), 90, m.places[i].name, RGB(255, 255, 255), lf);
        textFit(lx, ly, 90, m.places[i].name, m.places[i].type == 3 ? RGB(150, 64, 0) : RGB(84, 36, 140), lf);
      } else textFit(lx, ly, 90, m.places[i].name, MMFrameBuffer::mix(c, TXT, 120), lf);
    }
    // pings, oldest first so new ones sit on top
    for (int i = NP - 1; i >= 0; i--) {
      PP p = P(i); if (p.del) continue;
      int x, y; proj(p.lat, p.lon, x, y);
      if (x < -6 || x > W + 6 || y < MAP_TOP - 6 || y > MAP_END + 6) continue;
      uint16_t c = snrColor(p.bestSnr4, p.heard);
      g.fillCircle(x, y, 2, MMFrameBuffer::mix(c, TXT, 80));
    }
  }
  if (nTiles) {   // OpenStreetMap data: credit it where it's shown
    const char* at = "(c) OpenStreetMap";
    int aw = textW(at, SMALL) + 6;
    g.blendRect(W - aw, MAP_BOT - 13, aw, 13, BG, 150);
    text(W - aw + 3, MAP_BOT - 3, at, DIM, SMALL);
  }
  g.noClip();
  mmSetTheme(thSave);
  if (cache) { memcpy(cache, g.buf + rowStart, rows * W * 2); cacheKey = key; kLat = lat0; kLon = lon0; kMpp = mpp; kW = W; }
  }
  // ---- live layer: me (at my real spot, not the cached center) and the ping pulse
  if (haveCenter && m.gpsFix) {
    const int thSave = s_theme; mmSetTheme(MAP_THEME);      // "me" dot: same in every theme
    g.setClip(0, MAP_TOP, W, MAP_END - MAP_TOP);
    int mx, my; proj(meLat, meLon, mx, my);
    if (m.pinging) {
      int r = 8 + (int)((m.nowMs - m.pingStartMs) / 60 % 30);
      g.drawCircle(mx, my, r, ACC); g.drawCircle(mx, my, r + 1, MMFrameBuffer::mix(ACC, MAPBG, 120));
    }
    // which way we're going: worked out from GPS movement (no compass on board), so only while moving
    static int32_t hLa = 0, hLo = 0; static float hDeg = 0; static uint32_t hMs = 0;
    if (m.gpsFix && (m.lat || m.lon)) {
      if (!hLa && !hLo) { hLa = m.lat; hLo = m.lon; }
      float cl = cosf(m.lat / 1e6f * 0.0174533f), dx = (m.lon - hLo) / 1e6f * 111320.0f * cl, dy = (m.lat - hLa) / 1e6f * 110540.0f;
      if (dx * dx + dy * dy > 12.0f * 12.0f) { hDeg = atan2f(dx, dy); hLa = m.lat; hLo = m.lon; hMs = m.nowMs; }   // moved 12 m: new heading
    }
    const bool moving = hMs && m.nowMs - hMs < 30000;
    if (moving) {   // an arrow pointing the way we're heading (the map is north-up)
      const float sn = sinf(hDeg), cs = cosf(hDeg);
      auto P = [&](float fx, float fy, int& ox, int& oy) { ox = mx + (int)lroundf(fx * cs + fy * sn); oy = my + (int)lroundf(fx * sn - fy * cs); };
      int ax, ay, bx, by, cx2, cy2, dx2, dy2;
      P(0, 11, ax, ay); P(-8, -7, bx, by); P(0, -3, cx2, cy2); P(8, -7, dx2, dy2);
      g.fillTriangle(ax, ay, bx, by, cx2, cy2, TXT); g.fillTriangle(ax, ay, cx2, cy2, dx2, dy2, TXT);
      P(0, 8, ax, ay); P(-5, -4, bx, by); P(0, -1, cx2, cy2); P(5, -4, dx2, dy2);
      g.fillTriangle(ax, ay, bx, by, cx2, cy2, RGB(30, 140, 255)); g.fillTriangle(ax, ay, cx2, cy2, dx2, dy2, RGB(30, 140, 255));
    } else { g.fillCircle(mx, my, 7, TXT); g.fillCircle(mx, my, 5, RGB(30, 140, 255)); }
    g.noClip();
    mmSetTheme(thSave);
  }
  // people: shared locations and tracked contacts (their trail, a pin, name and how long ago)
  if (haveCenter && m.nWhere) {
    const int thSave = s_theme; mmSetTheme(MAP_THEME);
    g.setClip(0, MAP_TOP, W, MAP_END - MAP_TOP);
    for (int i = 0; i < m.nWhere; i++) {
      const MMWhere& w = m.where[i]; if (!w.ms) continue;
      const uint16_t c = mmHue(w.name);
      int px = 0, py = 0, qx, qy;
      for (int k = 0; k < w.nTrail; k++) {          // oldest to newest
        int j = (w.trailHead - w.nTrail + k + MM_TRAIL) % MM_TRAIL;
        proj(w.trail[j][0], w.trail[j][1], qx, qy);
        if (k) g.drawLine(px, py, qx, qy, MMFrameBuffer::mix(c, MAPBG, 110));
        g.fillCircle(qx, qy, 1, c); px = qx; py = qy;
      }
      int x, y; proj(w.lat, w.lon, x, y);
      if (x < -40 || x > W + 40 || y < MAP_TOP - 30 || y > MAP_END + 30) continue;
      g.fillCircle(x, y - 9, 6, c); g.fillTriangle(x - 5, y - 6, x + 5, y - 6, x, y, c); g.fillCircle(x, y - 9, 2, MAPBG);
      char lb[40], ag[16]; ago(w.ms, ag); snprintf(lb, sizeof(lb), "%s %s", w.name, ag);
      textFit(x + 8, y - 6, 120, lb, MMFrameBuffer::mix(c, TXT, 100), SMALL);
    }
    g.noClip();
    mmSetTheme(thSave);
  }
  if (!haveCenter) {
    textCenter(W / 2, cy - 4, "Waiting for a GPS fix", DIM, B9);
    textCenter(W / 2, cy + 14, "Go outside with a clear view of the sky", DIM, SMALL);
  }

  if (s_mapFull) return;
  // ---- controls over the map (these follow the theme) ----
  char b[48];
  const int mh = MAP_BOT - MAP_TOP;
  int gpsRight = 5;   // where the GPS pill ends: the ping result sits right after it
  {   // GPS pill: tap to turn GPS on/off
    uint16_t gc; const char* gt;
    if (!m.gpsAvail) { gt = "No GPS"; gc = RED; }
    else if (!m.gpsOn) { gt = "GPS off - tap"; gc = ORANGE; }
    else if (!m.gpsFix) { sprintf(b, "GPS searching %d", m.sats); gt = b; gc = YEL; }
    else { sprintf(b, "GPS %d sats", m.sats); gt = b; gc = GREEN; }
    int gw = textW(gt, F11B) + 21;   // small pill, so it covers less map
    rect(5, MAP_TOP + 5, gw, 17, CARD, LINE, 8);
    g.fillCircle(12, MAP_TOP + 13, 2, gc);
    txt(18, MAP_TOP + 13, gt, F11B, gc, 0);
    hit(H_GPS, 0, 5, MAP_TOP + 2, gw, 23);
    gpsRight = 5 + gw;
    if (!tileMode && m.mapNote[0]) {
      int nw = textW(m.mapNote, F11) + 14;
      rect(5, MAP_TOP + 25, nw, 17, CARD, LINE, 8);
      txt(12, MAP_TOP + 33, m.mapNote, F11, ORANGE, 0);
    }
  }
  {   // side buttons: zoom in, zoom out, center on me (lit while following), light/dark map, map settings
    const int xx = W - 29;
    iconBtn(H_ZOOMIN, 0, xx, MAP_TOP + 4, "plus");
    iconBtn(H_ZOOMOUT, 0, xx, MAP_TOP + 32, "minus");
    iconBtn(H_CENTER, 0, xx, MAP_TOP + 60, "center", 24, 24, mapFollow);
    iconBtn(H_LIGHT, 0, xx, MAP_TOP + 88, s.mapLight ? "moon" : "sun");
    iconBtn(H_MAPSET, 0, xx, MAP_TOP + 116, "settings");
  }
  // big map on/off: bottom-left corner of the map
  if (!pingSel && !personSel) iconBtn(H_MAPBIG, 0, 5, MAP_BOT - 29, s_mapBig ? "shrink" : "expand", 24, 24, s_mapBig);
  // scale bar, in the map's own light/dark color
  if (stepPx > 8) {
    uint16_t sc = lt ? RGB(20, 28, 40) : RGB(240, 250, 246);
    int sy = MAP_TOP + mh - 8, sx = 36;   // right of the big-map button
    if (s_mapBig && PORTRAIT) { sy -= 30; sx = 6; }   // narrow big map: above the button, clear of Ping / Auto
    g.fillRect(sx, sy - 1, stepPx, 2, sc); g.fillRect(sx, sy - 5, 2, 5, sc); g.fillRect(sx + stepPx - 2, sy - 5, 2, 5, sc);
    txt(sx + stepPx + 6, sy - 1, sl, F11, sc, 0);
  }
  // last ping result
  if (!pingSel && (m.pinging || m.lastResult[0])) {
    char r[64];
    if (m.pinging) snprintf(r, sizeof(r), "Listening... %d heard", m.liveHeard);
    else snprintf(r, sizeof(r), "%s", m.lastResult);
    // up top, next to the GPS pill, out of the map's way
    int rx = gpsRight + 4, ry = MAP_TOP + 5, room = W - 34 - rx;
    const AAFont* f = F11B;   // small banner, same size as the GPS pill
    if (textW(r, f) + 14 > room) { rx = 5; ry = MAP_TOP + 25; room = W - 39; }   // narrow screen: just under the GPS pill
    int rw = textW(r, f) + 14; if (rw > room) rw = room;
    rect(rx, ry, rw, 17, CARD, LINE, 8);
    txt(rx + rw / 2, ry + 8, r, f, m.pinging ? ACC : (strncmp(r, "Heard", 5) ? ORANGE : GREEN), 1, rw - 8);
  }
  // tapped ping: ring on the map, then a card with the details and Delete
  if (pingSel && haveCenter) {
    int px, py; proj(selLat, selLon, px, py);
    g.setClip(0, MAP_TOP, W, mh);
    g.drawCircle(px, py, 7, ACC); g.drawCircle(px, py, 8, ACC);
    g.noClip();
    const int bx = 5, bw = W - 39, bh = 52, by = MAP_TOP + mh - bh - 4 - (s_mapBig ? 30 : 0);
    rect(bx, by, bw, bh, CARD, LINE, 7);
    char pb[48];
    if (selHeard) snprintf(pb, sizeof(pb), "Heard by %d, best %+.1f dB", selHeard, selSnr4 / 4.0f); else strcpy(pb, "Not heard");
    icon("signal", bx + 7, by + 3, selHeard ? GREEN : ORANGE);
    txt(bx + 27, by + 11, pb, F12B, TXT, 0, bw - 34);
    if (selTs && m.clockOk && m.nowEpoch > selTs) {
      uint32_t ag = m.nowEpoch - selTs;
      if (ag < 3600) snprintf(pb, sizeof(pb), "%um ago", (unsigned)(ag / 60)); else if (ag < 172800) snprintf(pb, sizeof(pb), "%uh ago", (unsigned)(ag / 3600)); else snprintf(pb, sizeof(pb), "%u days ago", (unsigned)(ag / 86400));
    } else strcpy(pb, "time unknown");
    txt(bx + 7, by + 35, pb, F11, DIM, 0);
    btn(H_DELPING, 0, bx + bw - 66, by + 25, 61, 24, "Delete", false, "trash", F11B, RED);
    hit(H_CARD, 0, bx, by, bw - 70, bh, false);       // taps on the card itself do nothing
  }
  if (personSel) {   // a person's pin: who, how old, then Info or Delete
    const MMWhere* w = m.findWhere(personKey);
    if (!w || !w->ms) personSel = false;
    else {
      const int bx = 5, bw = W - 39, bh = 52, by = MAP_TOP + mh - bh - 4 - (s_mapBig ? 30 : 0);
      rect(bx, by, bw, bh, CARD, mmHue(w->name), 7);
      char ag[16], pb[56]; ago(w->ms, ag);
      txt(bx + 8, by + 11, w->name, F14B, TXT, 0, bw - 16);
      snprintf(pb, sizeof(pb), "%s %s%s", w->src == 2 ? "Answered" : "Sent", ag, w->trackMin ? " - tracked" : "");
      txt(bx + 8, by + 35, pb, F11, DIM, 0, bw - 140);
      btn(H_WHEREINFO, 0, bx + bw - 132, by + 25, 60, 24, "Info", false, nullptr, F11B);
      btn(H_WHEREDEL, 0, bx + bw - 66, by + 25, 61, 24, "Delete", false, "trash", F11B, RED);
      hit(H_CARD, 0, bx, by, bw - 136, bh, false);
    }
  }

  if (s_mapBig) {   // big map: just Ping and Auto, floating bottom-right
    const int fy = VH - 30, fx = W - 119;
    if (m.pinging) {
      int left = (int)((m.pingWindowMs - (m.nowMs - m.pingStartMs) + 999) / 1000); if (left < 0) left = 0;
      sprintf(b, "%ds", left); rect(fx, fy, 55, 25, SECOND, ACC, 6); txt(fx + 27, fy + 12, b, F14B, ACC, 1); hit(H_PING, 0, fx, fy, 55, 25);
    } else btn(H_PING, 0, fx, fy, 55, 25, "Ping", m.gpsFix, nullptr, F14B, m.gpsFix ? -1 : DIM);
    btn(H_AUTO, 0, fx + 59, fy, 55, 25, "Auto", m.autoPing, nullptr, F14B);
    return;
  }
  // action row: Ping, Auto, counts
  const int by = TABY - 31;
  rect(0, by, W, 31, CARD, -1, 0);
  g.drawFastHLine(0, by, W, LINE);
  if (m.pinging) {
    int left = (int)((m.pingWindowMs - (m.nowMs - m.pingStartMs) + 999) / 1000);
    if (left < 0) left = 0;
    sprintf(b, "%ds", left);
    rect(5, by + 3, 55, 25, SECOND, LINE, 6); txt(32, by + 15, b, F14B, ACC, 1);
    hit(H_PING, 0, 5, by + 3, 55, 25);
  } else btn(H_PING, 0, 5, by + 3, 55, 25, "Ping", m.gpsFix, nullptr, F14B, m.gpsFix ? -1 : DIM);
  btn(H_AUTO, 0, 64, by + 3, 55, 25, "Auto", m.autoPing, nullptr, F14B);
  int ok = 0, np = m.hist && m.nHist ? m.nHist - m.histDel : m.nPings;
  if (m.hist && m.nHist) ok = m.histHeard;
  else for (int i = 0; i < m.nPings; i++) if (m.ping(i).heard) ok++;
  // ping target: any repeater, or the one whose coverage you're mapping
  const int tw = PORTRAIT ? 30 : 118, tx = W - 5 - tw;
  const char* tn = m.hasTarget() ? (m.targetName[0] ? m.targetName : "Repeater") : (PORTRAIT ? "Any" : "Any repeater");
  rect(tx, by + 3, tw, 25, m.hasTarget() ? SECOND : CARD, m.hasTarget() ? ACC : LINE, 6);
  icon("target", PORTRAIT ? tx + 7 : tx + 5, by + 7, m.hasTarget() ? ACC : DIM);
  if (!PORTRAIT) {
    const uint16_t tc = m.hasTarget() ? ACC : TXT;
    if (textW(tn, F12B) <= tw - 29) txt(tx + 25, by + 15, tn, F12B, tc, 0, tw - 29);
    else { char ln[2][64]; int nl = wrap(tn, tw - 29, F11B, ln, 2); for (int k = 0; k < nl; k++) txt(tx + 25, by + (nl > 1 ? 10 + k * 11 : 15), ln[k], F11B, tc, 0, tw - 29); }   // long name: two lines
  }
  hit(H_TARGET, 0, tx, by + 3, tw, 25);
  if (m.driveOnly) {   // count just this drive
    np = ok = 0;
    const int NH = m.hist && m.nHist ? m.nHist : m.nPings;
    for (int i = 0; i < NH; i++) {
      uint32_t ts; uint8_t hd; bool del;
      if (m.hist && m.nHist) { const MMHist& h = m.hist[i]; ts = h.ts; hd = h.heard; del = h.flags & 1; } else { MMPing& q = m.ping(i); ts = q.ts; hd = q.heard; del = false; }
      if (del || (ts && ts < m.driveTs)) continue;
      np++; if (hd) ok++;
    }
  }
  // tap the counts: all pings, or just this drive
  rect(122, by + 2, tx - 126, 27, m.driveOnly ? SECOND : CARD, m.driveOnly ? ACC : LINE, 6);   // tap: all pings / this drive
  sprintf(b, m.driveOnly ? "Drive: %d" : "All: %d", np); txt(126, by + 9, b, F12B, m.driveOnly ? ACC : TXT, 0, tx - 129);
  sprintf(b, "%d heard", ok); txt(126, by + 23, b, F12B, ok ? GREEN : DIM, 0, tx - 129);
  hit(H_DRIVE, 0, 122, by + 2, tx - 126, 27);
}

// Built-in roads, lake shores, state lines and towns (map_data.cpp)
void MMView::drawBaseMap(float lat0, float lon0, float mpp, int cx, int cy) {
  float coslat = __builtin_cosf(lat0 * 0.0174533f);
  float kx = MM_MAP_Q * 111320.0f * coslat / mpp, ky = MM_MAP_Q * 110540.0f / mpp;
  float xc = (lon0 - MM_MAP_LON0) / MM_MAP_Q, yc = (lat0 - MM_MAP_LAT0) / MM_MAP_Q;
  float hw = (W / 2 + 4) / kx, hh = ((MAP_END - MAP_TOP) + 8) / ky;
  int vx0 = (int)(xc - hw), vx1 = (int)(xc + hw), vy0 = (int)(yc - hh), vy1 = (int)(yc + hh);
  if (vx1 < 0 || vy1 < 0 || vx0 > 65535 || vy0 > 65535) return;    // outside the built-in area
  static const uint16_t colD[6] = {RGB(240, 150, 70), RGB(220, 200, 110), RGB(140, 150, 175), RGB(70, 85, 105), RGB(60, 150, 255), RGB(150, 110, 210)};
  static const uint16_t colL[6] = {RGB(232, 136, 56), RGB(222, 180, 80), RGB(170, 172, 180), RGB(196, 198, 202), RGB(110, 165, 225), RGB(150, 110, 200)};
  const uint16_t* col = s.mapLight ? colL : colD;
  int maxCls = mpp >= 100 ? 2 : mpp >= 40 ? 2 : 3;
  for (int pass = 0; pass < 2; pass++)      // minor first, then major on top
  for (int i = 0; i < MM_MAP_NLINES; i++) {
    const MMMapLine& L = MM_MAP_LINES[i];
    int c = L.cls;
    if (c <= 3 && c > maxCls) continue;
    bool major = c == 0 || c == 1 || c == 4;
    if ((pass == 0) == major) continue;
    if (L.x1 < vx0 || L.x0 > vx1 || L.y1 < vy0 || L.y0 > vy1) continue;
    const uint16_t* p = &MM_MAP_PTS[L.off * 2];
    int px = cx + (int)((p[0] - xc) * kx), py = cy - (int)((p[1] - yc) * ky);
    for (int k = 1; k < L.n; k++) {
      int x = cx + (int)((p[k * 2] - xc) * kx), y = cy - (int)((p[k * 2 + 1] - yc) * ky);
      if (c == 5 && (k & 1)) { px = x; py = y; continue; }         // dashed state line
      g.drawLine(px, py, x, y, col[c]);
      if (c == 0 || c == 4) g.drawLine(px + 1, py, x + 1, y, col[c]);   // 2 px wide
      px = x; py = y;
    }
  }
  // towns: fewer when zoomed out
  uint32_t minPop = mpp >= 250 ? 200000 : mpp >= 100 ? 50000 : mpp >= 40 ? 8000 : 0;
  for (int i = 0; i < MM_MAP_NPLACES; i++) {
    const MMMapPlace& P = MM_MAP_PLACES[i];
    if (P.pop < minPop) continue;
    int x = cx + (int)((P.x - xc) * kx), y = cy - (int)((P.y - yc) * ky);
    if (x < -40 || x > W + 40 || y < MAP_TOP || y > MAP_END) continue;
    g.fillCircle(x, y, 2, RGB(230, 230, 240));
    text(x + 4, y + 3, P.name, RGB(210, 215, 235), SMALL);
  }
}

// ---------- new chat ----------
void MMView::drawNewChat() {
  title("New chat", 26);
  const int x = 5, cw = W - 10; int y = 54;
  const char* t[3] = {"Join a hashtag channel", "Message a contact", "Add the Public channel"};
  const char* d[3] = {"Like #test or #wardriving", "Pick from your contacts", m.hasPublic ? "Already on this radio" : "The channel everyone shares"};
  const char* ic[3] = {"plus", "chat", "advert"};
  for (int i = 0; i < 3; i++) {
    bool off = i == 2 && m.hasPublic;
    rect(x, y, cw, 39, CARD, LINE, 6);
    icon(ic[i], x + 9, y + 11, off ? DIM : ACC);
    txt(x + 34, y + 12, t[i], F16B, off ? DIM : TXT, 0, cw - 40);
    txt(x + 34, y + 28, d[i], F11, DIM, 0, cw - 40);
    if (!off) hit(H_ROW, i, x, y, cw, 39);
    y += 43;
  }
}
void MMView::drawContacts() {
  title("Message a contact", 26);
  const int x = 5, cw = W - 10, y0 = 54, rh = 36;
  static int* idx = nullptr; if (!idx) idx = (int*)bigAlloc(sizeof(int) * MM_MAX_CONTACTS);   // PSRAM: too big for the screen task's stack
  if (!idx) return;
  int n = 0;
  for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 1 || m.contacts[i].type == 3) idx[n++] = i;
  int sc = listBegin(SCR_CONTACTS, y0, TABY - 2, n * rh);
  for (int k = 0; k < n; k++) {
    MMContact& c = m.contacts[idx[k]];
    int yy = y0 + k * rh - sc;
    if (yy + rh < y0 || yy > TABY) continue;
    rect(x, yy, cw, 32, CARD, LINE, 6);
    avatar(x + 5, yy + 3, 26, c.name, false);
    txt(x + 38, yy + 16, c.name, F16B, TXT, 0, cw - 46);
    hit(H_ROW, k, x, yy, cw, 32);
  }
  g.noClip();
  if (!n) { txt(W / 2, y0 + 40, "No contacts yet", F16B, DIM, 1); txt(W / 2, y0 + 58, "Add one from the Nodes tab", F11, DIM, 1); }
}

// ---------- repeater admin ----------
int MMView::repContacts(int* idx) {
  int n = 0;
  for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 2 && m.isPinned(m.contacts[i].key)) idx[n++] = i;
  for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 2 && !m.isPinned(m.contacts[i].key)) idx[n++] = i;
  return n;
}
static const char* REP_CMD[7][2] = {{"Flood adv", "advert"}, {"Near adv", "advert.zerohop"}, {"Sync clock", "clock sync"},
  {"Clock", "clock"}, {"Radio", "get radio"}, {"TX power", "get tx"}, {"Version", "ver"}};

void MMView::drawRepeater() {
  MMRep& r = m.rep;
  rect(0, 24, W, 25, CARD, -1, 0);
  icon("left", 5, 28, ACC); hit(H_BACK, 0, 0, 24, 24, 25);
  txt(27, 36, r.name, F16B, TXT, 0, W - 54);
  bool pin = m.isPinned(r.key);
  icon(pin ? "star" : "staro", W - 21, 29, pin ? YEL : DIM); hit(H_PIN, 0, W - 26, 24, 26, 25);
  const int x = 5, cw = W - 10;
  char b[64];
  if (r.state != 2) {   // log in
    int y = 56;
    txt(W / 2, y + 10, r.state == 1 ? "Logging in..." : "Log in to manage it", F16B, r.state == 1 ? ACC : TXT, 1);
    y += 24;
    char stars[40]; int k = 0; for (; k < kbLen && k < 38; k++) stars[k] = '*'; stars[k] = 0;
    input(H_PASS, x, y, cw, 28, kbPass ? stars : "", hwNav ? "Type the password" : "Password (tap to type)", nullptr, false, hwNav && r.state != 1);
    y += 34;
    int bw = (cw - 4) / 2;
    btn(H_LOGIN, 0, x, y, bw, 28, "Log in", r.state != 1, nullptr, F14B, r.state == 1 ? DIM : -1);
    btn(H_GUEST, 0, x + bw + 4, y, cw - bw - 4, 28, "As guest", false, nullptr, F14B);
    y += 36;
    if (r.msg[0]) { txt(x + 2, y + 6, r.msg, F11, r.state == 3 ? ORANGE : DIM, 0, cw - 4); y += 16; }
    txt(x + 2, y + 6, "Guest works on most repeaters (read only).", F11, DIM, 0, cw - 4);
    return;
  }
  static const char* const TABS[3] = {"Status", "Neighbors", "Console"};
  segmented(51, TABS, 3, r.tab, H_SEG);
  int y = 80;
  if (r.tab == 0) {
    if (!r.haveStatus) { txt(W / 2, y + 40, r.busy ? "Asking..." : "Tap Status to refresh", F16B, DIM, 1); return; }
    char v[24]; uint32_t up = r.upSecs;
    auto pct = [&](uint32_t secs) { return up ? secs * 100.0f / up : 0.0f; };
    auto two = [&](uint32_t p, uint32_t q, char* o) {
      auto sh = [](uint32_t n, char* s) { if (n >= 1000000) sprintf(s, "%.1fM", n / 1e6f); else if (n > 9999) sprintf(s, "%uk", (unsigned)(n / 1000)); else sprintf(s, "%u", (unsigned)n); };
      char s1[12], s2[12]; sh(p, s1); sh(q, s2); sprintf(o, "%s / %s", s1, s2);
    };
    char vals[12][24]; const char* labs[12] = {"Battery", "Uptime", "Noise floor", "Heard / sent", "Last signal", "Flood", "Last SNR", "Direct", "Airtime sent", "Duplicates", "Airtime heard", "Queue / bad"};
    uint16_t cols[12]; for (int i = 0; i < 12; i++) cols[i] = TXT;
    sprintf(vals[0], "%.2f V", r.battMv / 1000.0f);
    if (up >= 86400) sprintf(vals[1], "%ud %uh", (unsigned)(up / 86400), (unsigned)(up % 86400 / 3600)); else sprintf(vals[1], "%uh %um", (unsigned)(up / 3600), (unsigned)(up % 3600 / 60));
    sprintf(vals[2], "%d dBm", r.noise); cols[2] = r.noise <= -105 ? GREEN : r.noise <= -95 ? YEL : RED;
    two(r.recv, r.sent, vals[3]);
    sprintf(vals[4], "%d dBm", r.lastRssi);
    two(r.sentFlood, r.recvFlood, vals[5]);
    sprintf(vals[6], "%+.1f dB", r.lastSnr4 / 4.0f); cols[6] = GREEN;
    two(r.sentDirect, r.recvDirect, vals[7]);
    sprintf(vals[8], "%.1f%%", pct(r.airSecs));
    sprintf(vals[9], "%u", (unsigned)(r.dupFlood + r.dupDirect));
    if (r.haveRx) sprintf(vals[10], "%.1f%%", pct(r.rxAirSecs)); else strcpy(vals[10], "-");
    if (r.haveRx) two(r.queue, r.badPkts, vals[11]); else sprintf(vals[11], "%u / -", (unsigned)r.queue);
    (void)v;
    const int gap = 4, colw = (cw - gap) / 2, rh = PORTRAIT ? 32 : 19;
    for (int i = 0; i < 6; i++) {
      int yy = y + i * (rh + 2);
      for (int j = 0; j < 2; j++) {
        int xx = x + j * (colw + gap), k = i * 2 + j;
        rect(xx, yy, colw, rh, CARD, LINE, 4);
        if (PORTRAIT) { txt(xx + 6, yy + 8, labs[k], F11, DIM, 0, colw - 10); txt(xx + 6, yy + 23, vals[k], F14B, cols[k], 0, colw - 10); }
        else { txt(xx + 5, yy + rh / 2, labs[k], F11, DIM, 0, colw - 63); txt(xx + colw - 5, yy + rh / 2, vals[k], F11B, cols[k], 2); }
      }
    }
  } else if (r.tab == 1) {
    rect(x, y, cw, 25, SECOND, LINE, 5);
    int snrx = x + cw - (PORTRAIT ? 83 : 108), agex = x + cw - 8;
    txt(x + 7, y + 12, "Name", F12B, TXT, 0); txt(snrx, y + 12, "SNR", F12B, TXT, 0); txt(agex, y + 12, "Age", F12B, TXT, 2);
    const int by = TABY - 29, rh = PORTRAIT ? 36 : 22;
    int yy = y + 25;
    if (!r.haveNeigh) txt(W / 2, yy + 24, r.busy ? "Asking..." : "Tap Refresh", F14B, DIM, 1);
    // where the repeater is, to say how far each neighbor is from it
    int32_t rla = 0, rlo = 0;
    for (int i = 0; i < m.nNodes && !rla; i++) if (!memcmp(m.nodes[i].key, r.key, 6)) { rla = m.nodes[i].lat; rlo = m.nodes[i].lon; }
    for (int i = 0; i < m.nContacts && !rla; i++) if (!memcmp(m.contacts[i].key, r.key, 6)) { rla = m.contacts[i].lat; rlo = m.contacts[i].lon; }
    const int listTop = yy, listBot = by - (r.msg[0] ? 16 : 2);
    const int nrh = PORTRAIT ? 36 : 30;
    int sc = r.haveNeigh ? listBegin(SCR_REPEATER, listTop, listBot, r.nNeigh * nrh) : 0;
    yy = listTop - sc;
    for (int i = 0; i < r.nNeigh; i++, yy += nrh) {
      if (yy + nrh < listTop || yy > listBot) continue;
      MMRepNeigh& n = r.neigh[i];
      char nm[32], dist[24] = "";
      const char* known = nullptr; int32_t la = 0, lo = 0;
      for (int k = 0; k < m.nContacts && !known; k++) if (!memcmp(m.contacts[k].key, n.key, 3) && m.contacts[k].name[0]) { known = m.contacts[k].name; la = m.contacts[k].lat; lo = m.contacts[k].lon; }
      for (int k = 0; k < m.nNodes; k++) if (!memcmp(m.nodes[k].key, n.key, 3)) { if (!known && m.nodes[k].name[0]) known = m.nodes[k].name; if (!la && !lo) { la = m.nodes[k].lat; lo = m.nodes[k].lon; } }
      if (n.name[0]) snprintf(nm, sizeof(nm), "%s", n.name); else if (known) snprintf(nm, sizeof(nm), "%s", known); else sprintf(nm, "%02X%02X%02X", n.key[0], n.key[1], n.key[2]);
      if ((la || lo) && (rla || rlo)) {
        float cl = cosf(rla / 1e6f * 0.0174533f), dx = (lo - rlo) / 1e6f * 111320.0f * cl, dy = (la - rla) / 1e6f * 110540.0f;
        float mi = sqrtf(dx * dx + dy * dy) / 1609.34f;
        snprintf(dist, sizeof(dist), mi < 10 ? "%.1f mi away" : "%.0f mi away", mi);
      }
      const int rh = nrh;
      rect(x, yy, cw, rh, CARD, LINE, 0);
      txt(x + 7, yy + (dist[0] ? rh / 2 - 6 : rh / 2), nm, F12, TXT, 0, snrx - x - 10);
      if (dist[0]) txt(x + 7, yy + rh / 2 + 7, dist, F11, DIM, 0, snrx - x - 10);
      float s = n.snr4 / 4.0f; sprintf(b, "%+.1f dB", s); txt(snrx, yy + rh / 2, b, F11B, snrCol(s), 0);
      uint32_t s2 = n.secsAgo;
      if (s2 > 400 * 86400) strcpy(b, "long ago"); else if (s2 < 60) sprintf(b, "%us", (unsigned)s2); else if (s2 < 3600) sprintf(b, "%um", (unsigned)(s2 / 60));
      else if (s2 < 86400) sprintf(b, "%uh", (unsigned)(s2 / 3600)); else sprintf(b, "%ud", (unsigned)(s2 / 86400));
      txt(agex, yy + rh / 2, b, F11, DIM, 2);
    }
    g.noClip();
    if (r.msg[0]) txt(x + 2, by - 9, r.msg, F11, r.busy ? ACC : ORANGE, 0, cw - 4);
    int bw = (cw - 4) / 2;
    btn(H_REFRESH, 0, x, by, bw, 26, r.busy ? "Waiting..." : "Refresh", false, "refresh", F13B, r.busy ? DIM : -1);
    btn(H_FIND, 0, x + bw + 4, by, cw - bw - 4, 26, "Find now", true, "search", F13B);
  } else {
    const int cols = PORTRAIT ? 3 : 4, gap = 3, bw = (cw - gap * (cols - 1)) / cols, rh = 24;
    for (int i = 0; i < 7; i++) btn(H_CMD, i, x + (i % cols) * (bw + gap), y + (i / cols) * (rh + 3), bw, rh, REP_CMD[i][0], false, nullptr, F11B, r.busy ? DIM : -1);
    int logy = y + ((7 + cols - 1) / cols) * (rh + 3), inp = TABY - 29;
    rect(x, logy, cw, inp - logy - 4, CARD, LINE, 5);
    // newest at the bottom: as many command/reply pairs as fit
    // long replies wrap (up to 3 lines) instead of being cut off
    char rl[3][64]; auto replyLines = [&](int i) { return wrap(r.log[i].reply, cw - 12, F11, rl, 3); };
    int lines = (inp - logy - 10) / 13 - (r.msg[0] ? 1 : 0), need = 0, first = r.nLog;
    while (first > 0) { int k = 1 + replyLines(first - 1); if (need + k > lines) break; need += k; first--; }
    int ly = logy + 8;
    for (int i = first; i < r.nLog; i++) {
      MMRepLog& L = r.log[i];
      snprintf(b, sizeof(b), "> %s", L.cmd); txt(x + 6, ly, b, F11, DIM, 0, cw - 12); ly += 13;
      int nl = replyLines(i);
      for (int k = 0; k < nl; k++) { txt(x + 6, ly, rl[k], F11, L.ok ? TXT : ORANGE, 0, cw - 12); ly += 13; }
    }
    if (r.msg[0] && ly < inp - 10) txt(x + 6, ly, r.msg, F11, r.busy ? ACC : ORANGE, 0, cw - 12);
    if (!r.nLog && !r.msg[0]) txt(x + 6, logy + 8, "Replies show up here", F11, DIM, 0);
    input(H_CMDLINE, x, inp, cw - 58, 26, kbCli ? kb : "", hwNav ? "Type a command..." : "Command...", nullptr, false, hwNav);
    btn(H_CMDSEND, 0, x + cw - 54, inp, 54, 26, "Send", true, nullptr, F13B);
  }
}

// ---------- node info: what it is, where it is, then what you can do with it ----------
static const uint8_t TRACK_MIN[4] = {0, 2, 5, 15};
void MMView::distStr(int32_t la, int32_t lo, char* out, int n) {
  if (!m.gpsFix && !m.lat && !m.lon) { snprintf(out, n, "No GPS fix to measure from"); return; }
  float cl = cosf(m.lat / 1e6f * 0.0174533f);
  float dx = (lo - m.lon) / 1e6f * 111320.0f * cl, dy = (la - m.lat) / 1e6f * 110540.0f;
  float d = sqrtf(dx * dx + dy * dy), mi = d / 1609.34f;
  static const char* const DIRS[8] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
  int b = ((int)lroundf(atan2f(dx, dy) * 57.2958f / 45.0f) % 8 + 8) % 8;
  if (mi < 0.1f) snprintf(out, n, "%d ft %s of you", (int)(d * 3.281f), DIRS[b]);
  else snprintf(out, n, "%.1f mi %s of you", mi, DIRS[b]);
}
void MMView::drawNodeInfo() {
  // gather what we know: heard adverts, the saved contact, and any shared location
  MMNode* nd = nullptr; MMContact* ct = nullptr;
  for (int i = 0; i < m.nNodes; i++) if (!memcmp(m.nodes[i].key, infoKey, 6)) nd = &m.nodes[i];
  for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, infoKey, 6)) ct = &m.contacts[i];
  MMWhere* wh = m.findWhere(infoKey);
  const char* name = nd && nd->name[0] ? nd->name : ct ? ct->name : wh ? wh->name : "Unknown";
  const uint8_t type = nd ? nd->type : ct ? ct->type : 1;
  const bool person = type == 1, inC = ct != nullptr;
  int32_t la = 0, lo = 0; char locNote[40] = "";
  if (wh && wh->ms) { la = wh->lat; lo = wh->lon; char ag[16]; ago(wh->ms, ag); snprintf(locNote, sizeof(locNote), "%s %s", wh->src == 2 ? "Answered" : "Sent", ag); }
  else if (nd && (nd->lat || nd->lon)) { la = nd->lat; lo = nd->lon; strcpy(locNote, "from advert"); }
  else if (ct && (ct->lat || ct->lon)) { la = ct->lat; lo = ct->lon; strcpy(locNote, "from advert"); }
  const bool haveLoc = la || lo;

  rect(0, 24, W, 26, CARD, -1, 0);
  icon("left", 5, 29, ACC); hit(H_BACK, 0, 0, 24, 26, 26);
  static const char* const TYPES[5] = {"Node", "Person", "Repeater", "Room", "Sensor"};
  const char* tl = TYPES[type < 5 ? type : 0];
  int tw = textW(tl, F11B) + 12;
  if (textW(name, F16B) > W - tw - 66) tw = 0;   // long name: it gets the room, the type pill goes
  if (tw) { rect(W - tw - 32, 30, tw, 15, SECOND, -1, 7); txt(W - 32 - tw / 2, 37, tl, F11B, type == 2 ? PURPLE : type == 3 ? ORANGE : ACC, 1); }
  bool pin = m.isPinned(infoKey);
  icon(pin ? "star" : "staro", W - 22, 29, pin ? YEL : DIM); hit(H_PIN, 1, W - 27, 24, 27, 26);
  const int trashW = 0;
  txt(27, 37, name, F16B, TXT, 0, W - (tw ? tw + 66 : 54) - trashW);

  const int x = 6, cw = W - 12, lw = PORTRAIT ? 66 : 74;
  int y = 54;
  char b[48], b2[48];
  auto row = [&](const char* lab, const char* v1, uint16_t c1, const char* v2) {
    txt(x, y + 8, lab, F11, DIM, 0);
    txt(x + lw, y + 8, v1, F13B, c1, 0, cw - lw);
    const bool tight = !PORTRAIT && person && inC;   // landscape person page: everything has to fit on one screen
    if (v2 && v2[0]) { txt(x + lw, y + (tight ? 20 : 22), v2, F11, DIM, 0, cw - lw); y += tight ? 30 : 32; } else y += tight ? 18 : 20;
  };
  if (haveLoc) {
    snprintf(b, sizeof(b), "%.5f, %.5f", la / 1e6, lo / 1e6);
    distStr(la, lo, b2, sizeof(b2));
    if (locNote[0]) { char* o = strstr(b2, " of you"); if (o) *o = 0; size_t l = strlen(b2); snprintf(b2 + l, sizeof(b2) - l, " - %s", locNote); }
    row("Location", b, TXT, b2);
  } else row("Location", "Unknown", DIM, person ? "They can send it from their chat" : "It hasn't shared one");
  if (nd && nd->ms) {
    char ag[16]; ago(nd->ms, ag);
    if (nd->hops == 0xFF || nd->hops == 0) snprintf(b, sizeof(b), "%s - direct", ag); else snprintf(b, sizeof(b), "%s - %d hop%s", ag, nd->hops, nd->hops == 1 ? "" : "s");
    snprintf(b2, sizeof(b2), "SNR %.1f dB", nd->snr4 / 4.0f);
    row("Last heard", b, TXT, PORTRAIT ? b2 : nullptr);
  } else row("Last heard", "Not since power-on", DIM, nullptr);
  snprintf(b, sizeof(b), "%02X%02X%02X%02X%02X%02X%s", infoKey[0], infoKey[1], infoKey[2], infoKey[3], infoKey[4], infoKey[5], inC ? "" : "  (not added)");
  { const int iy0 = y; row("ID", b, inC ? TXT : ORANGE, nullptr);
    if (inC && !PORTRAIT) btn(H_SHARENEAR, 0, x + cw - 116, iy0 - 2, 116, 20, "Share nearby", false, nullptr, F11B); }   // send this contact to radios in range
  if (ct && type != 2) {   // the saved route to them, and a way to forget it when it goes stale
    if (!ct->route) strcpy(b, "None yet - messages flood");
    else if (ct->route == 1) strcpy(b, "Direct (no repeaters)");
    else snprintf(b, sizeof(b), "%d hop%s", ct->route - 1, ct->route == 2 ? "" : "s");
    const int ry = y;
    row("Route", b, ct->route ? TXT : DIM, nullptr);
    btn(H_FINDROUTE, 0, x + cw - 56, ry - 2, 56, 20, "Find", false, nullptr, F11B);
    if (ct->route) btn(H_RESETROUTE, 0, x + cw - 116, ry - 2, 56, 20, "Reset", false, nullptr, F11B);
  }

  // actions: what you can do with it, then delete (saved contacts only)
  y += 4;
  const int bh = PORTRAIT ? 30 : 26, gap = 4, half = (cw - gap) / 2;
  auto delBtn = [&](int bx, int by, int bw) {
    rect(bx, by, bw, bh, RED, RED, 6); txt(bx + bw / 2, by + bh / 2, bw < 90 ? "Delete" : "Delete contact", F13B, 0xFFFF, 1, bw - 6);
    hit(H_DELASK, 0, bx, by, bw, bh);
  };
  if (!inC) {   // heard but not saved
    btn(H_INFOMAP, 0, x, y, half, bh, "View on map", false, "map", F13B, haveLoc ? -1 : DIM);
    btn(H_INFOBTN, 0, x + half + gap, y, cw - half - gap, bh, "Add contact", true, nullptr, F13B);
    return;
  }
  if (person) {
    if (!PORTRAIT) {   // landscape: one row, so it all fits
      const int q = (cw - gap * 3) / 4;
      btn(H_INFOMAP, 0, x, y, q, bh, "Map", false, "map", F13B, haveLoc ? -1 : DIM);
      btn(H_INFOBTN, 3, x + (q + gap), y, q, bh, "Message", true, nullptr, F13B);
      btn(H_LOCSEND, 0, x + 2 * (q + gap), y, q, bh, "Send loc", false, nullptr, F13B, m.gpsFix ? -1 : DIM);
      delBtn(x + 3 * (q + gap), y, cw - 3 * (q + gap));
      return;
    }
    btn(H_INFOMAP, 0, x, y, half, bh, "View on map", false, "map", F13B, haveLoc ? -1 : DIM);
    btn(H_INFOBTN, 3, x + half + gap, y, cw - half - gap, bh, "Message", true, nullptr, F13B);
    y += bh + gap;
    const int hh = (cw - gap) / 2;
    btn(H_LOCSEND, 0, x, y, hh, bh, "Send location", false, "map", F13B, m.gpsFix ? -1 : DIM);
    btn(H_SHARENEAR, 0, x + hh + gap, y, cw - hh - gap, bh, "Share nearby", false, nullptr, F13B);
    y += bh + gap + 8;
    delBtn(x, y, cw);
    return;
  }
  btn(H_INFOMAP, 0, x, y, half, bh, "View on map", false, "map", F13B, haveLoc ? -1 : DIM);
  if (type == 2) btn(H_INFOBTN, 1, x + half + gap, y, cw - half - gap, bh, "Log in", true, nullptr, F13B);
  else if (type == 3) btn(H_INFOBTN, 2, x + half + gap, y, cw - half - gap, bh, "Open room", true, nullptr, F13B);
  else btn(H_INFOBTN, 3, x + half + gap, y, cw - half - gap, bh, "Message", true, nullptr, F13B);
  y += bh + gap;
  if (type == 2) {
    bool tgt = !memcmp(m.target, infoKey, 6);
    if (PORTRAIT) { btn(H_INFOBTN, 4, x, y, cw, bh, tgt ? "Ping target (on)" : "Make it my ping target", tgt, "target", F13B); y += bh + gap + 8; delBtn(x, y, cw); }
    else { btn(H_INFOBTN, 4, x, y, half, bh, tgt ? "Ping target (on)" : "Ping target", tgt, "target", F13B); delBtn(x + half + gap, y, cw - half - gap); }
    return;
  }
  if (type == 3) {   // room server: its owner can log in as admin (status, console: advert, settings)
    if (PORTRAIT) { btn(H_INFOBTN, 5, x, y, cw, bh, "Admin log in", false, nullptr, F13B); y += bh + gap + 8; delBtn(x, y, cw); }
    else { btn(H_INFOBTN, 5, x, y, half, bh, "Admin log in", false, nullptr, F13B); delBtn(x + half + gap, y, cw - half - gap); }
    return;
  }
  delBtn(x, y + (PORTRAIT ? 8 : 0), cw);
}

// ---------- tools ----------
void MMView::drawTools() {
  char sub[10][24];
  const char* names[10] = {"Advert here", "Advert flood", "Display", "My contact", hwNav ? "Controls" : "Touch", "Meshtastic", "Settings", "Rotate", "Theme", "About"};
  const char* ics[10] = {"advert", "flood", "sun", "qr", "touch", "switch", "settings", "rotate", "theme", "info"};
  strcpy(sub[0], PORTRAIT ? "Nearby" : "Local broadcast"); strcpy(sub[1], PORTRAIT ? "Whole mesh" : "Flood broadcast");
  if (PORTRAIT) snprintf(sub[2], sizeof(sub[2]), "%d%%", s.bright);
  else if (!s.saverKind) snprintf(sub[2], sizeof(sub[2]), "%d%%, no saver", s.bright);
  else snprintf(sub[2], sizeof(sub[2]), "%d%%, %s", s.bright, MM_SAVER_NAMES[s.saverKind < 7 ? s.saverKind : 0]);
  strcpy(sub[3], "QR code");
  strcpy(sub[4], hwNav ? (s.ballMode == 1 ? "Directional" : "Original") : "Calibrate"); strcpy(sub[5], m.dualBoot ? (PORTRAIT ? "Reboot" : "Switch firmware") : "Not installed");
  bool usa = fabsf(m.freq - 910.525f) < 0.002f && fabsf(m.bw - 62.5f) < 1 && m.sf == 7 && m.cr == 5;
  strcpy(sub[6], usa ? "USA/Canada" : "Custom");
  strcpy(sub[7], PORTRAIT ? "Portrait" : "Landscape");
  strcpy(sub[8], THEMES[s_theme].name);
  if (MESHMAP_BUILD) snprintf(sub[9], sizeof(sub[9]), "v1.%d", MESHMAP_BUILD); else strcpy(sub[9], "Test build");
  const int x = 5;
  if (PORTRAIT) {
    const int rh = 23, cw = W - 10, y = 27;
    { // last row: the phone pairing PIN, always in view
      const int yy = y + 10 * rh;
      rect(x, yy, cw, rh - 1, SECOND, LINE, 4);
      char pin[16]; snprintf(pin, sizeof(pin), "%06u", (unsigned)m.blePin);
      txt(x + 8, yy + rh / 2, "Phone pairing PIN", F14B, TXT, 0);
      txt(x + cw - 6, yy + rh / 2, m.blePin ? pin : "none", F16B, ACC, 2);
    }
    for (int i = 0; i < 10; i++) {
      int yy = y + i * rh; bool off = i == 5 && !m.dualBoot;
      rect(x, yy, cw, rh - 1, CARD, LINE, 4);
      icon(ics[i], x + 7, yy + 3, off ? DIM : ACC);
      txt(x + 30, yy + rh / 2, names[i], F14B, off ? DIM : TXT, 0, 125);
      txt(x + cw - 6, yy + rh / 2, sub[i], F11, DIM, 2, cw - 160);
      hit(H_TOOL, i, x, yy, cw, rh - 1);
    }
  } else {
    const int gap = 4, cw = (W - 10 - gap * 2) / 3, rh = 46, y = 27;   // 3 x 3 tiles, About as a bar under them
    for (int i = 0; i < 9; i++) {
      int xx = x + (i % 3) * (cw + gap), yy = y + (i / 3) * (rh + 4); bool off = i == 5 && !m.dualBoot;
      rect(xx, yy, cw, rh, CARD, LINE, 7);
      icon(ics[i], xx + cw / 2 - 8, yy + 3, off ? DIM : ACC);
      const AAFont* f = F16B;   // one size for every tile (the names are picked to fit)
      for (int k = 0; k < 9; k++) if (textW(names[k], f) > cw - 6) { f = F14B; if (textW(names[k], f) > cw - 6) { f = F12B; break; } }
      txt(xx + cw / 2, yy + 25, names[i], f, off ? DIM : TXT, 1, cw - 6);
      txt(xx + cw / 2, yy + 39, sub[i], F11, DIM, 1, cw - 6);
      hit(H_TOOL, i, xx, yy, cw, rh);
    }
    // under the tiles: the phone pairing PIN (always in view) and About
    const int ay = y + 3 * (rh + 4), ah = TABY - 3 - ay, hw = (W - 10 - gap) / 2, mid = ay + ah / 2;
    rect(x, ay, hw, ah, CARD, LINE, 6);
    char pin[16]; snprintf(pin, sizeof(pin), "%06u", (unsigned)m.blePin);
    txt(x + 8, mid, "Phone PIN", F12, DIM, 0);
    txt(x + hw - 8, mid, m.blePin ? pin : "none", F16B, ACC, 2);
    rect(x + hw + gap, ay, W - 10 - hw - gap, ah, CARD, LINE, 6);
    icon("info", x + hw + gap + 7, mid - 8, ACC);
    txt(x + hw + gap + 28, mid, "About", F14B, TXT, 0);
    txt(W - 5 - 7, mid, sub[9], F11, DIM, 2);
    hit(H_TOOL, 9, x + hw + gap, ay, W - 10 - hw - gap, ah);
  }
}

// ---------- anti-aliased strokes (logo, radar) ----------
static void aaLine(MMFrameBuffer& g, float x0, float y0, float x1, float y1, float w, uint16_t c) {
  float dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy, hw = w / 2;
  int bx0 = (int)floorf(fminf(x0, x1) - hw - 1), bx1 = (int)ceilf(fmaxf(x0, x1) + hw + 1);
  int by0 = (int)floorf(fminf(y0, y1) - hw - 1), by1 = (int)ceilf(fmaxf(y0, y1) + hw + 1);
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float px = x + 0.5f - x0, py = y + 0.5f - y0;
      float t = L2 > 0 ? (px * dx + py * dy) / L2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
      float ex = px - t * dx, ey = py - t * dy;
      g.covPixel(x, y, c, MMFrameBuffer::aaCov(hw + 0.5f - sqrtf(ex * ex + ey * ey)));
    }
}
static void aaRing(MMFrameBuffer& g, float cx, float cy, float r, float w, uint16_t c) {
  float hw = w / 2;
  for (int y = (int)(cy - r - hw - 2); y <= (int)(cy + r + hw + 2); y++)
    for (int x = (int)(cx - r - hw - 2); x <= (int)(cx + r + hw + 2); x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
      g.covPixel(x, y, c, MMFrameBuffer::aaCov(hw + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r)));
    }
}

// MeshScout mark: three linked nodes. pulse = node that glows (-1 none)
void MMView::logoMark(int x, int y, int size, uint16_t c, int pulse) {
  const float P[3][2] = {{128, 42}, {43, 189}, {213, 189}};
  float px[3], py[3], rad = 22.0f * size / 256, sw = fmaxf(1.2f, 12.0f * size / 256);
  for (int i = 0; i < 3; i++) { px[i] = x + P[i][0] * size / 256; py[i] = y + P[i][1] * size / 256; }
  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3; float dx = px[j] - px[i], dy = py[j] - py[i], d = sqrtf(dx * dx + dy * dy); dx /= d; dy /= d;
    aaLine(g, px[i] + dx * rad, py[i] + dy * rad, px[j] - dx * rad, py[j] - dy * rad, sw, c);
  }
  for (int i = 0; i < 3; i++) {
    if (i == pulse) { g.fillCircle((int)px[i], (int)py[i], (int)rad, blend(c, BG, 0.45f)); aaRing(g, px[i], py[i], rad + 5, 1.2f, blend(c, BG, 0.5f)); }
    aaRing(g, px[i], py[i], rad, sw, c);
  }
}

// time on this radio's clock, in local time. The radio only knows UTC: the zone comes from
// where the GPS last put us (US zones by longitude, with daylight time), Central if never.
static int localOffsetMin(int32_t lat6, int32_t lon6, uint32_t utc) {
  float lat = lat6 / 1e6f, lon = lon6 / 1e6f;
  bool known = lat6 || lon6;
  bool us = !known || (lat > 18 && lat < 72 && lon > -170 && lon < -60);
  int std;
  if (!known) std = -6;
  else if (!us) return (int)lroundf(lon / 15) * 60;
  else if (lon > -87.5f) std = -5; else if (lon > -101) std = -6; else if (lon > -114.5f) std = -7;
  else if (lon > -130) std = -8; else if (lon > -141) std = -9; else std = -10;
  if (known && std == -7 && lat < 37 && lon < -109) return -7 * 60;      // Arizona: no daylight time
  if (std == -10) return std * 60;                                         // Hawaii
  // US daylight time: 2nd Sunday of March 2:00 to 1st Sunday of November 2:00 (local)
  uint32_t t = utc + std * 3600;
  int days = t / 86400, y = 1970;
  while (true) { int yd = (y % 4 == 0 && (y % 100 || y % 400 == 0)) ? 366 : 365; if (days < yd) break; days -= yd; y++; }
  auto dayOf = [&](int mon, int nth) {   // day-of-year of the nth Sunday of month (1-based)
    static const int cum[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    bool leap = (y % 4 == 0 && (y % 100 || y % 400 == 0));
    int doy = cum[mon - 1] + (leap && mon > 2 ? 1 : 0);
    long d = 0; for (int k = 1970; k < y; k++) d += (k % 4 == 0 && (k % 100 || k % 400 == 0)) ? 366 : 365;
    int wd = (int)((d + doy + 4) % 7);    // 0 = Sunday (1970-01-01 was a Thursday)
    return doy + (7 - wd) % 7 + (nth - 1) * 7;
  };
  int sec = t % 86400, a = dayOf(3, 2), b = dayOf(11, 1);
  bool dst = (days > a || (days == a && sec >= 7200)) && (days < b || (days == b && sec < 3600));
  return (std + (dst ? 1 : 0)) * 60;
}
static bool s_pm = false;   // set by clockStr
void MMView::clockStr(char* out, char* date) {
  out[0] = 0; if (date) date[0] = 0;
  if (!m.clockOk || m.nowEpoch < 1735689600UL) { strcpy(out, "--:--"); if (date) strcpy(date, "Clock not synced yet"); return; }
  uint32_t t = m.nowEpoch + localOffsetMin(m.lat, m.lon, m.nowEpoch) * 60;
  int sec = t % 86400, hh = sec / 3600, mm = sec / 60 % 60, h12 = hh % 12 ? hh % 12 : 12;
  sprintf(out, "%d:%02d", h12, mm);
  s_pm = hh >= 12;
  if (date) {
    static const char* WD[7] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};
    static const char* MO[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int days = t / 86400, wd = days % 7, y = 1970;
    while (true) { int yd = (y % 4 == 0 && (y % 100 || y % 400 == 0)) ? 366 : 365; if (days < yd) break; days -= yd; y++; }
    static const int ml[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int mo = 0; bool leap = (y % 4 == 0 && (y % 100 || y % 400 == 0));
    while (mo < 12) { int l = ml[mo] + (mo == 1 && leap ? 1 : 0); if (days < l) break; days -= l; mo++; }
    sprintf(date, "%s, %s %d", WD[wd], MO[mo % 12], days + 1);
  }
}

// ---------- display ----------
// tiny pictures of each screensaver on the Display page
void MMView::thumb(int k, int x, int y, uint16_t fg) {
  const int w = 20, h = 16;
  rect(x, y, w, h, SECOND, LINE, 3);
  if (k == 0) { rect(x + 2, y + 2, w - 4, h - 4, CARD, -1, 2); g.drawLine(x + 5, y + h - 4, x + w - 5, y + 4, DIM); }
  else if (k == 1) {
    rect(x + 1, y + 1, w - 2, h - 2, RGB(5, 18, 17), -1, 2);
    for (int i = 0; i < 4; i++) { int xx = x + 3 + i * 4; g.drawFastVLine(xx, y + 3 + i % 3, h - 6 - i % 3, RGB(30, 215, 195)); }
  } else if (k == 2) {
    rect(x + 1, y + 1, w - 2, h - 2, RGB(226, 234, 247), -1, 2);
    g.drawLine(x + 2, y + h - 3, x + w - 2, y + 4, 0xFFFF); g.drawLine(x + 6, y + 2, x + 9, y + h - 2, 0xFFFF);
    for (int i = 0; i < 3; i++) g.fillRect(x + 5 + i * 4, y + 5 + i * 2, 2, 2, RGB(18, 150, 79));
    g.fillRect(x + 10, y + 8, 3, 3, RGB(22, 102, 232));
  } else if (k == 3) logoMark(x + 3, y, 15, ACC, -1);
  else if (k == 6) {   // Mesh: dots joined by lines on black
    rect(x + 1, y + 1, w - 2, h - 2, RGB(7, 17, 11), -1, 2);
    const uint16_t gr = RGB(30, 215, 195);
    g.drawLine(x + 4, y + 11, x + 9, y + 5, RGB(20, 130, 120)); g.drawLine(x + 9, y + 5, x + 16, y + 9, RGB(20, 130, 120));
    g.fillRect(x + 3, y + 10, 2, 2, gr); g.fillRect(x + 8, y + 4, 2, 2, gr); g.fillRect(x + 15, y + 8, 2, 2, gr); g.drawPixel(x + 13, y + 13, gr);
  }
  else if (k == 4) { g.fillRect(x + 3, y + 3, w - 6, 3, DIM); for (int i = 0; i < 3; i++) g.fillRect(x + 3, y + 8 + i * 2, w - 6 - i * 2, 1, ACC); }
  else {
    int cx = x + w / 2, cy = y + h / 2;
    g.drawCircle(cx, cy, 3, DIM); g.drawCircle(cx, cy, 6, DIM);
    g.drawLine(cx, cy, x + w - 3, y + 3, ACC); g.fillRect(x + 5, y + 5, 2, 2, GREEN); g.fillRect(x + 12, y + 10, 2, 2, RED);
  }
}
// Display page slider: landscape one compact row, portrait label above the controls
void MMView::dispSlider(uint8_t id, const char* label, const char* val, int idx, int n, int y) {
  int xx, rx, yy;
  if (PORTRAIT) { txt(6, y + 6, label, F13B, TXT, 0); txt(W - 6, y + 6, val, F13B, ACC, 2); xx = 6; rx = W - 30; yy = y + 12; }
  else {
    const AAFont* f = textW(label, F13B) <= 110 ? F13B : textW(label, F12B) <= 110 ? F12B : F11B;
    txt(6, y + 12, label, f, TXT, 0, 110); txt(W - 6, y + 12, val, F13B, ACC, 2); xx = 117; rx = 238; yy = y;
  }
  iconBtn(id, -1, xx, yy, "left"); iconBtn(id, 1, rx, yy, "right");
  int left = xx + 29, right = rx - 5, wid = right - left, cy = yy + 12;
  float frac = n > 1 ? idx / (float)(n - 1) : 0;
  rect(left, cy - 2, wid, 4, LINE, -1, 2);
  rect(left, cy - 2, (int)lroundf(wid * frac) > 0 ? (int)lroundf(wid * frac) : 1, 4, ACC, -1, 2);
  int k = left + (int)lroundf(wid * frac);
  g.fillCircle(k, cy, 6, CARD); g.fillCircle(k, cy, 5, ACC);
  hit(id, 0, left, yy, wid, 24, false);
}
static int offIdx(uint16_t s) { int best = 0; for (int i = 0; i < MM_N_OFF; i++) if (MM_OFF_S[i] == s) return i; else if (s && MM_OFF_S[i] && abs(MM_OFF_S[i] - s) < abs(MM_OFF_S[best] - s)) best = i; return s ? best : MM_N_OFF - 1; }
static void secsLabel(char* b, int s) { if (!s) strcpy(b, "Never"); else if (s < 60) sprintf(b, "%d s", s); else sprintf(b, "%d min", s / 60); }
void MMView::drawDisplay() {
  title("Display", 24);
  char b[16];
  sprintf(b, "%d%%", s.bright);
  int bi = (s.bright - 20) / 5; if (bi < 0) bi = 0; if (bi > 16) bi = 16;
  dispSlider(H_SL_BRIGHT, "Brightness", b, bi, 17, 48);
  int gx = 5, gy, cols, rh;
  if (PORTRAIT) { txt(6, 91, "Screensaver", F13B, TXT, 0); gy = 98; cols = 3; rh = 27; }
  else { txt(6, 78, "Screensaver", F11B, TXT, 0); gy = 84; cols = 4; rh = 23; }
  const int gw = W - 10, gap = 2;
  for (int k = 0; k < 7; k++) {
    const int i = MM_SAVER_ORDER[k];
    int col = k % cols, row = k / cols, xx = gx + col * (gw + gap) / cols, end = gx + (col + 1) * (gw + gap) / cols - gap;
    int yy = gy + row * (rh + 1), cw = end - xx; bool sel = i == s.saverKind;
    rect(xx, yy, cw, rh, sel ? ACC : CARD, sel ? ACC : LINE, 5);
    thumb(i, xx + 4, yy + (rh - 16) / 2, sel ? CARD : TXT);
    const char* nm = MM_SAVER_NAMES[i];
    const AAFont* f = PORTRAIT ? F13B : F12B; if (textW(nm, f) > cw - 31) f = F11B;
    txt(xx + 29, yy + rh / 2, nm, f, sel ? CARD : TXT, 0, cw - 31);
    hit(H_SAVER, i, xx, yy, cw, rh);
  }
  secsLabel(b, MM_SAVER_S[s.saverIdx]);
  int oi = offIdx(s.sleepS); char b2[16]; secsLabel(b2, MM_OFF_S[oi]);
  if (PORTRAIT) {
    dispSlider(H_SL_SAVERT, "Screensaver after", b, s.saverIdx, MM_N_SAVER, 188);
    dispSlider(H_SL_OFF, "Screen off after", b2, oi, MM_N_OFF, 224);
    if (s.saverKind) btn(H_PREVIEW, 0, 5, 261, W - 10, 25, "Preview", true, nullptr, F14B); else { rect(5, 261, W - 10, 25, SECOND, LINE, 6); txt(W / 2, 273, "Preview", F14B, DIM, 1); }
  } else {
    dispSlider(H_SL_SAVERT, "Screensaver after", b, s.saverIdx, MM_N_SAVER, 133);
    dispSlider(H_SL_OFF, "Screen off after", b2, oi, MM_N_OFF, 157);
    if (s.saverKind) btn(H_PREVIEW, 0, 5, 182, W - 10, 24, "Preview", true, nullptr, F14B); else { rect(5, 182, W - 10, 24, SECOND, LINE, 6); txt(W / 2, 194, "Preview", F14B, DIM, 1); }
  }
}

// ---------- controls (T-Deck) ----------
void MMView::drawControls() {
  title("Controls", 24);
  int y = 54;
  txt(6, y + 6, "Trackball", F14B, TXT, 0);
  y += 16;
  static const char* const M[2] = {"Original", "Directional"};
  const int x = 5, cw = W - 10, bw = (cw - 6) / 2, bh = PORTRAIT ? 64 : 56;
  for (int i = 0; i < 2; i++) {
    int xx = x + i * (bw + 6); bool on = s.ballMode == i;
    rect(xx, y, bw, bh, on ? ACC : CARD, on ? ACC : LINE, 7);
    uint16_t fg = on ? CARD : TXT;
    if (i == 0) { for (int k = 0; k < 3; k++) rect(xx + bw / 2 - 16, y + 6 + k * 7, 32, 5, k == 1 ? fg : -1, fg, 2); }
    else { for (int k = 0; k < 4; k++) rect(xx + bw / 2 - 17 + (k % 2) * 19, y + 6 + (k / 2) * 11, 15, 8, k == 3 ? fg : -1, fg, 2); }
    txt(xx + bw / 2, y + 36, M[i], textW(M[i], F14B) <= bw - 8 ? F14B : F12B, fg, 1, bw - 6);
    txt(xx + bw / 2, y + 50, i == 0 ? "Next button in order" : (PORTRAIT ? "Nearest that way" : "Nearest button that way"), F11, on ? CARD : DIM, 1, bw - 6);
    hit(H_BALLMODE, i, xx, y, bw, bh);
  }
  y += bh + 6;
  txt(6, y + 6, s.ballMode == 0 ? "Up/down: next button in order; stops at" : "Goes to the nearest button that way;", F11, DIM, 0, cw);
  txt(6, y + 20, s.ballMode == 0 ? "the ends. Left/right: along a row, or tabs." : "down at the very end reaches the tabs.", F11, DIM, 0, cw);
  y += 34;
  if (PORTRAIT) txt(6, y + 6, "Hold the trackball 1 s to lock (screensaver).", F11, DIM, 0, cw);
  btn(H_TOUCHCAL, 0, x, TABY - 32, cw, 28, "Touch screen setup", false, "touch", F14B);
}
// ---------- delete all pings (two steps) ----------
void MMView::drawClearPings() {
  title("Delete all pings", 24);
  int np = m.hist && m.nHist ? m.nHist - m.histDel : m.nPings;
  char b[64];
  const int x = 6, cw = W - 12, cy = PORTRAIT ? 120 : 92;
  if (clearStep == 0) {
    snprintf(b, sizeof(b), PORTRAIT ? "Delete all %d pings?" : "Delete all %d coverage pings?", np);
    txt(W / 2, cy, b, F16B, TXT, 1, cw);
    para(W / 2, cy + 22, cw, "Your coverage map starts over. Pings already on your phone stay there.", F12, DIM, 16, 3);
  } else {
    txt(W / 2, cy, "Are you sure?", F22B, RED, 1, cw);
    snprintf(b, sizeof(b), "%d pings will be gone for good, from memory and the SD card log.", np);
    para(W / 2, cy + 24, cw, b, F12, TXT, 16, 3);
  }
  const int by = TABY - 34, bw = (cw - 6) / 2;
  btn(H_CANCEL, 0, x, by, bw, 28, clearStep ? "Keep them" : "Cancel", false, nullptr, F14B);
  rect(x + bw + 6, by, bw, 28, RED, RED, 6);
  txt(x + bw + 6 + bw / 2, by + 14, clearStep ? "Delete everything" : "Delete", F14B, 0xFFFF, 1, bw - 6);
  hit(H_CLEARGO, 0, x + bw + 6, by, bw, 28);
}

// ---------- delete a contact (asks first) ----------
void MMView::drawDelContact() {
  title(delMulti ? "Delete contacts" : "Delete contact", 24);
  const char* name = "this contact";
  for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, infoKey, 6)) name = m.contacts[i].name;
  char b[64];
  if (delMulti) snprintf(b, sizeof(b), "Delete %d contact%s?", nSel, nSel == 1 ? "" : "s"); else snprintf(b, sizeof(b), "Delete %s?", name);
  const int x = 6, cw = W - 12, cy = PORTRAIT ? 120 : 92;
  int ty = para(W / 2, cy, cw, b, F16B, TXT, 19, 2);
  para(W / 2, ty + 4, cw, delMulti ? "They're removed from this radio's contacts. You can add them again from their next adverts." : "It's removed from this radio's contacts. You can add it again from its next advert.", F12, DIM, 16, 3);
  const int by = TABY - 34, bw = (cw - 6) / 2;
  btn(H_BACK, 0, x, by, bw, 28, "Cancel", false, nullptr, F14B);
  rect(x + bw + 6, by, bw, 28, RED, RED, 6);
  txt(x + bw + 6 + bw / 2, by + 14, "Delete", F14B, 0xFFFF, 1, bw - 6);
  hit(H_DELGO, 0, x + bw + 6, by, bw, 28);
}

// ---------- switch to Meshtastic (asks first) ----------
void MMView::drawSwitchFw() {
  title(PORTRAIT ? "To Meshtastic" : "Switch to Meshtastic", 24);
  const int x = 6, cw = W - 12, cy = PORTRAIT ? 110 : 86;
  txt(W / 2, cy, "Restart into Meshtastic?", F16B, TXT, 1, cw);
  int ty = para(W / 2, cy + 22, cw, "Your MeshCore contacts and settings stay here.", F12, DIM, 16, 2);
  para(W / 2, ty + 2, cw, "To come back: Meshtastic Settings > Reboot > Switch to MeshCore.", F12, DIM, 16, 3);
  const int by = TABY - 34, bw = (cw - 6) / 2;
  btn(H_BACK, 0, x, by, bw, 28, "Cancel", false, nullptr, F14B);
  btn(H_SWITCHGO, 0, x + bw + 6, by, bw, 28, "Switch", true, nullptr, F14B);
}

// ---------- about: what this is, which build, who made it, credits ----------
void MMView::drawAbout() {
  title("About", 24);
  const int x = 8, cw = W - 16;
  int y = PORTRAIT ? 64 : 60;
  icon("logo", x, y - 8, ACC);
  txt(x + 24, y, "Meshscout", F22B, TXT, 0, cw - 24);
  char bn[40];
  if (MESHMAP_BUILD) snprintf(bn, sizeof(bn), "v1.%d%s", MESHMAP_BUILD, m.dualBoot ? " - dual boot" : ""); else strcpy(bn, m.dualBoot ? "Test build - dual-boot" : "Test build");
  if (PORTRAIT) { y += 20; txt(x, y, bn, F12B, ACC, 0); y += 22; }
  else { txt(W - 8, y, bn, F12B, ACC, 2); y += 22; }
  { static const char* by = "Built by Matthew Gleason with Claude";
    txt(x, y, by, textW(by, F14B) <= cw ? F14B : F12B, TXT, 0, cw); } y += PORTRAIT ? 22 : 18;
  if (PORTRAIT) {
    txt(x, y, "See where your mesh really reaches,", F12, DIM, 0, cw); y += 15;
    txt(x, y, "and keep talking when there's no", F12, DIM, 0, cw); y += 15;
    txt(x, y, "cell service.", F12, DIM, 0, cw); y += 26;
  } else {
    txt(x, y, "See where your mesh really reaches, and keep", F12, DIM, 0, cw); y += 14;
    txt(x, y, "talking when there's no cell service.", F12, DIM, 0, cw); y += 20;
  }
  g.drawFastHLine(x, y - 9, cw, LINE);
  const int lh = PORTRAIT ? 17 : 15, lc = PORTRAIT ? 46 : 52;
  txt(x, y, "Radio", F11B, DIM, 0); txt(x + lc, y, "MeshCore (MIT)", F11, TXT, 0, cw - lc); y += lh;
  if (m.dualBoot) { txt(x + lc, y, "+ Meshtastic (GPL-3.0)", F11, TXT, 0, cw - lc); y += lh; }
  txt(x, y, "Maps", F11B, DIM, 0); txt(x + lc, y, "(c) OpenStreetMap contributors", F11, TXT, 0, cw - lc); y += lh;
  txt(x, y, "License", F11B, DIM, 0); txt(x + lc, y, "GPL-3.0, free and open source", F11, TXT, 0, cw - lc); y += lh;
  txt(x, y, "Code", F11B, DIM, 0); txt(x + lc, y, PORTRAIT ? "mattg8892/meshscout on GitHub" : "github.com/mattg8892/meshscout", F11, ACC, 0, cw - lc);
  if (m.dbg[0]) { y += lh; txt(x, y, "Memory", F11B, DIM, 0); txt(x + lc, y, m.dbg, F11, DIM, 0, cw - lc); }
}

// ---------- rotate: pick which way up ----------
void MMView::drawRotate() {
  title("Rotate screen", 24);
  static const uint8_t ROTS[4] = {3, 1, 0, 2};
  static const char* const NAMES[4] = {"Landscape", "Upside down", "Portrait", "Portrait flipped"};
  const int x = 6, cw = W - 12, gap = 4;
  txt(x, 58, PORTRAIT ? "Pick one, then tap the 3 targets." : "Pick a direction. Then tap 3 targets so touch lines up.", F11, DIM, 0, cw);
  // landscape: a 2 x 2 grid; portrait: a list
  const int cols = PORTRAIT ? 1 : 2, rh = PORTRAIT ? 40 : 46, y0 = 68, colw = (cw - gap * (cols - 1)) / cols;
  for (int i = 0; i < 4; i++) {
    const int cx = x + (i % cols) * (colw + gap), y = y0 + (i / cols) * (rh + gap); const bool cur = ROTS[i] == m.rot;
    rect(cx, y, colw, rh, cur ? SECOND : CARD, cur ? ACC : LINE, 7);
    // a little screen outline; the thick edge is the top
    const bool land = (ROTS[i] & 1) == 1; const int sw = land ? 22 : 14, sh = land ? 14 : 22, sx = cx + 18 - sw / 2, sy = y + rh / 2 - sh / 2;
    const uint16_t c = cur ? ACC : DIM;
    rect(sx, sy, sw, sh, -1, c, 2);
    const bool flip = ROTS[i] == 1 || ROTS[i] == 2;
    g.fillRect(sx + 2, flip ? sy + sh - 4 : sy + 2, sw - 4, 2, c);
    txt(cx + 36, y + rh / 2 - (cur && !PORTRAIT ? 6 : 0), NAMES[i], F14B, cur ? ACC : TXT, 0, colw - 40);
    if (cur) { if (PORTRAIT) txt(cx + colw - 10, y + rh / 2, "Now", F12B, ACC, 2); else txt(cx + 36, y + rh / 2 + 10, "Now", F11B, ACC, 0); }
    hit(H_ROTPICK, ROTS[i], cx, y, colw, rh);
  }
  const int by = TABY - 32;
  btn(H_BACK, 0, x, by, cw, 26, "Cancel", false, nullptr, F14B);
}

// ---------- set clock ----------
void MMView::drawClock() {
  title("Set clock", 24);
  if (PORTRAIT) { txt(6, 58, "The phone app or a GPS fix sets it by itself,", F11, DIM, 0, W - 12); txt(6, 71, "or set it here (your local time).", F11, DIM, 0, W - 12); }
  else txt(6, 58, "The phone app or a GPS fix also sets it. Your local time:", F11, DIM, 0, W - 12);
  static const char* WD[7] = {"Thu", "Fri", "Sat", "Sun", "Mon", "Tue", "Wed"};
  static const char* MO[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  uint32_t t = clkEdit; int days = t / 86400, wd = days % 7, y0 = 1970, sec = t % 86400;
  while (true) { int yd = (y0 % 4 == 0 && (y0 % 100 || y0 % 400 == 0)) ? 366 : 365; if (days < yd) break; days -= yd; y0++; }
  static const int ml[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  int mo = 0; bool leap = (y0 % 4 == 0 && (y0 % 100 || y0 % 400 == 0));
  while (mo < 12) { int l = ml[mo] + (mo == 1 && leap ? 1 : 0); if (days < l) break; days -= l; mo++; }
  int hh = sec / 3600, mm = sec / 60 % 60;
  char v[4][24];
  sprintf(v[0], "%s, %s %d %d", WD[wd], MO[mo % 12], days + 1, y0);
  sprintf(v[1], "%d %s", hh % 12 ? hh % 12 : 12, hh >= 12 ? "PM" : "AM");
  sprintf(v[2], "%d0 min", mm / 10);
  sprintf(v[3], ":%02d", mm);
  const char* lab[4] = {"Date", "Hour", "Minutes (x10)", "Minute"};
  const int x = 6, cw = W - 12; int y = PORTRAIT ? 82 : 70;
  for (int i = 0; i < 4; i++) {
    int vx, vw, yy, rh;
    if (PORTRAIT) { txt(x, y + 7, lab[i], F14B, TXT, 0); vx = x; vw = cw; yy = y + 15; rh = 44; }
    else { txt(x, y + 12, lab[i], F14B, TXT, 0, 115); vx = x + 118; vw = cw - 118; yy = y; rh = 26; }
    iconBtn(H_CLKSTEP, -(i + 1), vx, yy, "left", 24, 24);
    rect(vx + 27, yy, vw - 54, 24, CARD, LINE, 5);
    txt(vx + vw / 2, yy + 12, v[i], F14B, TXT, 1, vw - 60);
    iconBtn(H_CLKSTEP, i + 1, vx + vw - 24, yy, "right", 24, 24);
    y += rh;
  }
  char b[32]; sprintf(b, "Set to %d:%02d %s", hh % 12 ? hh % 12 : 12, mm, hh >= 12 ? "PM" : "AM");
  btn(H_CLKSET, 0, x, TABY - 30, cw, 26, b, true, nullptr, F14B);
}

// ---------- share my contact (QR code) ----------
void MMView::drawQR() {
  title("Share my contact", 24);
  // the same link the MeshCore app and the Meshscout phone app make and scan
  static char link[200];
  char nm[96]; int j = 0;
  for (const char* p = m.nodeName; *p && j < 90; p++) {
    unsigned char c = *p;
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') nm[j++] = c; else { sprintf(nm + j, "%%%02X", c); j += 3; }
  }
  nm[j] = 0;
  int n = snprintf(link, sizeof(link), "meshcore://contact/add?name=%s&public_key=", nm);
  for (int i = 0; i < 32 && n < (int)sizeof(link) - 3; i++) n += sprintf(link + n, "%02x", m.pubKey[i]);
  snprintf(link + n, sizeof(link) - n, "&type=1");
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(10)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(10)];
  bool ok = qrcodegen_encodeText(link, tmp, qr, qrcodegen_Ecc_LOW, 1, 10, qrcodegen_Mask_AUTO, true);
  int areaY = 52, areaH = PORTRAIT ? TABY - 52 - 58 : TABY - 52 - 6, areaX = 0, areaW = PORTRAIT ? W : W - 120;
  if (ok) {
    int size = qrcodegen_getSize(qr), q = (areaH - 8) / (size + 4); if ((areaW - 8) / (size + 4) < q) q = (areaW - 8) / (size + 4); if (q < 1) q = 1;
    int full = (size + 4) * q, ox = areaX + (areaW - full) / 2, oy = areaY + (areaH - full) / 2;
    g.fillRoundRect(ox, oy, full, full, 4, 0xFFFF);   // white with a quiet zone, even in dark themes
    for (int yy = 0; yy < size; yy++) for (int xx = 0; xx < size; xx++)
      if (qrcodegen_getModule(qr, xx, yy)) g.fillRect(ox + (xx + 2) * q, oy + (yy + 2) * q, q, q, 0);
  } else txt(areaX + areaW / 2, areaY + areaH / 2, "Name too long for a QR code", F14B, RED, 1);
  char kh[24]; sprintf(kh, "Key %02X%02X%02X", m.pubKey[0], m.pubKey[1], m.pubKey[2]);
  if (PORTRAIT) {
    int y = TABY - 54;
    txt(W / 2, y + 10, m.nodeName, F16B, TXT, 1, W - 12);
    txt(W / 2, y + 27, "Scan with the MeshCore app", F11, DIM, 1);
    txt(W / 2, y + 41, "or Meshscout to add me", F11, DIM, 1);
  } else {
    int x = W - 116, y = 60;
    if (textW(m.nodeName, F16B) <= 112) txt(x, y + 8, m.nodeName, F16B, TXT, 0, 112);
    else {   // long name: two lines, a size down
      char ln[2][64]; int nl = wrap(m.nodeName, 112, F14B, ln, 2);
      for (int k = 0; k < nl; k++) txt(x, y + 4 + k * 15, ln[k], F14B, TXT, 0, 112);
      y += nl > 1 ? 9 : 0;
    }
    txt(x, y + 26, kh, F11, DIM, 0, 112);
    txt(x, y + 52, "Scan with the", F12, TXT, 0, 112);
    txt(x, y + 67, "MeshCore app or", F12, TXT, 0, 112);
    txt(x, y + 82, "Meshscout on a", F12, TXT, 0, 112);
    txt(x, y + 97, "phone to add me.", F12, TXT, 0, 112);
    if (y == 60) { txt(x, y + 122, "Adverts also share", F11, DIM, 0, 112); txt(x, y + 136, "you over the radio.", F11, DIM, 0, 112); }   // no room for it under a two-line name
  }
}

// ---------- ping target ----------
int MMView::targetRows(int* idx) {   // repeaters you can map: pinned ones first, then the rest of the contacts
  int n = 0;
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < m.nContacts && n < MM_MAX_CONTACTS; i++)
      if (m.contacts[i].type == 2 && m.isPinned(m.contacts[i].key) == (pass == 0)) idx[n++] = i;
  return n;
}
void MMView::drawPingTarget() {
  title("Ping target", 24);
  txt(6, 58, "Map one repeater's coverage, or any", F11, DIM, 0, W - 12);
  static int idx[MM_MAX_CONTACTS];
  int n = targetRows(idx);
  const int x = 5, cw = W - 10, rh = 36, y0 = 68;
  int sc = listBegin(SCR_PINGTARGET, y0, TABY - 2, (n + 1) * rh);
  for (int k = 0; k <= n; k++) {
    int yy = y0 + k * rh - sc;
    if (yy + rh < y0 || yy > TABY) continue;
    bool sel; const char* nm; char sub[40];
    if (k == 0) { sel = !m.hasTarget(); nm = "Any repeater"; strcpy(sub, "Heard by any repeater counts"); }
    else {
      MMContact& c = m.contacts[idx[k - 1]];
      sel = !memcmp(c.key, m.target, 6); nm = c.name;
      sprintf(sub, "%s%02X%02X", m.isPinned(c.key) ? "My repeater - " : "", c.key[0], c.key[1]);
    }
    rect(x, yy, cw, rh - 4, CARD, sel ? ACC : LINE, 6);
    if (sel) g.drawRoundRect(x + 1, yy + 1, cw - 2, rh - 6, 5, ACC);
    icon(k == 0 ? "nodes" : "radio", x + 8, yy + (rh - 4) / 2 - 8, sel ? ACC : DIM);
    txt(x + 32, yy + 10, nm, F14B, sel ? ACC : TXT, 0, cw - 40);
    txt(x + 32, yy + 24, sub, F11, DIM, 0, cw - 40);
    hit(H_TARGETROW, k, x, yy, cw, rh - 4);
  }
  g.noClip();
  if (!n) txt(W / 2, y0 + 60, "Repeaters you add show up here", F11, DIM, 1);
}

// ---------- screensavers ----------
// full screen, no bars and nothing to press: any key, trackball or touch wakes the radio
void MMView::drawSaver() {
  switch (s.saverKind) {
    case 1: saverMatrix(); break;
    case 6: saverMesh(); break;
    case 2: saverMap(); break;
    case 3: saverLogo(); break;
    case 4: saverStatus(); break;
    default: saverRadar(); break;
  }
}
static MMSplash s_rain;
static int s_rainW = 0, s_rainH = 0;
void MMView::saverMatrix() {
  if (s_rainW != W || s_rainH != H) { s_rain.style = 0; s_rain.begin(W, H); s_rain.saverMode = true; s_rainW = W; s_rainH = H; }
  s_rain.frame(g, m.nowMs);
  char c[12]; clockStr(c, nullptr);
  int cw = textW(c, F13B) + 12;
  g.fillRect(W - cw - 6, H - 25, cw, 20, 0);
  txt(W - 10, H - 15, c, F13B, RGB(30, 215, 195), 2);
}
static MMSplash s_mesh;
static int s_meshW = 0, s_meshH = 0;
void MMView::saverMesh() {   // the boot screen's Mesh look: nodes ping and link up around the logo
  if (s_meshW != W || s_meshH != H) { s_mesh.style = 1; s_mesh.saverMode = true; s_mesh.begin(W, H); s_meshW = W; s_meshH = H; }
  s_mesh.frame(g, m.nowMs);
  char c[12]; clockStr(c, nullptr);
  int cw = textW(c, F13B) + 12;
  g.fillRect(W - cw - 6, H - 25, cw, 20, 0);
  txt(W - 10, H - 15, c, F13B, RGB(30, 215, 195), 2);
}
void MMView::saverMap() {
  bool f = mapFollow; mapFollow = true;
  s_mapFull = true; drawMap(); s_mapFull = false;
  mapFollow = f;
  // one small read-only pill: time, pings, battery
  char c[12], b[48]; clockStr(c, nullptr);
  int np = m.hist && m.nHist ? m.nHist - m.histDel : m.nPings;
  int pct = m.battMv ? (int)((m.battMv - 3300) * 100 / 900) : -1; if (pct > 100) pct = 100; if (m.battMv && pct < 0) pct = 0;
  if (pct >= 0) snprintf(b, sizeof(b), "%s - %d pings - %d%%", c, np, pct); else snprintf(b, sizeof(b), "%s - %d pings", c, np);
  int pw = textW(b, F12B) + 16, px = W - pw - 6, py = 6;
  g.blendRect(px + 3, py, pw - 6, 22, 0xFFFF, 194); g.blendRect(px, py + 3, 3, 16, 0xFFFF, 194); g.blendRect(px + pw - 3, py + 3, 3, 16, 0xFFFF, 194);
  txt(px + pw / 2, py + 11, b, F12B, RGB(20, 28, 40), 1);
  if (m.pinging) { int r = 6 + (int)((m.nowMs - m.pingStartMs) / 250 % 4) * 3; aaRing(g, W / 2, H / 2 + 6, r + 8, 1.5f, RGB(22, 102, 232)); }
}
void MMView::saverLogo() {
  g.fillScreen(BG);
  // the mark and its clock bounce around the screen together, about 18 px a second
  const int size = 64, gw = size, gh = size + 22;
  uint32_t t = (m.nowMs - saverStart) / 55;
  int spanX = W - gw, spanY = H - gh;
  int px = (int)((t * 7 / 10 + 37) % (2 * spanX)), py = (int)((t / 2 + 19) % (2 * spanY));
  if (px > spanX) px = 2 * spanX - px;
  if (py > spanY) py = 2 * spanY - py;
  int pulse = (int)(m.nowMs / 700 % 3);
  const int order[3] = {0, 1, 2};
  logoMark(px, py, size, ACC, order[pulse]);
  char c[12]; clockStr(c, nullptr);
  txt(px + size / 2, py + size + 10, c, F14B, DIM, 1);
}
// the Home traffic monitor, reused: blocks slide left (now) to right (2 min)
void MMView::trafficLanes(int x, int y, int w, int h, int laneh, bool header) {
  static const char* const LN[5] = {"Advert", "Channel", "DM", "Ack", "Other"};
  const int gx = x + 58, gr = x + w; int gy = y;
  if (header) { txt(gx, y + 4, "now", F11, DIM, 0); txt(gr, y + 4, "2 min", F11, DIM, 2); gy = y + 11; }
  for (int k = 0; k < 5; k++) {
    int yy = gy + k * laneh;
    txt(x, yy + laneh / 2, LN[k], F11, DIM, 0);
    rect(gx, yy + 1, gr - gx, laneh - 2, SECOND, -1, 2);
  }
  const uint32_t WIN = 120000;
  g.setClip(gx, gy, gr - gx, laneh * 5);
  for (int i = m.nPkts - 1; i >= 0; i--) {
    const MMPkt& p = m.pkt(i);
    uint32_t age = m.nowMs - p.ms;
    if (age > WIN) continue;
    int k = laneOf(p.type), yy = gy + k * laneh;
    int bx = gx + 3 + (int)((uint64_t)age * (gr - gx - 10) / WIN);
    float q = (p.snr4 / 4.0f + 15) / 25; q = q < 0.3f ? 0.3f : q > 1 ? 1 : q; q = roundf(q * 4) / 4;
    rect(bx, yy + 3, 5, laneh - 6 > 2 ? laneh - 6 : 2, blend(laneColor(k), SECOND, q), -1, 0);
  }
  g.noClip();
}
void MMView::saverStatus() {
  g.fillScreen(BG);
  const bool p = PORTRAIT;
  char c[12], d[24], b[48];
  clockStr(c, d);
  // big clock; AM/PM rides on the date line
  { const AAFont* cf = p ? &AA_F48B : &AA_F41B; int cw = textW(c, cf), aw = textW("PM", F16B) + 4, x0 = (W - cw - aw) / 2;
    txt(x0, p ? 37 : 28, c, cf, ACC, 0);
    if (strcmp(c, "--:--")) txt(x0 + cw + 4, p ? 47 : 37, s_pm ? "PM" : "AM", F16B, ACC, 0); }
  txt(W / 2, p ? 71 : 54, d, p ? F16 : F14, DIM, 1);
  int y = p ? 84 : 63;
  g.drawFastHLine(13, y, W - 26, LINE);
  int u = unreadTotal();
  if (u) sprintf(b, "%d unread", u); else strcpy(b, "No new messages");
  txt(W / 2, p ? y + 21 : y + 14, b, p ? &AA_F26B : F22B, TXT, 1, W - 20);
  b[0] = 0;
  for (int i = 0; i < m.nMsgs; i++) { MMMsg& mm = m.msg(i); if (!mm.out) { char ag[12]; ago(mm.ms, ag); snprintf(b, sizeof(b), "%s - %s ago", mm.from, ag); break; } }
  txt(W / 2, p ? y + 49 : y + 32, b[0] ? b : "Nothing heard yet", p ? F16 : F14, DIM, 1, W - 20);
  int y2 = p ? 146 : 103;
  g.drawFastHLine(13, y2, W - 26, LINE);
  txt(W / 4, y2 + (p ? 14 : 10), "Battery", F12, DIM, 1); txt(W * 3 / 4, y2 + (p ? 14 : 10), "GPS", F12, DIM, 1);
  int pct = m.battMv ? (int)((m.battMv - 3300) * 100 / 900) : -1; if (pct > 100) pct = 100; if (m.battMv && pct < 0) pct = 0;
  if (pct >= 0) sprintf(b, "%d%%", pct); else strcpy(b, "--");
  txt(W / 4, y2 + (p ? 37 : 28), b, p ? &AA_F26B : F22B, pct >= 0 && pct <= 15 ? RED : TXT, 1);
  if (!m.gpsAvail) strcpy(b, "none"); else if (!m.gpsOn) strcpy(b, "off"); else sprintf(b, "%d sats", m.sats);
  txt(W * 3 / 4, y2 + (p ? 37 : 28), b, p ? &AA_F26B : F22B, m.gpsFix ? TXT : DIM, 1);
  g.drawFastVLine(W / 2, y2 + 7, p ? 42 : 32, LINE);
  int ty = p ? 202 : 145;
  g.drawFastHLine(13, ty, W - 26, LINE);
  txt(11, ty + 12, "Traffic monitor", F14B, TXT, 0);
  sprintf(b, "%d/min", m.packetsInLast(60000)); txt(W - 11, ty + 12, b, F12B, ACC, 2);
  int laneh = ((H - ty - 10) - 30) / 5;
  trafficLanes(11, ty + 24, W - 22, 0, laneh, true);
}
// Radar: centered on me. Rings scale to what's around; the sweep turns once every 4 s and
// whatever it passes lights up, then fades until it comes round again.
void MMView::saverRadar() {
  g.fillScreen(BG);
  const bool p = PORTRAIT;
  const int cx = W / 2, cy = p ? 136 : 105, rad = p ? 106 : 87, strip = p ? 42 : 34;
  float sweep = (m.nowMs % 4000) / 4000.0f * 6.2832f - 1.5708f;   // 0 = north, clockwise
  bool mapping = m.autoPing || m.pinging || (m.lastPingMs && m.nowMs - m.lastPingMs < 600000);
  int32_t me0 = m.lat, me1 = m.lon; bool have = m.gpsFix || m.lat || m.lon;
  float coslat = cosf(me0 / 1e6f * 0.0174533f);
  auto metres = [&](int32_t la, int32_t lo, float& ex, float& ny) { ex = (lo - me1) / 1e6f * 111320.0f * coslat; ny = (la - me0) / 1e6f * 110540.0f; };
  // range: the smallest ring set that holds the nearby pings and repeaters (up to 10 mi)
  static const float RANGES[] = {0.25f, 0.5f, 1, 2, 5, 10};
  float far = 0;
  const int NH = m.hist && m.nHist ? m.nHist : 0;
  const int scanH = NH > 4000 ? 4000 : NH;              // the newest 4000 from the SD log are plenty here
  auto consider = [&](int32_t la, int32_t lo) { float ex, ny; metres(la, lo, ex, ny); float d = sqrtf(ex * ex + ny * ny) / 1609.34f; if (d < 10 && d > far) far = d; };
  if (have) {
    if (mapping) { for (int i = 0; i < scanH; i++) { const MMHist& hh = m.hist[NH - 1 - i]; if (!(hh.flags & 1)) consider(hh.lat, hh.lon); }
                   if (!NH) for (int i = 0; i < m.nPings; i++) consider(m.ping(i).lat, m.ping(i).lon); }
    for (int i = 0; i < m.nPlaces; i++) if (m.places[i].type == 2) consider(m.places[i].lat, m.places[i].lon);
  }
  float R = RANGES[5]; for (float r : RANGES) if (far <= r * 0.95f) { R = r; break; }
  float pxPerM = rad / (R * 1609.34f);
  // sweep trail: flat steps of the accent, fading behind the line
  const float trail = 1.3f;
  for (int y = cy - rad; y <= cy + rad; y++)
    for (int x = cx - rad; x <= cx + rad; x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d2 = dx * dx + dy * dy;
      if (d2 > rad * rad) continue;
      float a = atan2f(dy, dx), behind = sweep - a;
      while (behind < 0) behind += 6.2832f;
      while (behind >= 6.2832f) behind -= 6.2832f;
      if (behind > trail) continue;
      int step = (int)(behind / trail * 4);
      static const uint8_t A[4] = {46, 31, 19, 11};
      g.blendPixel(x, y, ACC, A[step]);
    }
  for (int k = 1; k <= 3; k++) aaRing(g, cx, cy, rad * (k == 1 ? 0.25f : k == 2 ? 0.5f : 1.0f), 1, LINE);
  g.drawFastHLine(cx - rad, cy, 2 * rad, LINE); g.drawFastVLine(cx, cy - rad, 2 * rad, LINE);
  txt(cx, cy - rad - 7, "N", F12B, TXT, 1);
  auto rl = [&](float r, char* o) {
    if (r >= 1) sprintf(o, "%g mi", r); else if (fabsf(r - 0.5f) < 0.01f) strcpy(o, "1/2"); else if (fabsf(r - 0.25f) < 0.01f) strcpy(o, "1/4");
    else if (fabsf(r - 0.125f) < 0.01f) strcpy(o, "1/8"); else if (fabsf(r - 0.0625f) < 0.01f) strcpy(o, "1/16"); else sprintf(o, "%g", r);
  };
  for (int k = 1; k <= 3; k++) {
    float fr = k == 1 ? 0.25f : k == 2 ? 0.5f : 1.0f, rr = rad * fr; char lb[12]; rl(R * fr, lb);
    txt((int)(cx - rr * 0.70f - 3), (int)(cy - rr * 0.70f - 5), lb, F11, DIM, 2);
  }
  aaLine(g, cx, cy, cx + rad * cosf(sweep), cy + rad * sinf(sweep), 2, ACC);
  // brightness by how long ago the sweep passed: 1 just now, ~0.35 a full turn later
  auto glow = [&](float ex, float ny) { float a = atan2f(-ny, ex), behind = sweep - a; while (behind < 0) behind += 6.2832f; while (behind >= 6.2832f) behind -= 6.2832f; return 1.0f - behind / 6.2832f * 0.65f; };
  if (have && mapping) {
    auto dot = [&](int32_t la, int32_t lo, uint8_t heard) {
      float ex, ny; metres(la, lo, ex, ny); float px = cx + ex * pxPerM, py = cy - ny * pxPerM;
      if ((px - cx) * (px - cx) + (py - cy) * (py - cy) > (rad - 2) * (rad - 2)) return;
      g.fillCircle((int)px, (int)py, 2, blend(heard ? GREEN : RED, BG, glow(ex, ny)));
    };
    for (int i = scanH - 1; i >= 0; i--) { const MMHist& hh = m.hist[NH - 1 - i]; if (!(hh.flags & 1)) dot(hh.lat, hh.lon, hh.heard); }
    if (!NH) for (int i = m.nPings - 1; i >= 0; i--) dot(m.ping(i).lat, m.ping(i).lon, m.ping(i).heard);
  }
  // repeaters with a known spot; a line flashes to the one that heard the last ping
  const MMPing* last = m.nPings ? &m.ping(0) : nullptr;
  bool flash = last && last->heard && m.nowMs - last->ms < 6000;
  int shown = 0;
  for (int i = 0; i < m.nPlaces && have; i++) {
    const MMPlace& pl = m.places[i];
    if (pl.type != 2) continue;
    float ex, ny; metres(pl.lat, pl.lon, ex, ny); float px = cx + ex * pxPerM, py = cy - ny * pxPerM;
    if ((px - cx) * (px - cx) + (py - cy) * (py - cy) > rad * rad) continue;
    shown++;
    bool hit_ = flash && last->bestKeyLen && !memcmp(pl.key, last->bestKey, last->bestKeyLen);
    uint16_t c = blend(ACC, BG, glow(ex, ny));
    if (hit_ && (m.nowMs / 300) % 2 == 0) aaLine(g, cx, cy, px, py, 1.2f, ACC);
    aaRing(g, px, py, 4, 2, hit_ ? ACC : c); g.fillCircle((int)px, (int)py, 1, hit_ ? ACC : c);
    bool right = px < cx + rad * 0.45f;
    txt((int)px + (right ? 7 : -7), (int)py - 8, pl.name, F12B, TXT, right ? 0 : 2, 90);
  }
  g.fillCircle(cx, cy, 3, ACC);
  // bottom strip
  const int y = H - strip;
  rect(0, y, W, strip, SECOND, -1, 0); g.drawFastHLine(0, y, W, LINE);
  char b[40];
  if (!have) txt(W / 2, y + strip / 2, "Waiting for a GPS fix", F14B, TXT, 1, W - 12);
  else if (!mapping) { sprintf(b, "Mapping off - %d repeater%s heard", shown, shown == 1 ? "" : "s"); txt(W / 2, y + strip / 2, b, F14B, TXT, 1, W - 12); }
  else {
    int np = NH ? NH - m.histDel : m.nPings, ok = NH ? m.histHeard : 0, best = -999;
    if (!NH) for (int i = 0; i < m.nPings; i++) if (m.ping(i).heard) ok++;
    for (int i = 0; i < m.nPings && i < 50; i++) if (m.ping(i).heard && m.ping(i).bestSnr4 > best) best = m.ping(i).bestSnr4;
    char v[4][16];
    sprintf(v[0], "%d", np);
    if (np) sprintf(v[1], "%d%%", ok * 100 / np); else strcpy(v[1], "-");
    if (best > -999) sprintf(v[2], "%+.1f dB", best / 4.0f); else strcpy(v[2], "-");
    if (m.pinging) strcpy(v[3], "now");
    else if (!m.autoPing) strcpy(v[3], "Auto off");
    else {
      float moved = 0; { float ex, ny; metres(m.lastPingLat, m.lastPingLon, ex, ny); moved = sqrtf(ex * ex + ny * ny); }
      int left = 30 - (int)((m.nowMs - m.lastPingMs) / 1000);
      if (m.lastPingMs && moved < 75) sprintf(v[3], "%d m", (int)(75 - moved)); else if (left > 0) sprintf(v[3], "%ds", left); else strcpy(v[3], "soon");
    }
    const char* L[4] = {"Pings", "Heard", "Best SNR", "Next ping"};
    for (int i = 0; i < 4; i++) {
      int x0 = i * W / 4, x1 = (i + 1) * W / 4;
      if (i) g.drawFastVLine(x0, y + 6, strip - 11, LINE);
      txt((x0 + x1) / 2, y + 8, L[i], F11, DIM, 1);
      txt((x0 + x1) / 2, y + strip - 10, v[i], W >= 320 ? F16B : F14B, i == 1 ? GREEN : TXT, 1, x1 - x0 - 4);
    }
  }
}

// ---------- theme ----------
void MMView::drawTheme() {
  title("Theme", 26);
  const int x = 5, cols = PORTRAIT ? 1 : 2, gap = 4, cw = (W - 10 - gap * (cols - 1)) / cols, y0 = 54;
  const int rows = (N_THEMES + cols - 1) / cols, rh = ((TABY - 4 - y0) / rows - gap) > 46 ? 46 : (TABY - 4 - y0) / rows - gap;
  for (int i = 0; i < N_THEMES; i++) {
    const MMTheme& t = THEMES[i];
    int xx = x + (i % cols) * (cw + gap), yy = y0 + (i / cols) * (rh + gap);
    bool on = i == s_theme;
    rect(xx, yy, cw, rh, CARD, on ? ACC : LINE, 6);
    if (on) g.drawRoundRect(xx + 1, yy + 1, cw - 2, rh - 2, 5, ACC);
    // that theme's own colors: background, card, accent
    const int sw[3] = {0, 1, 6};
    for (int k = 0; k < 3; k++) rect(xx + 7 + k * 9, yy + 7, 8, rh - 14, HEX(t.c[sw[k]]), LINE, 2);
    txt(xx + 40, yy + rh / 2 - (rh >= 40 ? 7 : 0), t.name, F16B, on ? ACC : TXT, 0, cw - 46);
    if (rh >= 40) txt(xx + 40, yy + rh / 2 + 9, t.desc, F11, DIM, 0, cw - 46);
    hit(H_THEME, i, xx, yy, cw, rh);
  }
}

// nearest ping to a tap on the map (within 14 px), from the last drawn map
bool MMView::pickPing(int tx, int ty) {
  const int cx = W / 2, cy = (MAP_TOP + MAP_BOT) / 2 + 6;
  float coslat = __builtin_cosf(mapLat / 1e6f * 0.0174533f), best = 14 * 14;
  bool found = false;
  auto test = [&](int32_t la, int32_t lo, uint32_t ts, uint8_t heard, int8_t snr4) {
    float x = cx + (lo - mapLon) / 1e6f * 111320.0f * coslat / mapMpp, y = cy - (la - mapLat) / 1e6f * 110540.0f / mapMpp;
    float d = (x - tx) * (x - tx) + (y - ty) * (y - ty);
    if (d < best) { best = d; found = true; selLat = la; selLon = lo; selTs = ts; selHeard = heard; selSnr4 = snr4; }
  };
  if (m.hist && m.nHist) { for (int i = 0; i < m.nHist; i++) { const MMHist& h = m.hist[i]; if (!(h.flags & 1)) test(h.lat, h.lon, h.ts, h.heard, h.bestSnr4); } }
  else for (int i = 0; i < m.nPings; i++) { MMPing& q = m.ping(i); test(q.lat, q.lon, q.ts, q.heard, q.bestSnr4); }
  if (found) pingSel = true;
  return found;
}

// a person's pin (shared location / tracked contact) near a tap: the pin's head sits 9 px above the spot
bool MMView::pickPerson(int tx, int ty) {
  const int cx = W / 2, cy = (MAP_TOP + MAP_BOT) / 2 + 6;
  float coslat = __builtin_cosf(mapLat / 1e6f * 0.0174533f), best = 16 * 16;
  int found = -1;
  for (int i = 0; i < m.nWhere; i++) {
    const MMWhere& w = m.where[i]; if (!w.ms) continue;
    float x = cx + (w.lon - mapLon) / 1e6f * 111320.0f * coslat / mapMpp, y = cy - (w.lat - mapLat) / 1e6f * 110540.0f / mapMpp - 9;
    float d = (x - tx) * (x - tx) + (y - ty) * (y - ty);
    if (d < best) { best = d; found = i; }
  }
  if (found < 0) return false;
  memcpy(personKey, m.where[found].key, 6); personSel = true;
  return true;
}

// a repeater or room pin: open its contact page
bool MMView::pickPlace(int tx, int ty) {
  const int cx = W / 2, cy = (MAP_TOP + MAP_BOT) / 2 + 6;
  float coslat = __builtin_cosf(mapLat / 1e6f * 0.0174533f), best = 15 * 15;
  int found = -1;
  for (int i = 0; i < m.nPlaces; i++) {
    const MMPlace& p = m.places[i];
    float x = cx + (p.lon - mapLon) / 1e6f * 111320.0f * coslat / mapMpp, y = cy - (p.lat - mapLat) / 1e6f * 110540.0f / mapMpp;
    float d = (x - tx) * (x - tx) + (y - ty) * (y - ty);
    if (d < best) { best = d; found = i; }
  }
  if (found < 0) return false;
  openInfo(m.places[found].key);
  return true;
}

// ---------- map settings ----------
void MMView::drawMapSet() {
  title("Map settings", 26);
  if (PORTRAIT) iconBtn(H_CLEARPINGS, 0, W - 29, 26, "trash");   // start the coverage map over (asks twice)
  else { int bw = textW("Delete all", F12B) + 30; btn(H_CLEARPINGS, 0, W - 5 - bw, 26, bw, 24, "Delete all", false, "trash", F12B, RED); }
  char b[24];
  const int rh = PORTRAIT ? 57 : 38;
  int y = 53;
  snprintf(b, sizeof(b), "%.2f mi", MM_SPREAD_MI[s.spreadIdx]);
  slider(H_SL_SPREAD, 7, y, W - 14, s.spreadIdx / (float)(MM_N_SPREAD - 1), "Coverage spread", b, rh); y += rh;
  if (MM_JOIN_MI[s.joinIdx] > 0) snprintf(b, sizeof(b), "%.2f mi", MM_JOIN_MI[s.joinIdx]); else strcpy(b, "off");
  slider(H_SL_JOIN, 7, y, W - 14, s.joinIdx / (float)(MM_N_JOIN - 1), "Join back-to-back pings", b, rh); y += rh;
  if (s.spotKeep) snprintf(b, sizeof(b), "%d newest", s.spotKeep); else strcpy(b, "no limit");
  slider(H_SL_KEEP, 7, y, W - 14, s.spotKeep / 10.0f, "Pings kept per spot", b, rh); y += rh;
  snprintf(b, sizeof(b), "%d ft", MM_SPOT_FT[s.spotIdx]);
  slider(H_SL_SPOT, 7, y, W - 14, s.spotIdx / (float)(MM_N_SPOT - 1), "Spot size", b, rh);
}

// ---------- custom radio ----------
static const float FMIN = 863.0f, FMAX = 928.0f;
void MMView::drawRadioCustom() {
  title("Custom radio", 26);
  const int x = 6, cw = W - 12;
  int y = 53;
  char b[24];
  const char* labs[4] = {"Frequency", "Bandwidth", "Spreading factor", "Coding rate"};
  for (int i = 0; i < 4; i++) {
    if (i == 0) snprintf(b, sizeof(b), "%.3f MHz", suFreq);
    else if (i == 1) snprintf(b, sizeof(b), "%g kHz", MM_BW[suBwI]);
    else if (i == 2) snprintf(b, sizeof(b), "SF%d", suSf);
    else snprintf(b, sizeof(b), "4/%d", suCr);
    int v, vw, yy, rh;
    if (PORTRAIT) { txt(x, y + 7, labs[i], F14B, TXT, 0); v = x; vw = cw; yy = y + 16; rh = 49; }
    else { txt(x, y + 13, labs[i], F14B, TXT, 0, 135); v = x + 139; vw = cw - 139; yy = y; rh = 31; }
    iconBtn(H_STEP, -(i + 1), v, yy, "left", 24, 26);
    rect(v + 27, yy, vw - 54, 26, CARD, LINE, 5);
    txt(v + vw / 2, yy + 13, b, F16B, TXT, 1, vw - 60);
    iconBtn(H_STEP, i + 1, v + vw - 24, yy, "right", 24, 26);
    y += rh;
  }
  btn(H_APPLYCUSTOM, 0, x, TABY - 28, cw, 26, "Apply", true, nullptr, F16B);
}

// ---------- radio setup ----------
void MMView::openSetup() {
  setupTab = 0;
  suPower = m.txPower; suHash = m.hashMode + 1;
  suFreq = m.freq > 100 ? m.freq : 910.525f; suSf = m.sf >= 7 && m.sf <= 12 ? m.sf : 7; suCr = m.cr >= 5 && m.cr <= 8 ? m.cr : 5;
  suBwI = 0; for (int i = 0; i < 4; i++) if (fabsf(m.bw - MM_BW[i]) < 1) suBwI = i;
  bool usa = fabsf(m.freq - 910.525f) < 0.002f && fabsf(m.bw - 62.5f) < 1 && m.sf == 7 && m.cr == 5;
  suPreset = usa ? 0 : 1;
  if (suPower < 1) suPower = 1;
  if (suPower > 22) suPower = 22;
  screen = SCR_SETUP;
}
// Settings: back, then the tabs in the header row
void MMView::drawSetup() {
  icon("left", 5, 31, ACC); hit(H_BACK, 0, 0, 24, 26, 30);
  { static const char* const T[6] = {"Radio", "Contacts", "Chat", "Phone", "Backup", "Keyboard"};
    const int NT = hwNav ? 6 : 5;   // Keyboard: T-Deck only
    if (setupTab >= NT) setupTab = 0;
    const int sx = 27, sw = W - 32, h = 26;
    const int rows = (PORTRAIT || NT == 6) ? 2 : 1;   // two rows (3 + 3) when they wouldn't fit in one
    for (int r = 0; r < rows; r++) rect(sx, 27 + r * 28, sw, h, SECOND, LINE, 8);
    for (int i = 0; i < NT; i++) {
      const int r = rows == 2 && i >= 3 ? 1 : 0, k = rows == 2 ? (r ? i - 3 : i) : i, n = rows == 2 ? (r ? NT - 3 : 3) : NT, y0 = 27 + r * 28;
      int a = sx + k * sw / n, b = sx + (k + 1) * sw / n; bool on = i == setupTab;
      if (on) rect(a + 1, y0 + 1, b - a - 2, h - 2, ACC, -1, 7);
      const AAFont* f = on ? F12B : F12; if (textW(T[i], f) > b - a - 4) f = on ? F11B : F11;
      txt((a + b) / 2, y0 + h / 2, T[i], f, on ? CARD : TXT, 1, b - a - 3);
      hit(H_SETTAB, i, a, y0, b - a, h, true, true);
    } }
  if (setupTab == 1) { drawSetupMesh(); return; }    // Contacts
  if (setupTab == 2) { drawSetupSound(); return; }   // Chat
  if (setupTab == 3) { drawSetupPhone(); return; }
  if (setupTab == 4) { drawSetupBackup(); return; }
  if (setupTab == 5) { drawSetupKeys(); return; }
  const int x = 6, cw = W - 12;
  int y = (PORTRAIT || hwNav) ? 85 : 57;
  char pw[32]; snprintf(pw, sizeof(pw), "%d (~%d dBm)", suPower, suPower + 12 > 30 ? 30 : suPower + 12);
  {
    const int lw = PORTRAIT ? 66 : 82, v = x + lw, vw = cw - lw;
    txt(x, y + 13, "Name", PORTRAIT ? F12B : F14B, TXT, 0); input(H_NAME, v, y, vw, 25, m.nodeName, "Radio name"); y += 28;
    txt(x, y + 13, "Region", PORTRAIT ? F12B : F14B, TXT, 0);
    int a = (vw - 4) / 2;
    btn(H_REGION, 0, v, y, a, 25, "USA/Canada", suPreset == 0, nullptr, PORTRAIT ? F11B : F12B);
    btn(H_REGION, 1, v + a + 4, y, vw - a - 4, 25, "Custom >", suPreset == 1, nullptr, PORTRAIT ? F11B : F12B); y += 28;
    slider(H_SL_POWER, x, y, cw, (suPower - 1) / 21.0f, "Power level", pw, 38); y += 39;
    txt(x, y + 12, "Path hash", PORTRAIT ? F12B : F14B, TXT, 0);
    int bw = (vw - 6) / 3;
    for (int i = 0; i < 3; i++) { char hb[12]; sprintf(hb, "%d byte%s", i + 1, i ? "s" : ""); btn(H_HASH, i + 1, v + i * (bw + 3), y, bw, 24, hb, suHash == i + 1, nullptr, F12B); }
  }
  btn(H_APPLY, 0, x, y + 30 > TABY - 28 ? y + 30 : TABY - 28, cw, 26, "Apply", true, nullptr, F16B);   // under the last row (the page scrolls)
}
void MMView::drawSetupKeys() {   // T-Deck keyboard: on-screen keys, light
  const int x = 6, cw = W - 12; int y = (PORTRAIT || hwNav) ? 86 : 58;
  txt(x, y + 6, "On-screen keyboard", F14B, TXT, 0); y += 15;
  const int bw = (cw - 4) / 2;
  btn(H_OSK, 0, x, y, bw, 26, "On", s.osk, nullptr, F14B);
  btn(H_OSK, 1, x + bw + 4, y, cw - bw - 4, 26, "Keyboard only", !s.osk, nullptr, F14B); y += 30;
  { char ln[3][64]; int nl = wrap(s.osk ? "Tap a text box: the on-screen keys come up. You can still type on the keyboard." : "Tap a text box, then type on the keyboard. Enter sends, Esc cancels.", cw, F11, ln, 3);
    for (int k = 0; k < nl; k++) txt(x, y + 6 + k * 14, ln[k], F11, DIM, 0, cw); y += nl * 14 + 10; }
  txt(x, y + 6, "Keyboard light", F14B, TXT, 0); y += 15;
  static const char* const KL[3] = {"On", "Off", "When typing"}, * const KLP[3] = {"On", "Off", "Typing"};
  const int gap = 4, w3 = (cw - 2 * gap) / 3;
  for (int i = 0; i < 3; i++) btn(H_KBLIGHT, i, x + i * (w3 + gap), y, i == 2 ? cw - 2 * (w3 + gap) : w3, 26, PORTRAIT ? KLP[i] : KL[i], s.kbLight == i, nullptr, F14B);
  y += 30;
  txt(x, y + 6, PORTRAIT ? "Typing: on with a key, off after 10 s." : "When typing: on with a key press, off after 10 s.", F11, DIM, 0, cw); y += 16;
  txt(x, y + 6, "Alt+B also turns it on or off.", F11, DIM, 0, cw);
}
// Typing without the on-screen keyboard: what you're typing, big, and Cancel / Send
void MMView::drawTyping() {
  const char* what = kbSearch || kbCSearch ? "Search" : kbName ? "Radio name" : kbPass ? "Password" : kbCli ? "Command" : kbChan ? "Join a channel" : kbAddKey ? "Their code" : kbAddName ? "Contact name" : kbScope ? "Region" : kbPin ? "Phone PIN" : nullptr;
  char ttl[48];
  if (what) snprintf(ttl, sizeof(ttl), "%s", what);
  else if (thDM) { const char* n = "Message"; for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, thKey, 6)) n = m.contacts[i].name; snprintf(ttl, sizeof(ttl), "To %s", n); }
  else { const char* n = m.chanName(thCh); snprintf(ttl, sizeof(ttl), (n[0] == '#' || !strcmp(n, "Public")) ? "To %s" : "To #%s", n); }
  g.fillRect(0, 0, W, TOP, CARD); g.drawFastHLine(0, TOP - 1, W, LINE);
  icon("left", 5, 4, ACC); hit(H_KBCANCEL, 0, 0, 0, 30, TOP);
  txt(28, TOP / 2, ttl, F14B, TXT, 0, W - 80);
  const int maxLen = (kbSearch || kbCSearch) ? 22 : (kbName || kbChan || kbPass || kbAddName || kbScope || kbPin) ? 30 : kbCli ? 38 : 120;
  char cnt[12]; sprintf(cnt, "%d left", maxLen - kbLen); txt(W - 8, TOP / 2, cnt, F11, kbLen > maxLen - 10 ? ORANGE : DIM, 2);
  // the text box
  const int bx = 5, by = TOP + 6, bw = W - 10, bh = H - TOP - 6 - 44;
  rect(bx, by, bw, bh, CARD, ACC, 8);
  char shown[MM_TEXT_LEN];
  if (kbPass) { int k = 0; for (; k < kbLen && k < MM_TEXT_LEN - 1; k++) shown[k] = '*'; shown[k] = 0; } else strcpy(shown, kb);
  char lines[8][64]; int n = kbLen ? wrap(shown, bw - 20, F16, lines, 8) : 0;
  const int lh = 20, maxLines = (bh - 14) / lh; int first = n > maxLines ? n - maxLines : 0;
  for (int k = first; k < n; k++) txt(bx + 10, by + 16 + (k - first) * lh, lines[k], F16, TXT, 0, bw - 20);
  int cl = n ? n - 1 - first : 0, cx = bx + 10 + (n ? textW(lines[n - 1], F16) + 1 : 0);
  if ((m.nowMs / 500) % 2 == 0) g.fillRect(cx, by + 7 + cl * lh, 2, 18, ACC);   // blinking cursor
  if (!kbLen) txt(bx + 16, by + 16, "Type on the keyboard", F16, DIM, 0, bw - 26);
  // bottom: hint and buttons
  const int yb = H - 38, w2 = (W - 14) / 2;
  btn(H_KBCANCEL, 0, 5, yb, w2, 32, "Cancel", false, nullptr, F16B);
  const char* go = kbName ? "Save" : kbChan ? "Join" : kbPass ? "Log in" : (kbSearch || kbCSearch) ? "Search" : (kbScope || kbPin || kbAddName) ? "Save" : kbAddKey ? "Next" : "Send";
  btn(H_KBSEND, 0, 9 + w2, yb, W - 14 - w2, 32, go, true, nullptr, F16B, kbLen || kbScope || kbPin || kbCSearch ? -1 : DIM);
}
void MMView::drawSetupMesh() {
  const int x = 6, cw = W - 12; int y = (PORTRAIT || hwNav) ? 86 : 58;
  txt(x, y + 6, "Auto-add new contacts", F14B, TXT, 0);
  txt(x + cw, y + 6, m.autoAdd ? "" : "Off: add by hand", F11, DIM, 2); y += 15;
  static const char* const K[4] = {"People", "Repeaters", "Rooms", "Sensors"};
  if (PORTRAIT) { const int bw = (cw - 3) / 2; for (int i = 0; i < 4; i++) { bool on = m.autoAdd & (1 << i); btn(H_AUTOADD, i, x + (i % 2) * (bw + 3), y + (i / 2) * 28, bw, 25, K[i], on, nullptr, F12B); } y += 28; }
  else { const int bw = (cw - 9) / 4; for (int i = 0; i < 4; i++) { bool on = m.autoAdd & (1 << i); btn(H_AUTOADD, i, x + i * (bw + 3), y, bw, 25, K[i], on, nullptr, F12B); } }
  y += PORTRAIT ? 36 : 31;
  txt(x, y + 6, "Location in my adverts", F14B, TXT, 0, cw - 50);
  txt(x, y + 21, m.advLoc ? "Others see where you are" : "Your position stays private", F11, DIM, 0, cw - 50);
  { int tx = x + cw - 40; rect(tx, y + 3, 40, 20, m.advLoc ? ACC : SECOND, LINE, 10); g.fillCircle(m.advLoc ? tx + 30 : tx + 10, y + 13, 7, m.advLoc ? CARD : DIM); hit(H_ADVLOC, 0, x, y, cw, 28); }
}
void MMView::drawSetupPhone() {
  const int x = 6, cw = W - 12; int y = (PORTRAIT || hwNav) ? 88 : 60;
  txt(x, y + 6, "Bluetooth pairing PIN", F14B, TXT, 0); y += 16;
  const int a = (cw - 4) / 2;
  btn(H_PINMODE, 0, x, y, a, 26, "New each restart", !m.pinFixed, nullptr, F12B);
  btn(H_PINMODE, 1, x + a + 4, y, cw - a - 4, 26, "Fixed", m.pinFixed, nullptr, F12B);
  y += 34;
  rect(x, y, cw, 44, CARD, LINE, 8);
  char pin[16]; snprintf(pin, sizeof(pin), "%06u", (unsigned)(m.pinFixed ? m.fixedPin : m.blePin));
  txt(x + 10, y + 22, m.pinFixed ? "Your PIN" : "PIN right now", F12, DIM, 0);
  txt(x + cw - (m.pinFixed ? 84 : 10), y + 22, pin, F22B, ACC, 2);
  if (m.pinFixed) btn(H_PINSET, 0, x + cw - 74, y + 10, 66, 24, "Change", false, nullptr, F12B);
  y += 52;
  { char ln[3][64]; int nl = wrap(m.pinFixed ? "Type this on your phone when it asks to pair." : "Changes every time the radio restarts. Phones that are already paired stay paired.", cw, F11, ln, 3);
    for (int k = 0; k < nl; k++) txt(x, y + 6 + k * 14, ln[k], F11, DIM, 0, cw); }
}
void MMView::drawSetupSound() {   // the Chat tab: message sound, and where your messages flood
  const int x = 6, cw = W - 12; int y = (PORTRAIT || hwNav) ? 86 : 58;
  txt(x, y + 6, PORTRAIT ? "Message sound" : "New message sound", F14B, TXT, 0, cw - 106);
  txt(x, y + 21, m.alertOn ? (PORTRAIT ? "A short chime" : "A short chime for new messages") : "Silent", F11, DIM, 0, cw - 106);
  btn(H_ALERTTEST, 0, x + cw - 102, y + 2, 54, 24, "Play", false, nullptr, F12B, m.alertOn ? -1 : DIM);
  { int tx = x + cw - 40; rect(tx, y + 4, 40, 20, m.alertOn ? ACC : SECOND, LINE, 10); g.fillCircle(m.alertOn ? tx + 30 : tx + 10, y + 14, 7, m.alertOn ? CARD : DIM); hit(H_ALERT, 0, x + cw - 44, y, 44, 28); }
  y += 34;
  char vb[8]; snprintf(vb, sizeof(vb), "%d", m.alertVol);
  slider(H_SL_VOL, x, y, cw, (m.alertVol - 1) / 9.0f, "Volume", vb, PORTRAIT ? 52 : 40); y += PORTRAIT ? 58 : 46;
  txt(x, y + 6, PORTRAIT ? "Region" : "Region (flood scope)", F14B, TXT, 0, cw - 96);
  txt(x, y + 21, m.scopeName[0] ? "Floods stay inside it" : (PORTRAIT ? "Everywhere (normal)" : "Floods go everywhere (normal)"), F11, DIM, 0, cw - 96);
  btn(H_SCOPE, 0, x + cw - 90, y + 2, 90, 24, m.scopeName[0] ? m.scopeName : "None >", m.scopeName[0], nullptr, F12B);
  if (PORTRAIT) { char ln[2][64]; int nl = wrap("Regions only work if your repeaters are set up for them. Ask your local mesh first.", cw, F11, ln, 2); for (int k = 0; k < nl; k++) txt(x, y + 44 + k * 13, ln[k], F11, DIM, 0, cw); }
}
void MMView::drawSetupBackup() {
  const int x = 6, cw = W - 12; int y = (PORTRAIT || hwNav) ? 86 : 58;
  txt(x, y + 6, "Your radio's identity (key)", F14B, TXT, 0); y += 16;
  { char ln[4][64]; int nl = wrap("It's who you are on the mesh. Save it before a full install, then restore it so friends don't have to re-add you.", cw, F11, ln, 4);
    for (int k = 0; k < nl; k++) { txt(x, y + 6, ln[k], F11, DIM, 0, cw); y += 13; } y += 7; }
  const uint16_t dc = m.sdOk ? -1 : DIM;
  if (PORTRAIT) {
    btn(H_KEYSAVE, 0, x, y, cw, 27, "Save key to SD card", true, nullptr, F14B, m.sdOk ? -1 : DIM); y += 32;
    btn(H_KEYLOAD, 0, x, y, cw, 27, "Restore key from SD card", false, nullptr, F14B, m.sdOk ? -1 : DIM); y += 34;
  } else {   // side by side, so the note under them fits
    const int a = (cw - 4) / 2;
    btn(H_KEYSAVE, 0, x, y, a, 27, "Save to SD card", true, nullptr, F14B, m.sdOk ? -1 : DIM);
    btn(H_KEYLOAD, 0, x + a + 4, y, cw - a - 4, 27, "Restore from SD", false, nullptr, F14B, m.sdOk ? -1 : DIM); y += 33;
  }
  (void)dc;
  txt(x, y + 6, !m.sdOk ? "No SD card: put one in to save or restore" : m.keySaved[0] ? m.keySaved : "Not saved yet", F11, m.sdOk ? (m.keySaved[0] ? GREEN : ORANGE) : ORANGE, 0, cw);
  { char ln[3][64]; int nl = wrap("File: meshscout-key.bin. Keep it safe: anyone with it can be you on the mesh.", cw, F11, ln, 3);
    for (int k = 0; k < nl; k++) txt(x, y + 22 + k * 13, ln[k], F11, DIM, 0, cw); }
}

// ---------- keyboard ----------
struct KKey { const char* lab; int w; };
static const KKey R0L[] = {{"q",32},{"w",32},{"e",32},{"r",32},{"t",32},{"y",32},{"u",32},{"i",32},{"o",32},{"p",32},{0,0}};
static const KKey R1L[] = {{"",16},{"a",32},{"s",32},{"d",32},{"f",32},{"g",32},{"h",32},{"j",32},{"k",32},{"l",32},{0,0}};
static const KKey R2L[] = {{"SHIFT",48},{"z",32},{"x",32},{"c",32},{"v",32},{"b",32},{"n",32},{"m",32},{"DEL",48},{0,0}};
static const KKey R3L[] = {{"CANCEL",56},{"123",48},{",",32},{"SPACE",104},{".",32},{"SEND",48},{0,0}};
static const KKey R0S[] = {{"1",32},{"2",32},{"3",32},{"4",32},{"5",32},{"6",32},{"7",32},{"8",32},{"9",32},{"0",32},{0,0}};
static const KKey R1S[] = {{"",16},{"@",32},{"#",32},{"$",32},{"&",32},{"*",32},{"-",32},{"+",32},{"(",32},{")",32},{0,0}};
static const KKey R2S[] = {{"ABC",48},{"!",32},{"?",32},{"'",32},{"\"",32},{":",32},{";",32},{"/",32},{"DEL",48},{0,0}};
static const KKey R3S[] = {{"CANCEL",56},{"ABC",48},{",",32},{"SPACE",104},{".",32},{"SEND",48},{0,0}};

const char* MMView::keyAt(int x, int y, int& kx, int& kw, int& row) {
  row = (y - KB_TOP) / KB_ROWH;
  if (y < KB_TOP || row < 0 || row > 3) return nullptr;
  const KKey* rows[4] = {sym ? R0S : R0L, sym ? R1S : R1L, sym ? R2S : R2L, sym ? R3S : R3L};
  int cx = 0;
  for (const KKey* k = rows[row]; k->lab; k++) {
    int w = KW(k->w);
    if (x >= cx && x < cx + w) { kx = cx; kw = w; return k->lab[0] ? k->lab : nullptr; }
    cx += w;
  }
  return nullptr;
}

void MMView::drawKeyboard() {
  if (hwNav && !s.osk) { drawTyping(); return; }
  g.fillRect(0, 0, W, KB_TOP, BAR);
  g.fillRoundRect(4, 4, W - 8, KB_TOP - 8, 10, CARD);
  int maxLines = (KB_TOP - 16) / 18; if (maxLines < 1) maxLines = 1;
  int maxLen = (kbSearch || kbCSearch) ? 22 : (kbName || kbChan || kbPass || kbAddName || kbScope || kbPin) ? 30 : kbCli ? 38 : 120;
  if (kbLen == 0) {
    char ph[48];
    if (kbSearch) strcpy(ph, "Search contacts");
    else if (kbName) strcpy(ph, "Radio name");
    else if (kbPass) strcpy(ph, "Repeater password");
    else if (kbCli) strcpy(ph, "Command, like ver");
    else if (kbChan) strcpy(ph, "#channel name");
    else if (kbAddKey) strcpy(ph, "Their code (64 letters/numbers)");
    else if (kbAddName) strcpy(ph, "Name for this contact");
    else if (kbScope) strcpy(ph, "Region name (empty = none)");
    else if (kbPin) strcpy(ph, "6-digit PIN");
    else if (kbCSearch) strcpy(ph, "Search contacts");
    else if (thDM) strcpy(ph, "Direct message");
    else { const char* n = m.chanName(thCh); snprintf(ph, sizeof(ph), (n[0] == '#' || !strcmp(n, "Public")) ? "To %s" : "To #%s", n); }
    text(14, 30, ph, DIM, F9);
    g.fillRect(14, 15, 2, 19, ACC);
  } else {
    char lines[8][64];
    char shown[MM_TEXT_LEN];
    if (kbPass) { int k = 0; for (; k < kbLen && k < MM_TEXT_LEN - 1; k++) shown[k] = '*'; shown[k] = 0; }   // hide passwords
    else strcpy(shown, kb);
    int n = wrap(shown, W - 34, F9, lines, 8);
    int first = n > maxLines ? n - maxLines : 0;
    for (int k = first; k < n; k++) text(14, 30 + (k - first) * 18, lines[k], TXT, F9);
    int last = n - 1 - first;
    g.fillRect(14 + textW(lines[n - 1], F9) + 1, 15 + last * 18, 2, 19, ACC);
  }
  char cnt[12]; sprintf(cnt, "%d", maxLen - kbLen);
  text(W - 12 - textW(cnt, SMALL), 13, cnt, kbLen > maxLen - 10 ? ORANGE : DIM, SMALL);

  const KKey* rows[4] = {sym ? R0S : R0L, sym ? R1S : R1L, sym ? R2S : R2L, sym ? R3S : R3L};
  bool hot = m.nowMs - pressMs < 150;
  for (int r = 0; r < 4; r++) {
    int x = 0, y = KB_TOP + r * KB_ROWH;
    for (const KKey* k = rows[r]; k->lab; k++) {
      int kw = KW(k->w);
      if (k->lab[0]) {
        bool special = strlen(k->lab) > 1;
        bool pressed = hot && pressX >= x && pressX < x + kw && pressY >= y && pressY < y + KB_ROWH;
        uint16_t bg = special ? CARD : CARD2, fg = TXT;
        const char* lab = k->lab;
        char one[2] = {0, 0};
        if (!strcmp(lab, "SEND")) { bg = kbLen ? ACC : CARD; fg = kbLen ? BAR : DIM; lab = kbName ? "Save" : kbChan ? "Join" : kbPass ? "Log in" : "Send"; }
        else if (!strcmp(lab, "CANCEL")) { lab = "Back"; fg = DIM; }
        else if (!strcmp(lab, "SPACE")) lab = "space";
        else if (!strcmp(lab, "DEL")) lab = "<x";
        else if (!strcmp(lab, "SHIFT")) { lab = "^"; if (shift) { bg = PURPLE; } }
        else if (!special && shift && !sym && lab[0] >= 'a' && lab[0] <= 'z') { one[0] = lab[0] - 32; lab = one; }
        if (pressed) bg = MMFrameBuffer::mix(bg, TXT, 110);
        g.fillRoundRect(x + 2, y + 3, kw - 4, KB_ROWH - 6, 8, bg);
        const AAFont* f = special ? (PORTRAIT ? SMALL : B9) : B12;
        if (!strcmp(k->lab, "SPACE")) f = F9;
        if (textW(lab, f) > kw - 5) f = special ? SMALL : B9;
        textCenter(x + kw / 2, y + KB_ROWH / 2 + (f == B12 ? 8 : f ? 6 : 4), lab, fg, f);
      }
      x += kw;
    }
  }
}

// ---------- calibration ----------
void MMView::drawCal() {
  textCenter(W / 2, H / 2 - 20, "Touch setup", TXT, B12);
  char b[40]; sprintf(b, "Tap the center of the target (%d of 3)", calStep + 1);
  textCenter(W / 2, H / 2 + 4, b, DIM, PORTRAIT ? SMALL : F9);
  textCenter(W / 2, H / 2 + 26, "Use a fingernail or stylus", DIM, SMALL);
  int x, y; calTarget(calStep, x, y);
  g.drawCircle(x, y, 14, PINK); g.drawCircle(x, y, 9, PINK);
  g.fillCircle(x, y, 3, TXT);
  g.drawFastHLine(x - 20, y, 41, PINK); g.drawFastVLine(x, y - 20, 41, PINK);
}

// ---------- input ----------
void MMView::toggleFollow() {
  mapFollow = !mapFollow; panMs = 0;
  if (mapFollow) mapSet = false;                    // jump back to me on the next frame
  toast(mapFollow ? "Centered on you" : "Map unlocked: drag to move", 1500);
}

// Pages that scroll as a whole (everything except the map, chats, keyboard and screens with their own list)
bool MMView::pageScroll() const {
  switch (screen) {
    case SCR_HOME: case SCR_TOOLS: case SCR_SETUP: case SCR_NEWCHAT: case SCR_THEME: case SCR_MAPSET: case SCR_RADIOCUSTOM:
    case SCR_DISPLAY: case SCR_QR: case SCR_CONTROLS: case SCR_CLOCK: case SCR_CLEARPINGS: case SCR_NODEINFO: case SCR_ROTATE:
    case SCR_DELCONTACT: case SCR_SWITCHFW: case SCR_ABOUT: case SCR_ADDMENU: return true;
    case SCR_REPEATER: return m.rep.state != 2 || m.rep.tab != 1;   // the Neighbors tab has its own list
    default: return false;
  }
}
void MMView::drag(int dy, int dx) {
  if (screen == SCR_MAP) {
    if (!mapSet || mapMpp <= 0) return;
    mapFollow = false; panMs = m.nowMs ? m.nowMs : 1;
    float cl = __builtin_cosf(mapLat / 1e6f * 0.0174533f); if (cl < 0.05f) cl = 0.05f;
    double la = mapLat + (double)dy * mapMpp / 110540.0 * 1e6, lo = mapLon - (double)dx * mapMpp / (111320.0 * cl) * 1e6;
    mapLat = (int32_t)(la > 84e6 ? 84e6 : la < -84e6 ? -84e6 : la);
    mapLon = (int32_t)(lo > 179.9e6 ? 179.9e6 : lo < -179.9e6 ? -179.9e6 : lo);
    return;
  }
  if (screen == SCR_THREAD) scroll[SCR_THREAD] += dy;          // drag down = older
  else if (screen == SCR_CHATS || screen == SCR_NODES || screen == SCR_CONTACTS || screen == SCR_REPEATER || screen == SCR_PINGTARGET || pageScroll()) scroll[screen] -= dy;   // lists and scrolling pages
}

// Remember where you've been: arriving somewhere already in the history steps back to it; otherwise the
// screen you left is added (unless it was an in-between step like the keyboard or a confirm page).
void MMView::navTrack() {
  NavEnt cur = navNow();
  if (navCur.scr != 255 && navSame(cur, navCur)) return;
  if (!navBacking && navCur.scr != 255) {
    int found = -1;
    for (int i = nNav - 1; i >= 0 && found < 0; i--) if (navSame(navStack[i], cur)) found = i;
    if (found >= 0) nNav = found;
    else if (!navSkip(navCur.scr)) {
      if (nNav == 12) { memmove(navStack, navStack + 1, sizeof(NavEnt) * 11); nNav = 11; }
      navStack[nNav++] = navCur;
    }
  }
  navCur = cur; navBacking = false;
}
bool MMView::navPop() {
  navTrack();                                  // count a change made since the last frame
  while (nNav > 0) {
    NavEnt e = navStack[--nNav];
    if (navSame(e, navCur)) continue;
    screen = (MMScreen)e.scr;
    if (e.scr == SCR_THREAD) { thDM = e.dm; thCh = e.ch; memcpy(thKey, e.key, 6); }
    memcpy(infoKey, e.info, 6);
    navBacking = true;
    return true;
  }
  return false;
}
void MMView::nextTab() {   // also "back" from a sub-screen
  if (screen == SCR_KEYBOARD || screen == SCR_CAL) return;
  pingSel = false; personSel = false;
  if (screen == SCR_NODES && selMode) { selMode = false; nSel = 0; return; }   // back leaves select mode first
  if (screen >= MM_TABS) {                      // sub-screen: back to where you came from
    if (screen == SCR_REPEATER) { kb[0] = 0; kbLen = 0; kbPass = kbCli = false; }
    if (screen == SCR_THREAD) { locMenu = false; msgInfo = -1; nNav = 0; screen = SCR_CHATS; return; }   // a chat's back always goes to the messages list
    if (navPop()) return;
  }
  if (screen == SCR_THREAD) { screen = SCR_CHATS; return; }
  if (screen == SCR_SETUP || screen == SCR_THEME || screen == SCR_DISPLAY || screen == SCR_QR || screen == SCR_CONTROLS || screen == SCR_ROTATE || screen == SCR_SWITCHFW || screen == SCR_ABOUT) { screen = SCR_TOOLS; return; }
  if (screen == SCR_PINGTARGET) { screen = SCR_MAP; return; }
  if (screen == SCR_CLOCK) { screen = SCR_HOME; return; }
  if (screen == SCR_CLEARPINGS) { screen = SCR_MAPSET; return; }
  if (screen == SCR_MAPSET) { screen = SCR_MAP; return; }
  if (screen == SCR_RADIOCUSTOM) { screen = SCR_SETUP; return; }
  if (screen == SCR_CONTACTS) { screen = SCR_NEWCHAT; return; }
  if (screen == SCR_NEWCHAT) { screen = SCR_CHATS; return; }
  if (screen == SCR_REPEATER) { kb[0] = 0; kbLen = 0; kbPass = kbCli = false; screen = memcmp(infoKey, m.rep.key, 6) ? SCR_NODES : SCR_NODEINFO; return; }
  if (screen == SCR_NODEINFO) { screen = SCR_NODES; return; }
  if (screen == SCR_DELCONTACT) { screen = delMulti ? SCR_NODES : SCR_NODEINFO; delMulti = false; return; }
  if (screen == SCR_ADDMENU) { screen = SCR_NODES; return; }
  screen = (MMScreen)(((int)screen + 1) % MM_TABS);
}
void MMView::prevTab() {
  if (screen == SCR_KEYBOARD || screen == SCR_CAL) return;
  if (screen >= MM_TABS) { nextTab(); return; }
  screen = (MMScreen)(((int)screen + MM_TABS - 1) % MM_TABS);
}

MMAction MMView::kbSubmit() {
  MMAction a;
  if (kbRoom) {   // room password
    kbRoom = false; screen = SCR_THREAD;
    if (!kbLen) return a;
    strcpy(sendBuf, kb); kb[0] = 0; kbLen = 0;
    a.type = ACT_ROOM_LOGIN; memcpy(a.key, thKey, 6); a.text = sendBuf;
    return a;
  }
  if (kbCSearch) { kbCSearch = false; snprintf(cSearch, sizeof(cSearch), "%s", kb); kb[0] = 0; kbLen = 0; screen = SCR_NODES; return a; }
  if (kbScope) {   // region name: empty clears it
    kbScope = false; screen = SCR_SETUP;
    const char* p = kb; while (*p == '#' || *p == ' ') p++;
    snprintf(sendBuf, sizeof(sendBuf), "%s", p); kb[0] = 0; kbLen = 0;
    a.type = ACT_SET_SCOPE; a.text = sendBuf; return a;
  }
  if (kbPin) {   // a fixed 6-digit pairing PIN
    kbPin = false; screen = SCR_SETUP;
    uint32_t v = 0; int nd = 0; for (int i = 0; i < kbLen; i++) if (kb[i] >= '0' && kb[i] <= '9') { v = v * 10 + (kb[i] - '0'); nd++; }
    kb[0] = 0; kbLen = 0;
    if (!nd) return a;
    if (nd != 6 || v < 100000) { toast("The PIN needs 6 digits (not starting with 0)"); return a; }
    a.type = ACT_SET_PIN; a.ts = v; return a;
  }
  if (kbAddKey) {   // step 1: their key, 64 hex characters (spaces ignored)
    char hx[68]; int n = 0;
    for (int i = 0; i < kbLen && n < 64; i++) { char c = kb[i]; if (c == ' ' || c == '-' || c == ':') continue; if (!isxdigit((unsigned char)c)) { n = -1; break; } hx[n++] = tolower(c); }
    if (n != 64) { toast(kbLen ? "That's not a full code (64 letters/numbers)" : "Cancelled"); if (!kbLen) { kbAddKey = false; screen = SCR_ADDMENU; } return a; }
    hx[64] = 0; strcpy(addHex, hx); kbAddKey = false; openKeyboard(KB_ADDNAME); return a;
  }
  if (kbAddName) {   // step 2: what to call them
    kbAddName = false;
    if (!kbLen) { screen = SCR_ADDMENU; return a; }
    snprintf(sendBuf, sizeof(sendBuf), "%s %s", addHex, kb); kb[0] = 0; kbLen = 0;
    a.type = ACT_ADD_BY_KEY; a.text = sendBuf; screen = SCR_NODES; nodesMode = 0;
    return a;
  }
  if (kbSearch) { strncpy(search, kb, sizeof(search) - 1); search[sizeof(search) - 1] = 0; kb[0] = 0; kbLen = 0; kbSearch = false; screen = SCR_CHATS; return a; }
  if (!kbLen) { if (screen == SCR_KEYBOARD) screen = kbName ? SCR_SETUP : kbChan ? SCR_NEWCHAT : (kbPass || kbCli) ? SCR_REPEATER : SCR_THREAD; return a; }
  strcpy(sendBuf, kb);
  if (kbPass || kbCli) {
    a.type = kbPass ? ACT_REP_LOGIN : ACT_REP_CLI; a.text = sendBuf; memcpy(a.key, m.rep.key, 6);
    kb[0] = 0; kbLen = 0; kbPass = kbCli = false; screen = SCR_REPEATER;
    return a;
  }
  if (kbChan) { a.type = ACT_JOIN_HASHTAG; a.text = sendBuf; kb[0] = 0; kbLen = 0; kbChan = false; screen = SCR_CHATS; return a; }
  if (kbName) { a.type = ACT_SET_NAME; a.text = sendBuf; kb[0] = 0; kbLen = 0; kbName = false; screen = SCR_SETUP; return a; }
  a.type = thDM ? ACT_SEND_DM : ACT_SEND_CHAN; a.ch = thCh; memcpy(a.key, thKey, 6); a.text = sendBuf;
  kb[0] = 0; kbLen = 0; shift = true; sym = false;
  screen = SCR_THREAD; scroll[SCR_THREAD] = 0;
  return a;
}
// open the on-screen keyboard (touch screens) for one purpose
void MMView::openKeyboard(int mode, const char* start) {
  kbAddKey = mode == KB_ADDKEY; kbAddName = mode == KB_ADDNAME; kbScope = mode == KB_SCOPE; kbPin = mode == KB_PIN; kbCSearch = mode == KB_CSEARCH;
  kbRoom = mode == KB_ROOM; kbName = mode == KB_NAME; kbChan = mode == KB_CHAN; kbPass = mode == KB_PASS; kbCli = mode == KB_CLI; kbSearch = mode == KB_SEARCH;
  if (start) { strncpy(kb, start, MM_TEXT_LEN - 1); kb[MM_TEXT_LEN - 1] = 0; kbLen = strlen(kb); }
  else if (mode != KB_MSG) { kb[0] = 0; kbLen = 0; }
  shift = mode == KB_MSG && kbLen == 0; sym = false;
  screen = SCR_KEYBOARD;
}
void MMView::openKb(int mode) { openKeyboard(mode == 1 ? KB_PASS : mode == 2 ? KB_CLI : KB_MSG); }

static int kbLimit(bool search, bool small, bool cli) { return search ? 22 : small ? 30 : cli ? 38 : 120; }   // add-by-code uses the 120 limit (a 64-letter key, maybe with spaces)

void MMView::kbCancel() { screen = kbCSearch ? SCR_NODES : (kbScope || kbPin) ? SCR_SETUP : (kbAddKey || kbAddName) ? SCR_ADDMENU : kbSearch ? SCR_CHATS : kbName ? SCR_SETUP : kbChan ? SCR_NEWCHAT : (kbPass || kbCli) ? SCR_REPEATER : SCR_THREAD; kbName = kbChan = kbPass = kbCli = kbSearch = kbRoom = kbCSearch = kbScope = kbPin = kbAddKey = kbAddName = false; kb[0] = 0; kbLen = 0; }
MMAction MMView::key(char c) {
  MMAction a;
  if (screen == SCR_CAL) return a;
  bool printable = c >= 32 && c < 127;
  if (screen != SCR_KEYBOARD) {
    // T-Deck: type straight into the conversation's compose line, the repeater password or its command line
    MMRep& r = m.rep;
    if (screen == SCR_THREAD && thDM && isRoomKey(thKey) && !roomLoggedIn(thKey)) {
      int l = strlen(roomPass);
      if (c == '\r' || c == '\n') { a.type = ACT_ROOM_LOGIN; memcpy(a.key, thKey, 6); strcpy(sendBuf, roomPass); a.text = sendBuf; roomPass[0] = 0; return a; }
      if (c == '\b') { if (l) roomPass[l - 1] = 0; else nextTab(); return a; }
      if (c == 27) { if (l) roomPass[0] = 0; else nextTab(); return a; }
      if (printable && l < (int)sizeof(roomPass) - 1) { roomPass[l] = c; roomPass[l + 1] = 0; }
      return a;
    }
    bool inl = screen == SCR_THREAD || (screen == SCR_REPEATER && r.state != 1 && (r.state != 2 || r.tab == 2));
    if (inl) {
      if (screen == SCR_REPEATER) { bool cli = r.state == 2; if (cli != kbCli) { kb[0] = 0; kbLen = 0; } kbCli = cli; kbPass = !cli; }
      else kbCli = kbPass = false;
      kbName = kbChan = kbSearch = false;
      if (c == '\r' || c == '\n') return kbLen ? kbSubmit() : a;
      if (c == '\b') { if (kbLen) kb[--kbLen] = 0; else nextTab(); return a; }
      if (c == 27) { if (kbLen) { kb[0] = 0; kbLen = 0; } else nextTab(); return a; }
      if (!printable) return a;
      if (kbLen < kbLimit(false, kbPass, kbCli)) { kb[kbLen++] = c; kb[kbLen] = 0; }
      return a;
    }
    if (!printable && screen == SCR_CHATS && chatsMode == 3 && search[0] && (c == '\b' || c == 27)) {
      if (c == 27) search[0] = 0; else search[strlen(search) - 1] = 0;
      return a;
    }
    if (screen == SCR_NODES && (printable || (cSearch[0] && (c == '\b' || c == 27)))) {   // Contacts: type to search
      int l = strlen(cSearch);
      if (c == 27) cSearch[0] = 0; else if (c == '\b') { if (l) cSearch[l - 1] = 0; } else if (l < (int)sizeof(cSearch) - 1) { cSearch[l] = c; cSearch[l + 1] = 0; }
      scroll[SCR_NODES] = 0; return a;
    }
    if (!printable) {
      if ((c == '\b' || c == 27) && screen == SCR_MAP && s_mapBig) { s_mapBig = false; return a; }   // back: leave the big map first
      if (c == '\b' || c == 27) { MMScreen s0 = screen; nextTab(); if (s0 < MM_TABS) screen = s0; }   // back out of sub-screens
      return a;
    }

    return a;
  }
  if (c == '\r' || c == '\n') return kbSubmit();
  if (c == '\b') { if (kbLen) kb[--kbLen] = 0; return a; }
  if (c == 27) { kbCancel(); return a; }
  if (!printable) return a;
  if (kbLen < kbLimit(kbSearch || kbCSearch, kbName || kbChan || kbPass || kbRoom || kbAddName || kbScope || kbPin, kbCli)) { kb[kbLen++] = c; kb[kbLen] = 0; }
  return a;
}

// trackball: up/down moves the highlight through what you can press, left/right along a row
void MMView::ball(int dx, int dy) {
  if (screen == SCR_KEYBOARD || screen == SCR_CAL) return;
  stepRow = 0;
  ballMove(dx, dy);
  if (focus >= 0 && focus < nTgt) { focusId = tgts[focus].id; focusArg = tgts[focus].arg; focusY = tgts[focus].y + tgts[focus].h / 2; } else focusId = 0;
  // the list scrolled to bring the next row in: highlight that row in the same press
  if (stepRow && focusId == H_ROW && focusArg + stepRow >= 0) { focusArg += stepRow; focusY += stepRow * 40; }
}
// Move the highlight to target t (or -1: nothing more that way), keeping a scrolling list in step:
// a row partly out of view is scrolled fully in; past the last visible row the list scrolls one row.
void MMView::goTo(int t, int dy) {
  const bool hasList = listY0 >= 0 && listY1 > listY0;
  const bool canScroll = dy > 0 ? scroll[screen] < maxScroll[screen] : scroll[screen] > 0;
  if (!hasList) { if (t >= 0) focus = t; return; }
  if (t >= 0) {
    const Tgt& c = tgts[t];
    bool inList = c.y + c.h > listY0 && c.y < listY1;
    bool behind = dy > 0 ? c.y + c.h <= listY0 : c.y >= listY1;   // outside the list on the side we're coming from (e.g. tabs above, going down)
    if (behind) { focus = t; return; }
    if (inList) {
      int d = c.y < listY0 ? listY0 - c.y : c.y + c.h > listY1 ? listY1 - (c.y + c.h) : 0;
      if (d) drag(d);
      focus = t; return;
    }
    if (!canScroll) { focus = t; return; }   // the list is at its end: leave it (tabs, the search box above)
  } else if (!canScroll) return;           // nothing more that way: stay put
  int step = focus >= 0 && focus < nTgt ? tgts[focus].h + 4 : 40;   // one row
  drag(dy > 0 ? -step : step);
  stepRow = dy > 0 ? 1 : -1;
}
void MMView::ballMove(int dx, int dy) {

  int fi[MM_MAX_TGT], nf = 0, pos = -1;
  for (int i = 0; i < nTgt; i++) if (tgts[i].focusable) { if (i == focus) pos = nf; fi[nf++] = i; }
  if (dy) {
    if (screen == SCR_MAP && (focus < 0 || tgts[focus].id != H_NAV)) { m.zoom += dy < 0 ? -1 : 1; if (m.zoom < 0) m.zoom = 0; if (m.zoom >= nZoom()) m.zoom = nZoom() - 1; if (dy > 0 && m.zoom >= nZoom() - 1) {} return; }
    if (!hwNav || screen == SCR_THREAD || !nf) { drag(-dy * 28); return; }
    if (s.ballMode == 0) {   // Default: up/down step through the buttons in order, the tab bar left out
      int li[MM_MAX_TGT], nl = 0, lp = -1;
      for (int k = 0; k < nf; k++) if (tgts[fi[k]].id != H_NAV) { if (fi[k] == focus) lp = nl; li[nl++] = fi[k]; }
      if (!nl) { drag(-dy * 28); return; }
      if (lp < 0) { focus = li[dy > 0 ? 0 : nl - 1]; return; }
      int np = lp + (dy > 0 ? 1 : -1);
      goTo(np >= 0 && np < nl ? li[np] : -1, dy);   // stops at the ends; never wraps around
      return;
    }
    if (pos < 0) {   // nothing highlighted yet: start at the top (down) or the last thing above the tabs (up)
      int pick = -1;
      for (int k = 0; k < nf; k++) if (tgts[fi[k]].id != H_NAV) { if (dy > 0) { pick = fi[k]; break; } pick = fi[k]; }
      focus = pick >= 0 ? pick : fi[0];
      return;
    }
    // move to the nearest thing in that direction: straight above/below first, then the closest one off to the side
    const Tgt& f = tgts[focus];
    const bool onNav = f.id == H_NAV;
    const int fcx = f.x + f.w / 2, fcy = f.y + f.h / 2;
    int best = -1; long bestC = 0;
    for (int k = 0; k < nf; k++) {
      const Tgt& t = tgts[fi[k]];
      if (fi[k] == focus || t.id == H_NAV) continue;
      if (t.y + t.h <= 24 || t.y >= TABY) continue;                // scrolled out of view
      int tcy = t.y + t.h / 2, vd = (tcy - fcy) * dy;
      if (vd <= 4) continue;
      bool overlap = t.x < f.x + f.w && t.x + t.w > f.x;
      int hd = overlap ? 0 : abs(t.x + t.w / 2 - fcx);
      long c = (long)vd + 3L * hd + (overlap ? 0 : 40);
      if (best < 0 || c < bestC) { best = fi[k]; bestC = c; }
    }
    if (onNav) { if (best >= 0) focus = best; return; }
    if (best >= 0 || (dy > 0 ? scroll[screen] < maxScroll[screen] : scroll[screen] > 0)) { int f0 = focus, s0 = scroll[screen]; goTo(best, dy); if (focus != f0 || scroll[screen] != s0) return; }
    if (dy > 0 && !onNav) {
      // bottom of the screen: drop onto the tab bar, the tab under the highlight
      int nb = -1, nd = 0;
      for (int k = 0; k < nf; k++) { const Tgt& t = tgts[fi[k]]; if (t.id != H_NAV) continue; int d = abs(t.x + t.w / 2 - fcx); if (nb < 0 || d < nd) { nb = fi[k]; nd = d; } }
      if (nb >= 0) focus = nb;
      return;
    }
    return;
  }
  if (!dx) return;
  // something is highlighted and shares its row: move along that row, and stop at the ends
  if (hwNav && pos >= 0) {
    const Tgt& f = tgts[focus];
    const int fcx = f.x + f.w / 2, fcy = f.y + f.h / 2;
    int best = -1, bestD = 0; bool shared = false;
    for (int k = 0; k < nf; k++) {
      const Tgt& t = tgts[fi[k]];
      if (fi[k] == focus || abs(t.y + t.h / 2 - fcy) > 6) continue;
      shared = true;
      int d = (t.x + t.w / 2 - fcx) * dx;
      if (d > 0 && (best < 0 || d < bestD)) { best = fi[k]; bestD = d; }
    }
    if (best >= 0) { focus = best; Tgt t = tgts[best]; if (t.seg) act(t, t.x + t.w / 2, t.y + t.h / 2); }   // tabs open as you land on them
    if (shared) return;
  }
  if (dx > 0) nextTab(); else prevTab();
}
MMAction MMView::ballClick() {
  if (screen == SCR_CAL) { screen = SCR_HOME; return MMAction(); }
  if (screen == SCR_MAP && (focus < 0 || focus >= nTgt)) { toggleFollow(); return MMAction(); }
  if (focus < 0 || focus >= nTgt) return MMAction();
  Tgt t = tgts[focus];
  return act(t, t.x + t.w / 2, t.y + t.h / 2);
}

MMAction MMView::tap(int x, int y) {
  MMAction a;
  if (screen == SCR_CAL) return a;
  if (screen == SCR_KEYBOARD && !(hwNav && !s.osk)) {
    int kx, kw, row;
    const char* k = keyAt(x, y, kx, kw, row);
    pressX = x; pressY = y; pressMs = m.nowMs;
    if (!k) return a;
    if (!strcmp(k, "CANCEL")) { kbCancel(); return a; }
    if (!strcmp(k, "SEND")) return kbSubmit();
    if (!strcmp(k, "DEL")) { if (kbLen) kb[--kbLen] = 0; if (!kbLen) shift = true; return a; }
    if (!strcmp(k, "SHIFT")) { shift = !shift; return a; }
    if (!strcmp(k, "123")) { sym = true; return a; }
    if (!strcmp(k, "ABC")) { sym = false; return a; }
    char c = !strcmp(k, "SPACE") ? ' ' : k[0];
    if (shift && !sym && c >= 'a' && c <= 'z') c -= 32;
    if (kbLen < kbLimit(kbSearch || kbCSearch, kbName || kbChan || kbPass || kbRoom || kbAddName || kbScope || kbPin, kbCli)) { kb[kbLen++] = c; kb[kbLen] = 0; }
    if (c != ' ') shift = false;
    if (kbRoom) shift = false;
    if (kbChan || kbCli) shift = false;
    if (kbLen >= 2 && (kb[kbLen - 2] == '.' || kb[kbLen - 2] == '?' || kb[kbLen - 2] == '!') && c == ' ') shift = true;
    if (sym && c == ' ') sym = false;
    return a;
  }
  // whatever was drawn last on top wins
  for (int i = nTgt - 1; i >= 0; i--) {
    const Tgt& t = tgts[i];
    if (x >= t.x && x < t.x + t.w && y >= t.y && y < t.y + t.h) { Tgt c = t; return act(c, x, y); }
  }
  if (screen == SCR_MAP && y > MAP_TOP && y < MAP_BOT) {   // empty map: pick the nearest ping, or let go of the one picked
    personSel = false;
    if (mapMpp > 0 && pickPerson(x, y)) pingSel = false;          // a person's pin first, then repeaters / rooms, then pings
    else if (mapMpp > 0 && pickPlace(x, y)) pingSel = false;
    else if (!(mapMpp > 0 && pickPing(x, y))) pingSel = false;
  }
  return a;
}

// what pressing something does (same for a finger and the trackball)
MMAction MMView::act(const Tgt& t, int x, int y) {
  MMAction a;
  const int arg = t.arg;
  MMRep& r = m.rep;
  auto slideIdx = [&](int cur, int n) {               // arrows step, the track jumps to where you touched
    int v = arg ? cur + arg : (int)lroundf((x - t.x) / (float)(t.w > 1 ? t.w : 1) * (n - 1));
    return v < 0 ? 0 : v > n - 1 ? n - 1 : v;
  };
  switch (t.id) {
    case H_NAV: pingSel = false; screen = (MMScreen)arg; scroll[screen] = 0; break;
    case H_BACK: nextTab(); break;
    case H_SEG:
      if (screen == SCR_CHATS) { if (arg != chatsMode) { chatsMode = arg; scroll[SCR_CHATS] = 0; } }
      else if (screen == SCR_NODES) { if (arg != nodesMode) { nodesMode = arg; scroll[SCR_NODES] = 0; } }
      else if (screen == SCR_REPEATER) {
        bool again = r.tab == arg; if (!again) scroll[SCR_REPEATER] = 0;
        r.tab = arg;
        if (arg == 0 && (again || !r.haveStatus) && !r.busy) { a.type = ACT_REP_STATUS; memcpy(a.key, r.key, 6); }   // Status: tap again to refresh
        else if (arg == 1 && !r.haveNeigh && !r.busy) { a.type = ACT_REP_NEIGH; memcpy(a.key, r.key, 6); }
        if (arg != 2) { kbCli = false; kb[0] = 0; kbLen = 0; }
      }
      break;
    case H_ROW:
      if (screen == SCR_HOME) {
        if (arg < 6 && homeRows[arg] >= 0) { MMMsg& mm = m.msg(homeRows[arg]); openConv(mm.ch < 0, mm.ch, mm.key); if (mm.ch < 0 && isRoomKey(mm.key)) { a.type = ACT_ROOM_OPEN; memcpy(a.key, mm.key, 6); } }
      } else if (screen == SCR_CHATS) {
        static int idx[MM_MAX_CONTACTS + MM_MAX_CHANS + 16];
        int n = chatRows(idx);
        if (arg >= n) break;
        if (chatsMode == 3) openConv(true, -1, m.contacts[idx[arg]].key);
        else if (chatsMode == 2) { openConv(true, -1, m.contacts[idx[arg]].key); a.type = ACT_ROOM_OPEN; memcpy(a.key, thKey, 6); }
        else openConv(convs[idx[arg]].dm, convs[idx[arg]].ch, convs[idx[arg]].key);
      } else if (screen == SCR_NODES) {
        static int16_t kind[MM_MAX_NODES + MM_MAX_CONTACTS], idx[MM_MAX_NODES + MM_MAX_CONTACTS];
        int n = nodeRows(kind, idx);
        if (arg >= n) break;
        const uint8_t* k = kind[arg] == 1 ? m.contacts[idx[arg]].key : m.nodes[idx[arg]].key;
        if (selMode) { if (kind[arg] == 1 || m.nodes[idx[arg]].inContacts) toggleSel(k); break; }
        openInfo(k);   // info first: where it is, what it is, then log in / message / map
      } else if (screen == SCR_NEWCHAT) {
        if (arg == 0) openKeyboard(KB_CHAN);
        else if (arg == 1) { scroll[SCR_CONTACTS] = 0; screen = SCR_CONTACTS; }
        else if (arg == 2 && !m.hasPublic) { a.type = ACT_ADD_PUBLIC; screen = SCR_CHATS; }
      } else if (screen == SCR_CONTACTS) {
        static int* idx = nullptr; if (!idx) idx = (int*)bigAlloc(sizeof(int) * MM_MAX_CONTACTS);
        if (!idx) break;
        int n = 0;
        for (int i = 0; i < m.nContacts; i++) if (m.contacts[i].type == 1 || m.contacts[i].type == 3) idx[n++] = i;
        if (arg < n) { openConv(true, -1, m.contacts[idx[arg]].key); if (m.contacts[idx[arg]].type == 3) { a.type = ACT_ROOM_OPEN; memcpy(a.key, thKey, 6); } }
      }
      break;
    case H_ADD: {
      static int16_t kind[MM_MAX_NODES + MM_MAX_CONTACTS], idx[MM_MAX_NODES + MM_MAX_CONTACTS];
      int n = nodeRows(kind, idx);
      if (arg < n && kind[arg] == 0) { a.type = ACT_NODE; memcpy(a.key, m.nodes[idx[arg]].key, 6); }
      break;
    }
    case H_NEWCHAT: screen = SCR_NEWCHAT; break;
    case H_SEARCH:
      if (arg == 1) search[0] = 0;
      else if (!hwNav) openKeyboard(KB_SEARCH, search);
      break;
    case H_COMPOSE: if (!hwNav) openKeyboard(KB_MSG); break;
    case H_SEND: if (kbLen && !kbPass && !kbCli) return kbSubmit(); if (!hwNav) openKeyboard(KB_MSG); break;
    case H_PASS: if (!hwNav) openKeyboard(KB_PASS); break;
    case H_LOGIN:
      if (r.state == 1) break;
      if (kbPass && kbLen) return kbSubmit();
      openKeyboard(KB_PASS);
      break;
    case H_GUEST: if (r.state != 1) { a.type = ACT_REP_LOGIN; sendBuf[0] = 0; a.text = sendBuf; memcpy(a.key, r.key, 6); } break;
    case H_PIN: a.type = ACT_PIN_TOGGLE; memcpy(a.key, arg == 1 ? infoKey : r.key, 6); break;
    case H_INFOMAP: {
      int32_t la = 0, lo = 0;
      MMWhere* w = m.findWhere(infoKey);
      if (w && w->ms) { la = w->lat; lo = w->lon; }
      for (int i = 0; !la && !lo && i < m.nNodes; i++) if (!memcmp(m.nodes[i].key, infoKey, 6)) { la = m.nodes[i].lat; lo = m.nodes[i].lon; }
      for (int i = 0; !la && !lo && i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, infoKey, 6)) { la = m.contacts[i].lat; lo = m.contacts[i].lon; }
      if (la || lo) viewOnMap(la, lo); else toast("Its location isn't known");
      break;
    }
    case H_INFOBTN: {
      uint8_t ty = 1; const char* nm = "";
      for (int i = 0; i < m.nContacts; i++) if (!memcmp(m.contacts[i].key, infoKey, 6)) { ty = m.contacts[i].type; nm = m.contacts[i].name; }
      for (int i = 0; i < m.nNodes; i++) if (!memcmp(m.nodes[i].key, infoKey, 6)) { ty = m.nodes[i].type; if (m.nodes[i].name[0]) nm = m.nodes[i].name; }
      memcpy(a.key, infoKey, 6);
      if (arg == 0) a.type = ty == 2 ? ACT_REP_OPEN : ACT_NODE;            // add (repeaters open their login, people their chat)
      else if (arg == 1) a.type = ACT_REP_OPEN;
      else if (arg == 5) { a.type = ACT_REP_OPEN; a.ch = 1; }   // room admin: always asks for the admin password
      else if (arg == 2) { openConv(true, -1, infoKey); a.type = ACT_ROOM_OPEN; memcpy(a.key, thKey, 6); }
      else if (arg == 3) openConv(true, -1, infoKey);
      else if (arg == 4) {
        a.type = ACT_SET_TARGET;
        if (!memcmp(m.target, infoKey, 6)) memset(a.key, 0, 6);            // tap again: back to any repeater
        else { strncpy(sendBuf, nm, 23); sendBuf[23] = 0; a.text = sendBuf; }
      }
      break;
    }
    case H_TRACK: a.type = ACT_TRACK_SET; memcpy(a.key, infoKey, 6); a.ch = TRACK_MIN[arg & 3]; break;
    case H_LOCALLOW: a.type = ACT_LOC_ALLOW; memcpy(a.key, infoKey, 6); a.ch = arg; break;
    case H_LOCASK: locMenu = false; a.type = ACT_ASK_LOC; memcpy(a.key, screen == SCR_THREAD ? thKey : infoKey, 6); break;
    case H_LOCSEND:
      locMenu = false;
      if (!m.gpsFix) { toast("No GPS fix yet: go outside"); break; }
      a.type = ACT_SEND_LOC; memcpy(a.key, screen == SCR_THREAD ? thKey : infoKey, 6); break;
    case H_LOCMENU: locMenu = !locMenu; break;
    case H_DELASK: delMulti = false; screen = SCR_DELCONTACT; break;
    case H_SELECT: selMode = true; nSel = 0; break;
    case H_SELDONE: selMode = false; nSel = 0; break;
    case H_SELALL: {   // everything saved on this tab; tap again to clear
      static int16_t kind[MM_MAX_NODES + MM_MAX_CONTACTS], idx[MM_MAX_NODES + MM_MAX_CONTACTS];
      int n = nodeRows(kind, idx), saved = 0;
      for (int r = 0; r < n; r++) if (kind[r] == 1 || m.nodes[idx[r]].inContacts) saved++;
      if (nSel >= saved) { nSel = 0; break; }
      nSel = 0;
      for (int r = 0; r < n; r++) if (kind[r] == 1 || m.nodes[idx[r]].inContacts) toggleSel(kind[r] == 1 ? m.contacts[idx[r]].key : m.nodes[idx[r]].key);
      break;
    }
    case H_SELDEL: if (nSel) { delMulti = true; screen = SCR_DELCONTACT; } break;
    case H_PLUS: screen = SCR_ADDMENU; break;
    case H_ADDOPT:
      if (arg == 0) { nodesMode = 3; scroll[SCR_NODES] = 0; screen = SCR_NODES; }
      else if (arg == 1) openKeyboard(KB_ADDKEY);
      else if (arg == 2) screen = SCR_QR;
      else if (arg == 3) { a.type = ACT_ADVERT_ZERO; screen = SCR_NODES; }
      else if (arg == 4) { a.type = ACT_ADVERT_FLOOD; screen = SCR_NODES; }
      break;
    case H_THNAME: msgInfo = -1; openInfo(thKey); break;
    case H_MSGINFO: msgInfo = msgInfo == arg ? -1 : arg; locMenu = false; break;
    case H_MSGCLOSE: msgInfo = -1; break;
    case H_RESETROUTE: a.type = ACT_RESET_PATH; memcpy(a.key, infoKey, 6); break;   // the name in a chat: their contact page (back comes back here)
    case H_WHEREINFO: personSel = false; openInfo(personKey); break;
    case H_WHEREDEL: personSel = false; a.type = ACT_DEL_WHERE; memcpy(a.key, personKey, 6); break;
    case H_SWITCHGO: a.type = ACT_SWITCH_FW; break;
    case H_DELGO: if (delMulti) { a.type = ACT_DEL_SELECTED; delMulti = false; } else { a.type = ACT_DEL_CONTACT; memcpy(a.key, infoKey, 6); } break;
    case H_ROTPICK:
      if (arg == m.rot) { screen = SCR_TOOLS; break; }
      a.type = ACT_ROTATE; a.ch = arg; break;
    case H_DRIVE:
      m.driveOnly = !m.driveOnly;
      if (m.driveOnly && !m.driveTs) m.driveTs = m.nowEpoch ? m.nowEpoch : 1;   // no drive yet: start one now
      toast(m.driveOnly ? "Showing this drive only" : "Showing all pings");
      break;
    case H_MSGLOC: {
      MMMsg& mm = m.msg(arg); int32_t la, lo;
      if (mmParseLoc(mm.text, la, lo)) viewOnMap(la, lo);
      break;
    }
    case H_REFRESH: if (!r.busy) { a.type = ACT_REP_NEIGH; memcpy(a.key, r.key, 6); } break;
    case H_FIND: if (!r.busy) { a.type = ACT_REP_CLI; strcpy(sendBuf, "discover.neighbors"); a.text = sendBuf; memcpy(a.key, r.key, 6); } break;
    case H_CMD: if (!r.busy && arg < 7) { a.type = ACT_REP_CLI; strcpy(sendBuf, REP_CMD[arg][1]); a.text = sendBuf; memcpy(a.key, r.key, 6); } break;
    case H_CMDLINE: if (!hwNav) openKeyboard(KB_CLI); break;
    case H_CMDSEND: if (kbCli && kbLen) return kbSubmit(); openKeyboard(KB_CLI); break;
    case H_GPS: a.type = ACT_GPS_TOGGLE; break;
    case H_ZOOMIN: if (m.zoom > 0) m.zoom--; break;
    case H_ZOOMOUT: if (m.zoom < nZoom() - 1) m.zoom++; break;
    case H_CENTER: toggleFollow(); break;
    case H_LIGHT: s.mapLight = !s.mapLight; a.type = ACT_SAVE_SETTINGS; break;
    case H_MAPSET: pingSel = false; screen = SCR_MAPSET; break;
    case H_MAPBIG: s_mapBig = !s_mapBig; break;
    case H_PING: if (!m.pinging) a.type = ACT_PING; break;
    case H_AUTO: a.type = ACT_AUTO_TOGGLE; break;
    case H_DELPING: a.type = ACT_PING_DEL; a.lat = selLat; a.lon = selLon; a.ts = selTs; pingSel = false; break;
    case H_TOOL:
      if (arg == 0) a.type = ACT_ADVERT_ZERO;
      else if (arg == 1) a.type = ACT_ADVERT_FLOOD;
      else if (arg == 2) screen = SCR_DISPLAY;
      else if (arg == 3) screen = SCR_QR;
      else if (arg == 4) { if (hwNav) screen = SCR_CONTROLS; else a.type = ACT_CALIBRATE; }
      else if (arg == 5) { if (m.dualBoot) screen = SCR_SWITCHFW; else toast("Meshtastic isn't installed on this radio"); }   // asks first
      else if (arg == 6) openSetup();
      else if (arg == 7) screen = SCR_ROTATE;   // pick a direction (no more turning all the way around)
      else if (arg == 8) screen = SCR_THEME;
      else if (arg == 9) screen = SCR_ABOUT;
      break;
    case H_THEME: a.type = ACT_THEME; a.ch = arg; break;
    case H_SAVER: s.saverKind = arg; a.type = ACT_SAVE_SETTINGS; break;
    case H_KBLIGHT: s.kbLight = arg; a.type = ACT_SAVE_SETTINGS; break;
    case H_OSK: s.osk = arg == 0; a.type = ACT_SAVE_SETTINGS; break;
    case H_KBCANCEL: kbCancel(); break;
    case H_KBSEND: if (kbLen || kbScope || kbPin || kbCSearch) a = kbSubmit(); break;
    case H_SL_BRIGHT: { int i = slideIdx((s.bright - 20) / 5, 17); s.bright = 20 + i * 5; a.type = ACT_BRIGHTNESS; break; }
    case H_SL_SAVERT: s.saverIdx = slideIdx(s.saverIdx, MM_N_SAVER); a.type = ACT_SAVE_SETTINGS; break;
    case H_SL_OFF: { int i = 0; for (int k = 0; k < MM_N_OFF; k++) if (MM_OFF_S[k] == s.sleepS) i = k; if (!s.sleepS) i = MM_N_OFF - 1;
      s.sleepS = MM_OFF_S[slideIdx(i, MM_N_OFF)]; a.type = ACT_SAVE_SETTINGS; break; }
    case H_PREVIEW: if (s.saverKind) a.type = ACT_SAVER_PREVIEW; break;
    case H_SUGGEST: s.suggest = !s.suggest; a.type = ACT_SAVE_SETTINGS; scroll[SCR_CHATS] = 0; break;
    case H_BALLMODE: s.ballMode = arg; focus = -1; a.type = ACT_SAVE_SETTINGS; break;
    case H_TOUCHCAL: a.type = ACT_CALIBRATE; break;
    case H_CLEARPINGS: clearStep = 0; screen = SCR_CLEARPINGS; break;
    case H_CANCEL: screen = SCR_MAPSET; break;
    case H_CLEARGO: if (clearStep == 0) clearStep = 1; else { a.type = ACT_PING_CLEAR; screen = SCR_MAP; } break;
    case H_CLOCK: {
      uint32_t now = m.nowEpoch > 1735689600UL ? m.nowEpoch : 1798329600UL;
      clkEdit = now + localOffsetMin(m.lat, m.lon, now) * 60; clkEdit -= clkEdit % 60;
      screen = SCR_CLOCK; break;
    }
    case H_CLKSTEP: {
      int row = (arg < 0 ? -arg : arg) - 1, dir = arg < 0 ? -1 : 1;
      static const int STEP[4] = {86400, 3600, 600, 60};
      clkEdit += dir * STEP[row < 4 ? row : 3];
      break;
    }
    case H_CLKSET: {
      uint32_t utc0 = clkEdit - localOffsetMin(m.lat, m.lon, clkEdit) * 60;
      uint32_t utc = clkEdit - localOffsetMin(m.lat, m.lon, utc0) * 60;   // the zone offset at that moment (daylight time)
      a.type = ACT_SET_CLOCK; a.ts = utc; screen = SCR_HOME;
      break;
    }
    case H_TARGET: scroll[SCR_PINGTARGET] = 0; screen = SCR_PINGTARGET; break;
    case H_TARGETROW: {
      static int idx[MM_MAX_CONTACTS];
      int n = targetRows(idx);
      a.type = ACT_SET_TARGET;
      if (arg > 0 && arg <= n) { memcpy(a.key, m.contacts[idx[arg - 1]].key, 6); strncpy(sendBuf, m.contacts[idx[arg - 1]].name, 23); sendBuf[23] = 0; a.text = sendBuf; }
      screen = SCR_MAP;
      break;
    }
    case H_FOUNDADD: if (arg >= 0 && arg < m.nFound) { a.type = ACT_JOIN_HASHTAG; strcpy(sendBuf, m.found[arg].name); a.text = sendBuf; } break;
    case H_RPASS: if (!hwNav) openKeyboard(KB_ROOM); break;
    case H_RLOGIN:
      if (m.roomState == 1) break;
      if (hwNav || kbLen) { a.type = ACT_ROOM_LOGIN; memcpy(a.key, thKey, 6); strcpy(sendBuf, hwNav ? roomPass : kb); a.text = sendBuf; roomPass[0] = 0; kb[0] = 0; kbLen = 0; }
      else openKeyboard(KB_ROOM);
      break;
    case H_RGUEST: if (m.roomState != 1) { a.type = ACT_ROOM_LOGIN; memcpy(a.key, thKey, 6); sendBuf[0] = 0; a.text = sendBuf; } break;
    case H_SL_SPREAD: s.spreadIdx = slideIdx(s.spreadIdx, MM_N_SPREAD); a.type = ACT_SAVE_SETTINGS; break;
    case H_SL_JOIN: s.joinIdx = slideIdx(s.joinIdx, MM_N_JOIN); a.type = ACT_SAVE_SETTINGS; break;
    case H_SL_KEEP: s.spotKeep = slideIdx(s.spotKeep, 11); a.type = ACT_SAVE_SETTINGS; break;
    case H_SL_SPOT: s.spotIdx = slideIdx(s.spotIdx, MM_N_SPOT); a.type = ACT_SAVE_SETTINGS; break;
    case H_SL_POWER: suPower = slideIdx(suPower - 1, 22) + 1; break;
    case H_STEP: {
      int row = (arg < 0 ? -arg : arg) - 1, dir = arg < 0 ? -1 : 1;
      if (row == 0) { suFreq = roundf((suFreq + dir * 0.025f) / 0.025f) * 0.025f; if (suFreq < FMIN) suFreq = FMIN; if (suFreq > FMAX) suFreq = FMAX; }
      else if (row == 1) { suBwI += dir; if (suBwI < 0) suBwI = 0; if (suBwI > 3) suBwI = 3; }
      else if (row == 2) { suSf += dir; if (suSf < 7) suSf = 7; if (suSf > 12) suSf = 12; }
      else { suCr += dir; if (suCr < 5) suCr = 5; if (suCr > 8) suCr = 8; }
      suPreset = 1;
      break;
    }
    case H_APPLYCUSTOM: suPreset = 1;   // fall through: same as Apply on Radio setup
    case H_APPLY:
      a.type = ACT_APPLY_RADIO; a.preset = suPreset; a.power = suPower; a.hash = suHash;
      a.freq = suFreq; a.bw = MM_BW[suBwI]; a.sf = suSf; a.cr = suCr;
      screen = SCR_TOOLS;
      break;
    case H_NAME: openKeyboard(KB_NAME, m.nodeName); break;
    case H_REGION: suPreset = arg; if (arg == 1) screen = SCR_RADIOCUSTOM; break;
    case H_HASH: suHash = arg; break;
    case H_SETTAB: if (setupTab != arg) scroll[SCR_SETUP] = 0; setupTab = arg; keyLoadAsk = 0; break;
    case H_FINDROUTE: a.type = ACT_FIND_ROUTE; memcpy(a.key, infoKey, 6); break;
    case H_SHARENEAR: a.type = ACT_SHARE_NEAR; memcpy(a.key, infoKey, 6); break;
    case H_AUTOADD: a.type = ACT_SET_AUTOADD; a.ch = m.autoAdd ^ (1 << arg); break;
    case H_ADVLOC: a.type = ACT_SET_ADVLOC; a.ch = m.advLoc ? 0 : 1; break;
    case H_SCOPE: openKeyboard(KB_SCOPE, m.scopeName); break;
    case H_PINMODE: if (arg == 0 && m.pinFixed) { a.type = ACT_SET_PIN; a.ts = 0; } else if (arg == 1 && !m.pinFixed) openKeyboard(KB_PIN); break;
    case H_PINSET: openKeyboard(KB_PIN); break;
    case H_ALERT: m.alertOn = !m.alertOn; a.type = ACT_SOUND; a.ch = m.alertOn ? 1 : 0; break;
    case H_SL_VOL: { int v = m.alertVol + (arg ? arg : 0); if (arg == 0) v = m.alertVol; if (v < 1) v = 1; if (v > 10) v = 10; m.alertVol = v; a.type = ACT_SOUND; a.ch = 2; break; }
    case H_ALERTTEST: if (m.alertOn) { a.type = ACT_SOUND; a.ch = 3; } break;
    case H_KEYSAVE: if (m.sdOk) a.type = ACT_KEY_SAVE; else toast("Put an SD card in first"); break;
    case H_KEYLOAD:
      if (!m.sdOk) { toast("Put an SD card in first"); break; }
      if (keyLoadAsk && m.nowMs - keyLoadAsk < 5000) { keyLoadAsk = 0; a.type = ACT_KEY_LOAD; }
      else { keyLoadAsk = m.nowMs; toast("Replaces this radio's identity. Tap again to restore."); }
      break;
    case H_CSEARCH: if (arg == 1) cSearch[0] = 0; else openKeyboard(KB_CSEARCH, cSearch); scroll[SCR_NODES] = 0; break;
    case H_PAGESET: if (arg == 9) screen = SCR_DISPLAY; else { openSetup(); setupTab = arg; } break;   // each page's gear opens its own settings
    default: break;
  }
  return a;
}
