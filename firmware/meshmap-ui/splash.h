#pragma once
// Boot screen and screensaver: Matrix rain or the Mesh look (nodes pinging and linking),
// the MeshScout logo over a blocky "MeshScout" title, a status line with a blinking cursor and a progress bar.
// Host-portable: it only draws into an MMFrameBuffer; the device side runs it on a task.
#include "ui_fb.h"

class MMSplash {
public:
  void begin(int w, int h);
  void frame(MMFrameBuffer& g, uint32_t ms);   // draw one frame for time ms
  void setStatus(const char* s, bool alert = false);
  void addLine(const char* s);                 // extra lines under the bar (crash report)
  volatile int progress = 0;                   // 0..100
  int step = 9;                                // bar movement per startup step
  volatile int fade = 0;                       // 0..255 fade to black at the end
  bool saverMode = false;                      // screensaver: animation and title only (no status or bar)
  int style = 1;                               // 0 Matrix rain, 1 Mesh (nodes that ping and link up)
private:
  enum { MAXCOL = 40 };
  int W = 320, H = 240, cols = 0;
  float headY[MAXCOL], speed[MAXCOL];
  uint8_t len[MAXCOL];
  uint8_t seed[MAXCOL];
  uint32_t lastMs = 0;
  char status[48] = "INITIALIZING MESH NETWORK...";
  bool alert = false;
  char lines[4][48]; int nLines = 0;
  float shown = 0;                             // progress bar eases toward progress
  // Mesh style: a few nodes come and go, ping, and link to a neighbour
  enum { MAXN = 26, MAXL = 32, MAXP = 8 };
  struct Node { float x, y; uint32_t born, life; float lum, size; bool rep; };
  struct Link { uint8_t a, b; uint32_t t0; uint16_t draw, dur; float w, lum; };
  struct Ping { uint8_t n; uint32_t t0; uint16_t dur; float reach; };
  Node nodes[MAXN]; Link links[MAXL]; Ping pings[MAXP]; int nNodes = 0;
  uint32_t nextLink = 0, nextPing = 0, nextMood = 0;
  enum { MAXR = 8 };
  uint32_t ringT[MAXR] = {}, nextRing[3] = {};   // ping rings spreading out from each circle of the logo
  uint8_t ringN[MAXR] = {};
  float density = 1;                           // how busy it is right now: drifts at random
  int boxX0 = 0, boxY0 = 0, boxX1 = 0, boxY1 = 0;   // the title area: kept clear
  void placeNode(Node& n, uint32_t ms);
  void meshFrame(MMFrameBuffer& g, uint32_t ms);
  void drawTitle(MMFrameBuffer& g, int titleY);
};
