// 320x240 RGB565 frame buffer with a clip rectangle. The whole screen is drawn
// here, then pushed to the TFT in one go (no flicker).
#pragma once
#include <Adafruit_GFX.h>
#include <stdlib.h>
#include <math.h>

class MMFrameBuffer : public Adafruit_GFX {
public:
  uint16_t* buf = nullptr;
  int16_t cx0 = 0, cy0 = 0, cx1 = 320, cy1 = 240;   // clip [x0,x1) [y0,y1)
  // Scrolling pages: everything is drawn shifted by oy, and never outside rows [py0, py1)
  // (between the page's header and the bottom bar). Normally oy = 0 and the page is the whole screen.
  int16_t oy = 0, py0 = 0, py1 = 32767;

  MMFrameBuffer(int16_t w, int16_t h, uint16_t* mem) : Adafruit_GFX(w, h), buf(mem) {
    cx1 = w; cy1 = h;
  }
  void setClip(int x, int y, int w, int h) {
    y += oy;
    cx0 = x < 0 ? 0 : x; cy0 = y < py0 ? py0 : y;
    cx1 = x + w > _width ? _width : x + w; cy1 = y + h > py1 ? py1 : y + h;
    if (cy1 > _height) cy1 = _height;
    if (cy1 < cy0) cy1 = cy0;
  }
  void noClip() { cx0 = 0; cy0 = py0; cx1 = _width; cy1 = py1 > _height ? _height : py1; }
  void pageReset() { oy = 0; py0 = 0; py1 = 32767; noClip(); }

