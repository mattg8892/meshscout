// MeshMap on-device UI: screens, drawing and touch handling (no MeshCore types).
#pragma once
#include <math.h>
#include "ui_fb.h"
#include "fonts_aa.h"
#include "ui_model.h"

enum MMScreen { SCR_HOME = 0, SCR_CHATS, SCR_MAP, SCR_NODES, SCR_TOOLS, SCR_THREAD, SCR_KEYBOARD, SCR_CAL, SCR_SETUP, SCR_NEWCHAT, SCR_CONTACTS, SCR_REPEATER, SCR_THEME, SCR_MAPSET, SCR_RADIOCUSTOM, SCR_DISPLAY, SCR_QR, SCR_PINGTARGET, SCR_CONTROLS, SCR_CLOCK, SCR_CLEARPINGS, SCR_NODEINFO, SCR_ROTATE, SCR_DELCONTACT, SCR_SWITCHFW, SCR_ABOUT, SCR_ADDMENU, SCR_N };
#define MM_TABS 5

struct MMSettings {
  uint8_t bright = 80;       // %
  uint16_t sleepS = 60;      // 0 = never
  bool mapLight = false;     // light map (built-in map and SD tiles)
  uint8_t spreadIdx = 2;     // coverage spread step (MM_SPREAD_MI)
  uint8_t joinIdx = 3;       // join back-to-back pings step (MM_JOIN_MI)
  uint8_t spotKeep = 4;      // pings kept within one spot (0 = no limit)
  uint8_t spotIdx = 2;       // spot size step (MM_SPOT_FT)
  uint8_t saverKind = 0;     // screensaver: 0 off, 1 Matrix, 2 Live map, 3 Logo, 4 Mesh status, 5 Radar
  uint8_t saverIdx = 1;      // screensaver after (MM_SAVER_S)
  uint8_t ballMode = 0;      // T-Deck trackball: 0 original (up/down in order), 1 directional (nearest in that direction)
  bool suggest = true;       // show hashtag channels heard nearby
  uint8_t kbLight = 2;       // T-Deck keyboard light: 0 on, 1 off, 2 only while typing
  bool osk = true;           // T-Deck: on-screen keyboard (off = type on the real keyboard only)
};
static const uint16_t MM_SAVER_S[] = {30, 60, 120, 300, 600};     // screensaver after, seconds
#define MM_N_SAVER 5
static const uint16_t MM_OFF_S[] = {60, 300, 600, 1800, 0};       // screen off after, seconds (0 = never)
#define MM_N_OFF 5
static const char* const MM_SAVER_NAMES[7] = {"Off", "Matrix", "Map", "Logo", "Status", "Radar", "Mesh"};
static const uint8_t MM_SAVER_ORDER[7] = {0, 1, 6, 2, 3, 4, 5};   // as shown on the Display page
static const int MM_SPOT_FT[] = {100, 250, 500, 1000, 2000};
#define MM_N_SPOT 5
static const float MM_SPREAD_MI[] = {0.1f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f};   // like the phone app's "Coverage spread"
static const float MM_JOIN_MI[] = {0, 0.25f, 0.5f, 1.0f, 2.0f};               // 0 = off
#define MM_N_SPREAD 6
#define MM_N_JOIN 5

struct MMConv {
  bool dm; int16_t ch; uint8_t key[6];
  char name[32];
  int last;                  // index into model msg ring (0 = newest), -1 none
  int unread;
};

// Street-map tiles (T-Deck SD card): 256x256 RGB565 slippy tiles, z/x/y like OpenStreetMap.
struct MMTiles {
  int zMin = 99, zMax = -1;      // zoom levels present (zMax < 0: no map)
  bool hasLight = false;         // a light set of tiles is on the card too
  virtual const uint16_t* get(int z, int x, int y) = 0;   // nullptr if that tile isn't there
  virtual void setLight(bool light) {}                     // switch tile sets (dark / light)
  virtual ~MMTiles() {}
};

