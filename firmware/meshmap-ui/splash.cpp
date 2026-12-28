#include "splash.h"
#include <math.h>
#include <string.h>
#include <stdio.h>


#define RGBc(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))
// teal, for both the Matrix and Mesh looks
static uint16_t GREEN_HI = RGBc(190, 255, 200), GREEN = RGBc(60, 230, 110), RAIN_BG = RGBc(0, 20, 8);
static const int CW = 10, CH = 10;             // rain cell (6x8 font with spacing)

static uint32_t rnd32(uint32_t x) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; return x; }
static uint32_t s_rng = 0x9E3779B9;
static uint32_t rnd() { s_rng = rnd32(s_rng); return s_rng; }

// characters for a cell: mostly 0/1, some hex, now and then a letter of MESHSCOUT
static char cellChar(int col, int row, uint32_t t) {
  uint32_t h = rnd32((uint32_t)(col * 7919 + row * 104729) ^ (t / 180) * 2654435761u);
  int k = h % 100;
  if (k < 62) return (h >> 8) & 1 ? '1' : '0';
  if (k < 88) return "0123456789ABCDEF"[(h >> 9) % 16];
  if (k < 96) return "MESHSCOUT"[(h >> 9) % 9];
  return "#%&*:;"[(h >> 9) % 6];
}

void MMSplash::begin(int w, int h) {
  nNodes = 0; nextLink = nextPing = nextMood = 0; for (int i = 0; i < MAXR; i++) ringT[i] = 0; for (int i = 0; i < 3; i++) nextRing[i] = 0; density = 1; boxX1 = 0;
  for (int i = 0; i < MAXL; i++) links[i].t0 = 0;
  for (int i = 0; i < MAXP; i++) pings[i].t0 = 0;
  W = w; H = h; cols = W / CW; if (cols > MAXCOL) cols = MAXCOL;
  for (int c = 0; c < cols; c++) {
    headY[c] = -(float)(rnd() % (H * 2));
    speed[c] = 40 + rnd() % 90;               // pixels per second
    len[c] = 6 + rnd() % 14;
    seed[c] = rnd();
  }
  nLines = 0; progress = 0; fade = 0; shown = 0; lastMs = 0;
}

void MMSplash::setStatus(const char* s, bool a) {
  int n = 0;
  for (; s[n] && n < (int)sizeof(status) - 1; n++) status[n] = (s[n] >= 'a' && s[n] <= 'z') ? s[n] - 32 : s[n];
  status[n] = 0; alert = a;
}
void MMSplash::addLine(const char* s) {
  if (nLines >= 4) { memmove(lines[0], lines[1], sizeof(lines[0]) * 3); nLines = 3; }
  strncpy(lines[nLines], s, 47); lines[nLines][47] = 0; nLines++;
}