  void drawPixel(int16_t x, int16_t y, uint16_t c) override {
    y += oy;
    if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
    buf[y * _width + x] = c;
  }
  void fillRect(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t c) override {
    y += oy;
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y;
    int x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int yy = y0; yy < y1; yy++) {
      uint16_t* p = buf + yy * _width + x0;
      for (int xx = x0; xx < x1; xx++) *p++ = c;
    }
  }
  void drawFastHLine(int16_t x, int16_t y, int16_t w, uint16_t c) override { fillRect(x, y, w, 1, c); }
  void drawFastVLine(int16_t x, int16_t y, int16_t h, uint16_t c) override { fillRect(x, y, 1, h, c); }
  void fillScreen(uint16_t c) override {
    int16_t a = cx0, b = cy0, d = cx1, e = cy1, o = oy, p0 = py0, p1 = py1;
    pageReset(); fillRect(0, 0, _width, _height, c);
    cx0 = a; cy0 = b; cx1 = d; cy1 = e; oy = o; py0 = p0; py1 = p1;
  }
  // blend a color into a pixel (alpha 0..255), for soft glows
  void blendPixel(int16_t x, int16_t y, uint16_t c, uint8_t a) {
    y += oy;
    if (x < cx0 || y < cy0 || x >= cx1 || y >= cy1) return;
    uint16_t& d = buf[y * _width + x];
    d = mix(d, c, a);
  }
  void blendRect(int x, int y, int w, int h, uint16_t c, uint8_t a) {
    y += oy;
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y;
    int x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    for (int yy = y0; yy < y1; yy++) {
      uint16_t* p = buf + yy * _width + x0;
      for (int xx = x0; xx < x1; xx++, p++) *p = mix(*p, c, a);
    }
  }

  // ---- anti-aliased shapes (hide Adafruit_GFX's jagged versions) ----
  static inline float aaCov(float v) { return v <= 0 ? 0 : v >= 1 ? 1 : v; }
  static bool& pixelMode() { static bool p = false; return p; }   // retro themes: hard 8-bit edges
  // Box style (retro themes): square corners, square dots, and "card" fills become
  // a black box with a 2px outline. Card colors are marker values the theme picks.
  struct Box { bool on = false; uint16_t card1 = 1, card2 = 2, fill = 0, line = 0xFFFF; };
  static Box& box() { static Box b; return b; }
  void covPixel(int x, int y, uint16_t c, float cov) {
    if (pixelMode()) { if (cov >= 0.5f) drawPixel(x, y, c); return; }
    if (cov <= 0.02f) return;
    if (cov >= 0.98f) drawPixel(x, y, c); else blendPixel(x, y, c, (uint8_t)(cov * 255));
  }
  void fillCircle(int16_t x0, int16_t y0, int16_t r, uint16_t c) {
    if (box().on) { fillRect(x0 - r, y0 - r, 2 * r + 1, 2 * r + 1, c); return; }
    if (r <= 0) { drawPixel(x0, y0, c); return; }
    float cx = x0 + 0.5f, cy = y0 + 0.5f, rr = r + 0.5f;
    for (int y = y0 - r - 1; y <= y0 + r + 1; y++) {
      float dy = y + 0.5f - cy;
      if (fabsf(dy) > rr + 0.5f) continue;
      float half = sqrtf(fmaxf(0, (rr - 0.5f) * (rr - 0.5f) - dy * dy));   // fully covered half-width
      int in0 = (int)ceilf(cx - half), in1 = (int)floorf(cx + half);
      if (in1 >= in0) fillRect(in0, y, in1 - in0, 1, c);
      for (int x = x0 - r - 1; x <= x0 + r + 1; x++) {
        if (x >= in0 && x < in1) continue;
        float dx = x + 0.5f - cx;
        covPixel(x, y, c, aaCov(rr - sqrtf(dx * dx + dy * dy)));
      }
    }
  }
  void drawCircle(int16_t x0, int16_t y0, int16_t r, uint16_t c) {
    if (box().on) { Adafruit_GFX::drawRect(x0 - r, y0 - r, 2 * r + 1, 2 * r + 1, c); return; }
    float cx = x0 + 0.5f, cy = y0 + 0.5f;
    for (int y = y0 - r - 2; y <= y0 + r + 2; y++)
      for (int x = x0 - r - 2; x <= x0 + r + 2; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        covPixel(x, y, c, aaCov(1.0f - fabsf(sqrtf(dx * dx + dy * dy) - r)));
      }
  }
  void fillRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t c) {
    if (box().on) {
      if (c == box().card1 || c == box().card2) {               // card: black box, 2px outline
        fillRect(x, y, w, h, box().fill);
        fillRect(x, y, w, 2, box().line); fillRect(x, y + h - 2, w, 2, box().line);
        fillRect(x, y, 2, h, box().line); fillRect(x + w - 2, y, 2, h, box().line);
      } else fillRect(x, y, w, h, c);
      return;
    }
    int m = (w < h ? w : h) / 2; if (r > m) r = m;
    if (r <= 0) { fillRect(x, y, w, h, c); return; }
    fillRect(x, y + r, w, h - 2 * r, c);                      // middle band
    for (int k = 0; k < r; k++) {                             // top and bottom bands, row by row
      float dy = r - (k + 0.5f);
      float half = sqrtf(fmaxf(0, (float)r * r - dy * dy));
      int edge = (int)floorf(r - half);                       // first fully covered column from the side
      int yt = y + k, yb = y + h - 1 - k;
      fillRect(x + edge + 1, yt, w - 2 * (edge + 1), 1, c);
      fillRect(x + edge + 1, yb, w - 2 * (edge + 1), 1, c);
      for (int j = 0; j <= edge && j < r; j++) {
        float dx = r - (j + 0.5f);
        float cov = aaCov(r + 0.5f - sqrtf(dx * dx + dy * dy));
        covPixel(x + j, yt, c, cov); covPixel(x + w - 1 - j, yt, c, cov);
        covPixel(x + j, yb, c, cov); covPixel(x + w - 1 - j, yb, c, cov);
      }
    }
  }
  void drawRoundRect(int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t c) {
    if (box().on) { Adafruit_GFX::drawRect(x, y, w, h, c); return; }
    int m = (w < h ? w : h) / 2; if (r > m) r = m;
    fillRect(x + r, y, w - 2 * r, 1, c); fillRect(x + r, y + h - 1, w - 2 * r, 1, c);
    fillRect(x, y + r, 1, h - 2 * r, c); fillRect(x + w - 1, y + r, 1, h - 2 * r, c);
    for (int k = 0; k < r + 1; k++)
      for (int j = 0; j < r + 1; j++) {
        float dx = r - (j + 0.5f), dy = r - (k + 0.5f);
        float cov = aaCov(1.0f - fabsf(sqrtf(dx * dx + dy * dy) - (r - 0.5f)));
        if (cov <= 0.02f) continue;
        covPixel(x + j, y + k, c, cov); covPixel(x + w - 1 - j, y + k, c, cov);
        covPixel(x + j, y + h - 1 - k, c, cov); covPixel(x + w - 1 - j, y + h - 1 - k, c, cov);
      }
  }
  static uint16_t mix(uint16_t a, uint16_t b, uint8_t t) {   // t=0 -> a, 255 -> b
    int r = ((a >> 11) & 31), g = ((a >> 5) & 63), bl = (a & 31);
    int r2 = ((b >> 11) & 31), g2 = ((b >> 5) & 63), b2 = (b & 31);
    r += ((r2 - r) * t) / 255; g += ((g2 - g) * t) / 255; bl += ((b2 - bl) * t) / 255;
    return (uint16_t)((r << 11) | (g << 5) | bl);
  }
};