// things you can press (recorded while drawing; taps and the trackball both use them)
enum MMHit : uint8_t { H_NONE = 0, H_NAV, H_BACK, H_SEG, H_ROW, H_ADD, H_NEWCHAT, H_SEARCH, H_COMPOSE, H_SEND,
  H_PASS, H_LOGIN, H_GUEST, H_PIN, H_REFRESH, H_FIND, H_CMD, H_CMDLINE, H_CMDSEND,
  H_GPS, H_ZOOMIN, H_ZOOMOUT, H_CENTER, H_LIGHT, H_MAPSET, H_MAPBIG, H_KBLIGHT, H_OSK, H_KBCANCEL, H_KBSEND, H_PING, H_AUTO, H_DELPING, H_CARD,
  H_TOOL, H_THEME, H_SL_SPREAD, H_SL_JOIN, H_SL_KEEP, H_SL_SPOT, H_SL_POWER, H_STEP, H_APPLY, H_APPLYCUSTOM,
  H_NAME, H_REGION, H_HASH,
  H_SAVER, H_SL_BRIGHT, H_SL_SAVERT, H_SL_OFF, H_PREVIEW, H_TARGET, H_TARGETROW, H_FOUNDADD, H_RLOGIN, H_RGUEST, H_RPASS, H_SUGGEST, H_BALLMODE, H_TOUCHCAL, H_CLOCK, H_CLKSTEP, H_CLKSET, H_CLEARPINGS, H_CLEARGO, H_CANCEL,
  H_INFOMAP, H_INFOBTN, H_TRACK, H_LOCALLOW, H_LOCMENU, H_LOCSEND, H_LOCASK, H_MSGLOC, H_DRIVE, H_ROTPICK, H_DELASK, H_DELGO, H_SWITCHGO, H_WHEREINFO, H_WHEREDEL, H_SELECT, H_SELALL, H_SELDEL, H_SELDONE, H_PLUS, H_ADDOPT, H_THNAME, H_MSGINFO, H_MSGCLOSE, H_RESETROUTE, H_FINDROUTE, H_SHARENEAR, H_SETTAB, H_AUTOADD, H_ADVLOC, H_SCOPE, H_PINMODE, H_PINSET, H_ALERT, H_SL_VOL, H_ALERTTEST, H_KEYSAVE, H_KEYLOAD, H_CSEARCH, H_PAGESET };
enum { KB_MSG = 0, KB_PASS, KB_CLI, KB_NAME, KB_CHAN, KB_SEARCH, KB_ROOM, KB_ADDKEY, KB_ADDNAME, KB_SCOPE, KB_PIN, KB_CSEARCH };
#define MM_MAX_TGT 72

class MMView {
public:
  MMView(MMFrameBuffer& g, MMModel& m, MMSettings& s) : g(g), m(m), s(s) {}