void MMSplash::frame(MMFrameBuffer& g, uint32_t ms) {
  float dt = lastMs ? (ms - lastMs) / 1000.0f : 0; if (dt > 0.2f) dt = 0.2f;
  lastMs = ms;
  GREEN_HI = RGBc(200, 255, 245); GREEN = RGBc(30, 215, 195); RAIN_BG = RGBc(0, 22, 20);   // both looks are teal
  g.noClip();
  g.fillScreen(0);
  const bool portrait = H > W;
  const int titleY = (portrait ? H / 2 - 30 : H / 2 - 26) + (style == 1 ? (saverMode ? (portrait ? 40 : 34) : 12) : 0);   // Mesh: room for the logo above
  if (style == 1 && !boxX1) { int sz = portrait ? 3 : 4, tw = 9 * 6 * sz - sz, ty = titleY - 4 * sz, ls = portrait ? 56 : 64;
    boxX0 = (W - tw) / 2 - 8; boxX1 = (W + tw) / 2 + 8; boxY0 = ty - ls - (portrait ? 6 : 8) - 6; boxY1 = ty + 7 * sz + 8; }

  if (style == 1) meshFrame(g, ms);
  else {
  // rain
  g.setTextSize(1); g.setFont(nullptr); g.setTextWrap(false);
  for (int c = 0; c < cols; c++) {
    headY[c] += speed[c] * dt;
    if (headY[c] - len[c] * CH > H) { headY[c] = -(float)(rnd() % (H / 2)); speed[c] = 40 + rnd() % 90; len[c] = 6 + rnd() % 14; }
    if (seed[c] % 5 == 0) continue;                 // leave some columns empty
    int headRow = (int)(headY[c] / CH);
    for (int k = 0; k < len[c]; k++) {
      int row = headRow - k, y = row * CH;
      if (y < -CH || y > H) continue;
      uint16_t col;
      if (k == 0) col = GREEN_HI;
      else { uint8_t a = (uint8_t)(200 - k * 190 / len[c]); col = MMFrameBuffer::mix(RAIN_BG, GREEN, a); }
      g.drawChar(c * CW + 1, y, cellChar(c, row, ms + seed[c] * 37), col, 0, 1);
    }
  }
  }

  drawTitle(g, titleY);

  if (saverMode) return;
  // status line with blinking cursor
  int sy = titleY + (portrait ? 46 : 42);
  g.fillRect(0, sy - 4, W, 40, 0);
  int sw = (int)strlen(status) * 6 + 10;
  int sx = (W - sw) / 2;
  g.setCursor(sx, sy); g.setTextColor(alert ? RGBc(255, 120, 90) : GREEN); g.print(status);
  if ((ms / 450) & 1) g.fillRect(sx + (int)strlen(status) * 6 + 3, sy - 1, 6, 9, alert ? RGBc(255, 120, 90) : GREEN);

  // progress bar
  shown += (progress - shown) * (dt * 4 > 1 ? 1 : dt * 4);
  int bw = portrait ? W - 80 : 160, bx = (W - bw) / 2, by = sy + 16;
  g.drawRect(bx, by, bw, 12, GREEN);
  int seg = (bw - 4) / 9, filled = (int)(shown * 9 / 100 + 0.5f);
  for (int i = 0; i < filled && i < 9; i++) g.fillRect(bx + 3 + i * seg, by + 3, seg - 2, 6, GREEN);

  // extra lines (crash report)
  for (int i = 0; i < nLines; i++) {
    int lw = (int)strlen(lines[i]) * 6;
    g.setCursor((W - lw) / 2, by + 22 + i * 11); g.setTextColor(RGBc(255, 170, 90)); g.print(lines[i]);
  }

  if (fade > 0) g.blendRect(0, 0, W, H, 0, (uint8_t)(fade > 255 ? 255 : fade));
}