  MMScreen screen = SCR_HOME;
  int calStep = 0;
  MMTiles* tiles = nullptr;      // set when an SD card map is found
  // Trackball navigation (T-Deck): things you can tap register here while drawing;
  // the ball moves a highlight through them and its click taps the highlighted one.
  bool hwNav = false;
  bool pingSel = false; int32_t selLat = 0, selLon = 0; uint32_t selTs = 0; uint8_t selHeard = 0; int8_t selSnr4 = 0;   // tapped ping on the map
  bool pickPing(int x, int y);
  bool personSel = false; uint8_t personKey[6] = {0};   // tapped person pin on the map
  bool pickPerson(int x, int y);
  bool pickPlace(int x, int y);
  int segRight = 0;             // segmented(): room left on the right (for a page's settings button)
  int setupTab = 0;             // Settings: 0 radio, 1 mesh, 2 phone, 3 sound, 4 backup
  char cSearch[24] = "";         // Contacts: search text
  int nodesMode = 0;             // Contacts tab: 0 people, 1 repeaters, 2 rooms, 3 heard (not added)
  bool selMode = false; uint8_t selKeys[MM_MAX_CONTACTS][6]; int nSel = 0;   // Contacts: select several, then delete
  bool delMulti = false;         // the delete page is for the selection, not one contact
  char addHex[68] = "";          // add by code: their public key, waiting for a name
  bool isSel(const uint8_t* k) { for (int i = 0; i < nSel; i++) if (!memcmp(selKeys[i], k, 6)) return true; return false; }
  void toggleSel(const uint8_t* k) { for (int i = 0; i < nSel; i++) if (!memcmp(selKeys[i], k, 6)) { memmove(selKeys[i], selKeys[i + 1], 6 * (nSel - i - 1)); nSel--; return; } if (nSel < MM_MAX_CONTACTS) memcpy(selKeys[nSel++], k, 6); }
  int chatsMode = 0;             // Chats tab: 0 DMs, 1 Channels, 2 Rooms, 3 Contacts
  // screensaver: drawn full screen instead of the normal screens while it's on
  bool saver = false; uint32_t saverStart = 0;
  int saverInterval() const { int k = s.saverKind; return k == 1 ? 120 : k == 2 ? 1000 : k == 4 ? 500 : 250; }   // ms between frames
  bool isRoomKey(const uint8_t* key) const;
  bool cursorGliding() const { return false; }
  bool roomLoggedIn(const uint8_t* key) const;
  char search[24] = "";         // Contacts search
  MMAction ballClick();

  void draw();
  MMAction tap(int x, int y);
  void drag(int dy, int dx = 0); // finger moved (positive = down / right)
  bool mapFollow = true;         // Map: stay centered on me. Dragging the map lets go; the target button locks on again
  bool mapPreview = false;       // Map: showing the shifted old picture while a finger drags; needs a real redraw soon
  void toggleFollow();
  void nextTab();
  void prevTab();
  // Hardware keyboard (T-Deck): one character. '\r' = send, '\b' = delete.
  MMAction key(char c);
  // Trackball (T-Deck): dy = -1 up / +1 down, dx = -1 left / +1 right
  void ball(int dx, int dy);
  void ballMove(int dx, int dy);
  void goTo(int t, int dy);
  int stepRow = 0;
  bool wantsFastRedraw() const { return screen == SCR_HOME || (screen == SCR_MAP && m.pinging); }
  void toast(const char* t, uint32_t ms = 1800);
  void openConv(bool dm, int16_t ch, const uint8_t* key);
  static void calTarget(int i, int& x, int& y);
  void setOrientation(bool portrait);
  void openSetup();
  int unreadTotal();

private:
  struct Tgt { int16_t x, y, w, h; bool seg, focusable; uint8_t id; int16_t arg; };   // seg: a tab across the top of a screen
  Tgt tgts[MM_MAX_TGT]; int nTgt = 0, focus = -1; MMScreen focusScr = SCR_HOME;
  uint8_t focusId = 0; int16_t focusArg = 0; int focusY = 0;
  bool pageOn = false; int pageBot = 0, lastScr = -1;   // scrolling pages: is this one, how far down it drew, last screen drawn
  bool pageScroll() const;
  int listY0 = -1, listY1 = -1;   // the scrolling list on this screen (from listBegin), -1 none   // the highlighted button by what it is, so a scroll can't move it to another
  void tgt(int x, int y, int w, int h, bool seg = false);
  void hit(uint8_t id, int16_t arg, int x, int y, int w, int h, bool focusable = true, bool seg = false);
  MMAction act(const Tgt& t, int x, int y);
  void openKeyboard(int mode, const char* start = nullptr);
  int listBegin(int scr, int y0, int y1, int total);
  // building blocks from the layout spec
  void txt(int x, int ymid, const char* s, const AAFont* f, uint16_t c, int align = 0, int maxW = 0);
  void rect(int x, int y, int w, int h, int fill, int stroke = -1, int r = 0);
  void icon(const char* name, int x, int y, uint16_t c);
  void btn(uint8_t id, int16_t arg, int x, int y, int w, int h, const char* label, bool primary, const char* ic = nullptr, const AAFont* f = nullptr, int color = -1);
  void iconBtn(uint8_t id, int16_t arg, int x, int y, const char* ic, int w = 24, int h = 24, bool on = false);
  void segmented(int y, const char* const* labels, int n, int sel, uint8_t id);
  void input(uint8_t id, int x, int y, int w, int h, const char* value, const char* placeholder, const char* ic = nullptr, bool clear = false, bool cursor = false);
  void title(const char* s, int y);
  void slider(uint8_t id, int x, int y, int w, float frac, const char* label, const char* val, int rowh);
  int chatRows(int* idx);
  int nodeRows(int16_t* kind, int16_t* idx);
  int nodeRowsAll(int16_t* kind, int16_t* idx);   // Nodes tab rows: kind 0 = heard node, 1 = saved repeater        // rows for the current Chats tab (conv or contact indexes)
  MMAction kbSubmit();
  void kbCancel();
  void openKb(int mode);   // 0 thread, 1 pass, 2 cli
  MMFrameBuffer& g; MMModel& m; MMSettings& s;
  int scroll[SCR_N] = {0};
  int maxScroll[SCR_N] = {0};
  char roomPass[24] = "";
  // thread
  bool thDM = false; int16_t thCh = 0; uint8_t thKey[6] = {0};
  // keyboard
  char kb[MM_TEXT_LEN] = "";
  int kbLen = 0; bool shift = true, sym = false, kbName = false, kbChan = false, kbPass = false, kbCli = false, kbSearch = false, kbRoom = false, kbAddKey = false, kbAddName = false, kbScope = false, kbPin = false, kbCSearch = false;
  uint32_t keyLoadAsk = 0;          // Backup: restore needs a second tap within a few seconds
  int homeCardH = 98;
  // map view: center, whether it was ever set, scale of the last frame, last drag time
  uint8_t infoKey[6] = {0};       // node shown on the info page
  // back = the screen you were actually on (not a fixed parent)
  struct NavEnt { uint8_t scr; bool dm; int16_t ch; uint8_t key[6], info[6]; };
  NavEnt navStack[12]; int nNav = 0; NavEnt navCur = {255, false, 0, {0}, {0}}; bool navBacking = false;
  NavEnt navNow() const { NavEnt e; e.scr = (uint8_t)screen; e.dm = thDM; e.ch = thCh; memcpy(e.key, thKey, 6); memcpy(e.info, infoKey, 6); return e; }
  static bool navSame(const NavEnt& a, const NavEnt& b) {
    if (a.scr != b.scr) return false;
    if (a.scr == SCR_THREAD) return a.dm == b.dm && (a.dm ? !memcmp(a.key, b.key, 6) : a.ch == b.ch);
    if (a.scr == SCR_NODEINFO || a.scr == SCR_DELCONTACT) return !memcmp(a.info, b.info, 6);
    return true;
  }
  static bool navSkip(uint8_t s) { return s == SCR_KEYBOARD || s == SCR_CAL || s == SCR_DELCONTACT || s == SCR_CLEARPINGS || s == SCR_ROTATE || s == SCR_SWITCHFW; }   // in-between steps: back never lands on them
  void navTrack();
  bool navPop();
  int msgInfo = -1;                // thread: the message whose path is shown (index into msgs)
  bool locMenu = false;            // thread: the send / ask location card is open
  int32_t mapLat = 0, mapLon = 0; bool mapSet = false; float mapMpp = 0; uint32_t panMs = 0;
  // radio setup screen
  int suPreset = 0, suPower = 10, suHash = 3;   // preset 0 = USA/Canada, 1 = custom
  float suFreq = 910.525f; int suBwI = 0, suSf = 7, suCr = 5;
  int pressX = -1, pressY = -1; uint32_t pressMs = 0;
  char sendBuf[MM_TEXT_LEN];
  // toast
  char toastTxt[48] = ""; uint32_t toastUntil = 0;
  // conversations
  MMConv convs[MM_MAX_CHANS + 16]; int nConvs = 0;
  // home rows -> message index, for taps
  int homeRows[6] = {-1, -1, -1, -1, -1, -1};