// ---------- Mesh style ----------
static void aaDot(MMFrameBuffer& g, float cx, float cy, float r, uint16_t c, float a) {
  for (int y = (int)(cy - r - 1); y <= (int)(cy + r + 1); y++)
    for (int x = (int)(cx - r - 1); x <= (int)(cx + r + 1); x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy, cov = r + 0.5f - sqrtf(dx * dx + dy * dy);
      cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
      if (cov * a > 0.02f) g.blendPixel(x, y, c, (uint8_t)(cov * a * 255));
    }
}
static void aaRingA(MMFrameBuffer& g, float cx, float cy, float r, float w, uint16_t c, float a) {
  for (int y = (int)(cy - r - w - 1); y <= (int)(cy + r + w + 1); y++)
    for (int x = (int)(cx - r - w - 1); x <= (int)(cx + r + w + 1); x++) {
      float dx = x + 0.5f - cx, dy = y + 0.5f - cy, cov = w / 2 + 0.5f - fabsf(sqrtf(dx * dx + dy * dy) - r);
      cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
      if (cov * a > 0.02f) g.blendPixel(x, y, c, (uint8_t)(cov * a * 255));
    }
}
static void aaSeg(MMFrameBuffer& g, float x0, float y0, float x1, float y1, float w, uint16_t c, float a) {
  float dx = x1 - x0, dy = y1 - y0, L2 = dx * dx + dy * dy, hw = w / 2;
  int bx0 = (int)(fminf(x0, x1) - hw - 1), bx1 = (int)(fmaxf(x0, x1) + hw + 1), by0 = (int)(fminf(y0, y1) - hw - 1), by1 = (int)(fmaxf(y0, y1) + hw + 1);
  for (int y = by0; y <= by1; y++)
    for (int x = bx0; x <= bx1; x++) {
      float px = x + 0.5f - x0, py = y + 0.5f - y0, t = L2 > 0 ? (px * dx + py * dy) / L2 : 0; t = t < 0 ? 0 : t > 1 ? 1 : t;
      float ex = px - t * dx, ey = py - t * dy, cov = hw + 0.5f - sqrtf(ex * ex + ey * ey);
      cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
      if (cov * a > 0.02f) g.blendPixel(x, y, c, (uint8_t)(cov * a * 255));
    }
}
static const uint16_t M_BRIGHT = RGBc(40, 230, 210), M_LINE = RGBc(25, 165, 150);
static bool segHitsBox(float x0, float y0, float x1, float y1, int bx0, int by0, int bx1, int by1) {
  for (int k = 0; k <= 16; k++) { float t = k / 16.0f, x = x0 + (x1 - x0) * t, y = y0 + (y1 - y0) * t; if (x > bx0 && x < bx1 && y > by0 && y < by1) return true; }
  return false;
}
void MMSplash::placeNode(Node& n, uint32_t ms) {
  for (int tries = 0; tries < 20; tries++) {
    n.x = 8 + rnd() % (W - 16); n.y = 8 + rnd() % (H - 16);
    if (n.x > boxX0 - 10 && n.x < boxX1 + 10 && n.y > boxY0 - 10 && n.y < boxY1 + 10) continue;   // not over the title
    bool close = false;
    for (int i = 0; i < nNodes; i++) { Node& o = nodes[i]; if (&o != &n && (o.x - n.x) * (o.x - n.x) + (o.y - n.y) * (o.y - n.y) < 26 * 26) close = true; }
    if (!close) break;
  }
  n.born = ms + (rnd() % 4 ? rnd() % 1200 : 1200 + rnd() % 2500);   // usually back soon, sometimes a long gap
  n.life = rnd() % 5 ? 700 + rnd() % 3500 : 4000 + rnd() % 6000;     // mostly short blinks, a few stay a while
  n.lum = 0.35f + (rnd() % 66) / 100.0f;
  n.size = 0.9f + (rnd() % 18) / 10.0f;
  n.rep = rnd() % 5 == 0;
  if ((rnd() % 100) / 100.0f > density) n.born += 1500 + rnd() % 4000;   // quiet spell: fewer dots for a while
}
// calm and sparse: a dozen-odd nodes fade in and out, now and then one pings and
// a packet runs along a line to a neighbour, which lingers and fades
void MMSplash::meshFrame(MMFrameBuffer& g, uint32_t ms) {
  const int want = 26;
  if (!nNodes) { nNodes = want; for (int i = 0; i < nNodes; i++) { placeNode(nodes[i], ms); nodes[i].born = ms - rnd() % 3000; } }
  auto alpha = [&](const Node& n) {   // 0..1: fade in 0.8 s, out over the last 1.2 s
    int32_t age = (int32_t)(ms - n.born);
    if (age < 0) return 0.0f;
    if ((uint32_t)age > n.life) return 0.0f;
    float a = age < 300 ? age / 300.0f : 1.0f, left = (float)(n.life - age);
    if (left < 500) a *= left / 500.0f;
    return a;
  };
  if ((int32_t)(ms - nextMood) >= 0) { nextMood = ms + 2000 + rnd() % 6000; density = 0.3f + (rnd() % 71) / 100.0f; }   // busy, then quiet, then busy
  for (int i = 0; i < nNodes; i++) if ((int32_t)(ms - nodes[i].born) > (int32_t)nodes[i].life) placeNode(nodes[i], ms);
  // new link every ~0.9 s: a node and its nearest visible neighbour (not across the title)
  if ((int32_t)(ms - nextLink) >= 0) {
    nextLink = ms + (uint32_t)((rnd() % 3 ? 10 + rnd() % 200 : 200 + rnd() % 900) / (0.4f + density));   // bursts and lulls, busier when busy
    int a = rnd() % nNodes, b = -1; float best = 1e9f;
    for (int tr = 0; tr < 6 && alpha(nodes[a]) <= 0.4f; tr++) a = rnd() % nNodes;   // start from a dot that's showing
    if (alpha(nodes[a]) > 0.4f)
      for (int i = 0; i < nNodes; i++) {
        if (i == a || alpha(nodes[i]) < 0.4f) continue;
        float d = (nodes[i].x - nodes[a].x) * (nodes[i].x - nodes[a].x) + (nodes[i].y - nodes[a].y) * (nodes[i].y - nodes[a].y);
        if (d < 150 * 150 && !segHitsBox(nodes[a].x, nodes[a].y, nodes[i].x, nodes[i].y, boxX0, boxY0, boxX1, boxY1)) { d *= 0.6f + (rnd() % 100) / 100.0f; if (d < best) { best = d; b = i; } }   // a near neighbour, not always the nearest
      }
    auto addLink = [&](int x, int y, uint32_t t0) {
      int slot = 0; for (int k = 1; k < MAXL; k++) if (links[k].t0 < links[slot].t0) slot = k;
      links[slot] = {(uint8_t)x, (uint8_t)y, t0, (uint16_t)(60 + rnd() % 500), (uint16_t)(500 + rnd() % 3500), 0.6f + (rnd() % 11) / 10.0f, 0.4f + (rnd() % 61) / 100.0f};
      return links[slot].draw;
    };
    if (b >= 0 && rnd() % 100 < 12) {   // now and then a flood: one dot fires at every neighbour around it
      for (int i = 0, k = 0; i < nNodes && k < 7; i++) {
        if (i == a || alpha(nodes[i]) < 0.3f) continue;
        float d = (nodes[i].x - nodes[a].x) * (nodes[i].x - nodes[a].x) + (nodes[i].y - nodes[a].y) * (nodes[i].y - nodes[a].y);
        if (d < 130 * 130 && !segHitsBox(nodes[a].x, nodes[a].y, nodes[i].x, nodes[i].y, boxX0, boxY0, boxX1, boxY1)) { addLink(a, i, ms + rnd() % 250); k++; }
      }
      int slot = 0; for (int k = 1; k < MAXP; k++) if (pings[k].t0 < pings[slot].t0) slot = k; pings[slot] = {(uint8_t)a, ms, 1200, 26};
    } else if (b >= 0) {
      uint32_t t = ms + addLink(a, b, ms);
      // sometimes the packet hops on, like a repeater passing it along (up to 3 more hops)
      for (int hop = 0, from = b, prev = a; hop < 6 && rnd() % 100 < 50; hop++) {
        int c = -1; float bc = 1e9f;
        for (int i = 0; i < nNodes; i++) {
          if (i == from || i == prev || alpha(nodes[i]) < 0.4f) continue;
          float d = (nodes[i].x - nodes[from].x) * (nodes[i].x - nodes[from].x) + (nodes[i].y - nodes[from].y) * (nodes[i].y - nodes[from].y);
          if (d < 150 * 150 && !segHitsBox(nodes[from].x, nodes[from].y, nodes[i].x, nodes[i].y, boxX0, boxY0, boxX1, boxY1)) { d *= 0.5f + (rnd() % 100) / 100.0f; if (d < bc) { bc = d; c = i; } }
        }
        if (c < 0) break;
        t += addLink(from, c, t + rnd() % 200);
        prev = from; from = c;
      }
    }
  }
  if ((int32_t)(ms - nextPing) >= 0) {
    nextPing = ms + (rnd() % 3 ? 80 + rnd() % 700 : 700 + rnd() % 2200);
    int n = rnd() % nNodes;
    if (alpha(nodes[n]) > 0.6f) { int slot = 0; for (int k = 1; k < MAXP; k++) if (pings[k].t0 < pings[slot].t0) slot = k; pings[slot] = {(uint8_t)n, ms, (uint16_t)(500 + rnd() % 1100), 6.0f + rnd() % 15}; }
  }
  // links: the line shoots out with a bright packet at its head (0.2 s), holds, fades by 2.6 s
  for (int k = 0; k < MAXL; k++) {
    Link& l = links[k]; if (!l.t0) continue;
    if ((int32_t)(ms - l.t0) < 0) continue;   // a hop that hasn't started yet
    uint32_t age = ms - l.t0; if (age > l.dur) continue;
    Node &A = nodes[l.a], &B = nodes[l.b];
    float fa = alpha(A) < alpha(B) ? alpha(A) : alpha(B); if (fa <= 0) continue;
    float t = age < l.draw ? (float)age / l.draw : 1.0f;
    const uint32_t hold = l.dur / 2;
    float lineA = (age < hold ? 0.85f : 0.85f * (1.0f - (float)(age - hold) / (l.dur - hold))) * fa;   // holds bright, then fades
    float hx = A.x + (B.x - A.x) * t, hy = A.y + (B.y - A.y) * t;
    aaSeg(g, A.x, A.y, hx, hy, l.w, M_LINE, lineA * l.lum * 1.4f);
    if (age < l.draw) { aaDot(g, hx, hy, 2.2f, M_BRIGHT, fa); aaDot(g, hx, hy, 4.5f, M_BRIGHT, 0.18f * fa); }
  }
  // pings: a ring grows to 13 px and fades over 1.3 s
  for (int k = 0; k < MAXP; k++) {
    Ping& p = pings[k]; if (!p.t0) continue;
    uint32_t age = ms - p.t0; if ((int32_t)(ms - p.t0) < 0 || age > p.dur) continue;
    float f = (float)age / p.dur; Node& n = nodes[p.n];
    aaRingA(g, n.x, n.y, 3 + p.reach * f, 1.2f, M_BRIGHT, (1 - f) * 0.8f * alpha(n));
  }
  // nodes: small dots, a few hollow ones like repeaters
  for (int i = 0; i < nNodes; i++) {
    float a = alpha(nodes[i]) * nodes[i].lum; if (a <= 0) continue;
    if (nodes[i].rep) { aaRingA(g, nodes[i].x, nodes[i].y, 2.5f + nodes[i].size, 1.2f, M_BRIGHT, a * 0.9f); aaDot(g, nodes[i].x, nodes[i].y, 1.0f, M_BRIGHT, a); }
    else aaDot(g, nodes[i].x, nodes[i].y, nodes[i].size, M_BRIGHT, a * 0.9f);
  }
}
// the MeshScout mark (three linked nodes) over the blocky title, both green
void MMSplash::drawTitle(MMFrameBuffer& g, int titleY) {
  const bool portrait = H > W;
  const char* t = "MeshScout";
  int sz = portrait ? 3 : 4, cw = 6 * sz, tw = 9 * cw - sz, th = 7 * sz;
  int tx = (W - tw) / 2, ty = titleY - 4 * sz;
  const int ls = portrait ? 56 : 64, lx = (W - ls) / 2, ly = ty - ls - (portrait ? 6 : 8);
  boxX0 = tx - 8; boxX1 = tx + tw + 8; boxY0 = ly - 6; boxY1 = ty + th + 8;
  if (style == 1) g.fillRect(boxX0, boxY0, boxX1 - boxX0, boxY1 - boxY0, 0);
  else g.fillRect(tx - 6, ty - 6, tw + 12, th + 12, 0);
  for (int i = 0; t[i]; i++) g.drawChar(tx + i * cw, ty, t[i], GREEN, GREEN, sz);
  if (style != 1) return;
  const float P[3][2] = {{128, 42}, {43, 189}, {213, 189}};
  float px[3], py[3], rad = 22.0f * ls / 256, sw = 12.0f * ls / 256;
  for (int i = 0; i < 3; i++) { px[i] = lx + P[i][0] * ls / 256; py[i] = ly + P[i][1] * ls / 256; }
  for (int i = 0; i < 3; i++) {
    int j = (i + 1) % 3; float dx = px[j] - px[i], dy = py[j] - py[i], d = sqrtf(dx * dx + dy * dy); dx /= d; dy /= d;
    aaSeg(g, px[i] + dx * rad, py[i] + dy * rad, px[j] - dx * rad, py[j] - dy * rad, sw, GREEN, 1);
  }
  // each circle of the mark pings on its own: a ring grows out of it and fades, at random times
  const uint32_t ms = lastMs;
  for (int n = 0; n < 3; n++) if (!nextRing[n]) nextRing[n] = ms + 200 + rnd() % 1500;   // start out of step
  for (int n = 0; n < 3; n++) if (nextRing[n] && (int32_t)(ms - nextRing[n]) >= 0) {
    int slot = 0; for (int k = 1; k < MAXR; k++) if (ringT[k] < ringT[slot]) slot = k;
    ringT[slot] = ms; ringN[slot] = n;
    nextRing[n] = ms + (rnd() % 4 ? 900 + rnd() % 1800 : 200 + rnd() % 200);   // now and then a quick double
  }
  for (int k = 0; k < MAXR; k++) {
    if (!ringT[k]) continue;
    uint32_t age = ms - ringT[k]; if (age > 1200) continue;
    float f = age / 1200.0f, e = 1 - (1 - f) * (1 - f);
    aaRingA(g, px[ringN[k]], py[ringN[k]], rad + rad * 3.2f * e, 1.8f - 0.8f * f, GREEN, (1 - f) * (1 - f));
  }
  for (int i = 0; i < 3; i++) aaRingA(g, px[i], py[i], rad, sw, GREEN, 1);
}