  void buildConvs();
  bool msgInThread(MMMsg& mm);

  void drawStatus();
  void drawTabs();
  void drawHome();
  void drawChats();
  void drawThread();
  void drawNodes();
  int sortNodes(int* order);
  void drawMap();
  void drawTools();
  void drawKeyboard();
  void drawCal();
  void drawSetup();
  void drawTheme();
  void drawMapSet();
  void drawRadioCustom();
  void drawNewChat();
  void drawContacts();
  void drawRepeater();
  void drawNodeInfo();
  void drawRotate();
  void drawDelContact();
  void drawSwitchFw();
  void drawAbout();
  void drawAddMenu();
  void drawSetupMesh(); void drawSetupPhone(); void drawSetupSound(); void drawSetupBackup(); void drawSetupKeys(); void drawTyping();
  void drawMsgInfo(const MMMsg& mm, int iy);
  void hopName(uint8_t b, char* out, int n);
  void openInfo(const uint8_t* key) { memcpy(infoKey, key, 6); screen = SCR_NODEINFO; scroll[SCR_NODEINFO] = 0; }
  void viewOnMap(int32_t la, int32_t lo) { mapSet = true; mapFollow = false; mapLat = la; mapLon = lo; pingSel = false; screen = SCR_MAP; }
  void distStr(int32_t la, int32_t lo, char* out, int n);   // "4.2 mi NE of you"
  void drawDisplay();
  void drawControls();
  void drawClock();
  void drawClearPings();
  int clearStep = 0;
  uint32_t clkEdit = 0;          // Set clock screen: the time being edited (local)
  void drawQR();
  void drawPingTarget();
  int targetRows(int* idx);
  void drawSaver();
  void saverMatrix();
  void saverMesh();
  void saverMap();
  void saverLogo();
  void saverStatus();
  void saverRadar();
  void trafficLanes(int x, int y, int w, int h, int laneh, bool header);
  void logoMark(int x, int y, int size, uint16_t c, int pulse);
  void thumb(int kind, int x, int y, uint16_t fg);
  void dispSlider(uint8_t id, const char* label, const char* val, int idx, int n, int y);
  void clockStr(char* out, char* date);
  int repContacts(int* idx);
  void drawBaseMap(float lat0, float lon0, float mpp, int cx, int cy);
  int drawTiles(double lat0, double lon0, int z, int cx, int cy);
  int nZoom();
  void drawToast();

  // helpers
  void text(int x, int y, const char* s, uint16_t c, const AAFont* f);
  int textW(const char* s, const AAFont* f);
  void textFit(int x, int y, int maxW, const char* s, uint16_t c, const AAFont* f);
  void textCenter(int cx, int y, const char* s, uint16_t c, const AAFont* f);
  void avatar(int x, int y, int size, const char* name, bool hash, int color = -1);
  void card(int x, int y, int w, int h, uint16_t c);
  void button(int x, int y, int w, int h, const char* label, uint16_t bg, uint16_t fg);
  int wrap(const char* s, int maxW, const AAFont* f, char lines[][64], int maxLines);
  int para(int cx, int y, int w, const char* s, const AAFont* f, uint16_t c, int lh, int maxLines = 3);
  void ago(uint32_t ms, char* out);
  const char* keyAt(int x, int y, int& kx, int& kw, int& row);
};

uint16_t mmHue(const char* name);
uint16_t mmTypeColor(uint8_t type);
const char* mmTypeName(uint8_t type);
