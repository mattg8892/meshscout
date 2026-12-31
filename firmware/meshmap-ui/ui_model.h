// MeshMap on-device UI: data the screens draw. Plain C++ (no MeshCore types)
// so the same drawing code also builds on a PC for screenshots.
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>

#define MM_MAX_MSGS   64
#define MM_MAX_PKTS   240
#define MM_MAX_NODES  32
#define MM_MAX_PINS   16
#define MM_MAX_CHANS  40
#define MM_TEXT_LEN   160

// Packet types (MeshCore payload type, header bits 2..5)
enum { PT_REQ = 0, PT_RESP, PT_TXT, PT_ACK, PT_ADVERT, PT_GRP_TXT, PT_GRP_DATA, PT_ANON,
       PT_PATH, PT_TRACE, PT_MULTI, PT_CTRL, PT_RAW = 15 };

struct MMPkt {
  uint32_t ms;       // millis() when heard
  int16_t snr4;      // SNR x4
  int16_t rssi;
  uint8_t type, route, hops, len;
};

struct MMMsg {
  int16_t ch;              // channel index, or -1 for a direct message
  uint8_t key[6];          // DM: contact public key prefix
  char from[32];
  char text[MM_TEXT_LEN];
  uint32_t ms;             // millis() when stored
  uint32_t ts;             // sender timestamp (epoch) if known
  int16_t snr4;
  uint8_t hops;            // 0xFF = direct route
  bool out, unread;
  uint8_t pathN, pathSz;   // flood messages: the repeaters it came through (first byte of each hop's hash)
  uint8_t path[12];
};

struct MMNode {
  uint8_t key[6];
  char name[32];
  uint8_t type;            // 1 chat, 2 repeater, 3 room, 4 sensor
  uint8_t hops;
  int16_t snr4;
  uint32_t ms;
  int32_t lat, lon;
  bool inContacts;
};

struct MMChan { int16_t idx; char name[32]; };
struct MMContact { uint8_t key[6]; char name[24]; uint8_t type; uint8_t flags; int32_t lat, lon; uint8_t route; };   // route: 0 = none saved (messages go by flood), else hops + 1   // flags: MeshCore contact flags (0x02|0x04 = may ask my location)
#define MM_CFLAG_LOC 0x06
// where someone is: from a location they sent, an answer to "ask location", or tracking
#define MM_MAX_WHERE 8
#define MM_TRAIL 16
struct MMWhere {
  uint8_t key[6]; char name[24];
  int32_t lat, lon; uint32_t ms;          // last known spot and when we got it (0 = never)
  uint8_t src;                            // 1 they sent it, 2 they answered a request
  uint8_t trackMin;                       // 0 = not tracked, else ask every N minutes
  uint32_t nextAsk; bool asking, noAnswer, noShare;
  int32_t trail[MM_TRAIL][2]; uint8_t nTrail, trailHead;
};
#define MM_MAX_CONTACTS 350   // same as the radio's own contact list (MAX_CONTACTS), so every contact shows up

#define MM_MAX_PINGS  200
#define MM_MAX_TRACK  240
#define MM_MAX_PLACES 48

struct MMPing {            // one coverage ping
  int32_t lat, lon;        // degrees x 1e6
  uint32_t ms;
  uint8_t heard;           // repeaters that heard it
  int8_t bestSnr4;
  char best[18];           // best repeater's name
  uint32_t ts;             // radio clock (epoch) when pinged, 0 if unknown
  uint8_t bestKey[4], bestKeyLen;   // best repeater's key prefix (for the phone app)
};
// Every ping ever, from the SD card log (T-Deck). 16 bytes each, kept in PSRAM, oldest first.
struct MMHist { int32_t lat, lon; uint32_t ts; int8_t bestSnr4; uint8_t heard; uint8_t flags; uint8_t pad; };   // flags bit 0: deleted
struct MMPlace { int32_t lat, lon; char name[20]; uint8_t type; uint8_t key[6]; };
// a hashtag channel we're not on, found by decoding a message heard on the air
struct MMFound { char name[24]; char from[24]; char text[96]; uint32_t ms; uint16_t n; };
#define MM_MAX_FOUND 12

// Remote repeater admin session (login, status, neighbors, console)
struct MMRepNeigh { uint8_t key[6]; char name[24]; int16_t snr4; uint32_t secsAgo; };
struct MMRepLog { char cmd[40]; char reply[120]; bool ok; };
struct MMRep {
  uint8_t key[6]; char name[32];
  uint8_t state;                 // 0 logged out, 1 logging in, 2 logged in, 3 failed
  bool admin, busy;
  char msg[64];                  // last error / progress
  uint8_t tab;                   // 0 status, 1 neighbors, 2 console
  // status (from GET_STATUS)
  bool haveStatus; uint32_t statusMs;
  uint16_t battMv, queue, errors; int16_t noise, lastRssi, lastSnr4;
  uint32_t recv, sent, airSecs, upSecs, sentFlood, sentDirect, recvFlood, recvDirect; uint16_t dupDirect, dupFlood;
  bool haveRx; uint32_t rxAirSecs, badPkts;   // newer repeater firmware only
  // neighbors
  bool haveNeigh; uint16_t neighTotal; MMRepNeigh neigh[20]; int nNeigh;
  // console
  MMRepLog log[8]; int nLog;
};

struct MMModel {
  // radio / device
  char nodeName[32] = "Meshscout";
  float freq = 0, bw = 0; uint8_t sf = 0, cr = 0; int8_t txPower = 0; uint8_t hashMode = 0;
  uint16_t battMv = 0;
  bool phone = false, ble = true, clockOk = true; uint32_t nowEpoch = 0;
  uint32_t blePin = 0;
  // Settings > Mesh / Phone / Sound / Backup (filled in by UITask)
  uint8_t autoAdd = 0;          // bits: 1 people, 2 repeaters, 4 rooms, 8 sensors (MeshCore autoadd_config)
  bool advLoc = false;          // put my GPS position in my adverts
  char scopeName[32] = "";      // region (flood scope) my floods stay inside; "" = everywhere
  bool pinFixed = false; uint32_t fixedPin = 0;
  bool alertOn = true; uint8_t alertVol = 6;   // new-message sound, volume 1-10
  bool sdOk = false; char keySaved[24] = "";   // SD card present; when the key was last saved there
  bool dualBoot = false;
  char version[24] = "";
  char dbg[64] = "";            // About page: memory numbers, to chase crashes and corruption
  uint32_t nowMs = 0;

  MMPkt pkts[MM_MAX_PKTS]; int nPkts = 0, pktHead = 0;   // ring
  MMMsg msgs[MM_MAX_MSGS]; int nMsgs = 0, msgHead = 0;
  MMNode nodes[MM_MAX_NODES]; int nNodes = 0;
  MMChan chans[MM_MAX_CHANS]; int nChans = 0;
  MMContact contacts[MM_MAX_CONTACTS]; int nContacts = 0;
  bool hasPublic = true;

  // GPS + coverage mapping
  bool gpsAvail = false, gpsOn = false, gpsFix = false;
  uint8_t sats = 0;
  int32_t lat = 0, lon = 0;
  MMPing pings[MM_MAX_PINGS]; int nPings = 0, pingHead = 0;
  MMHist* hist = nullptr; volatile int nHist = 0; int histCap = 0, histHeard = 0, histDel = 0; uint32_t histBase = 0;   // histBase: file record of hist[0]   // full ping history (SD), or none
  int32_t track[MM_MAX_TRACK][2]; int nTrack = 0, trackHead = 0;
  MMPlace places[MM_MAX_PLACES]; int nPlaces = 0;
  MMRep rep;                     // the repeater open on the Repeater screen
  // My repeaters: pinned to the top of the Nodes lists, saved on the radio
  uint8_t pins[MM_MAX_PINS][6]; int nPins = 0;
  bool isPinned(const uint8_t* key) const {
    for (int i = 0; i < nPins; i++) if (!memcmp(pins[i], key, 6)) return true;
    return false;
  }
  bool setPin(const uint8_t* key, bool on) {    // returns true if it changed
    for (int i = 0; i < nPins; i++) if (!memcmp(pins[i], key, 6)) {
      if (on) return false;
      memmove(pins[i], pins[i + 1], (nPins - i - 1) * 6); nPins--; return true;
    }
    if (!on || nPins >= MM_MAX_PINS) return false;
    memcpy(pins[nPins++], key, 6); return true;
  }
  bool hasMapChannel = false, autoPing = false, pinging = false;
  bool driveOnly = false; uint32_t driveTs = 0;
  uint8_t rot = 3;                 // screen rotation (T-Deck: 3 normal landscape, 1 upside down, 0 / 2 portrait)   // map shows only this drive's pings (since Auto went on / the first ping)
  uint32_t pingStartMs = 0, pingWindowMs = 10000;
  uint8_t liveHeard = 0;
  char lastResult[48] = "";
  int zoom = 2;
  char mapNote[40] = "";
  uint8_t pubKey[32] = {0};     // this radio's public key (Share my contact)
  // ping target: a repeater whose coverage you map (all zero = any repeater)
  uint8_t target[6] = {0}; char targetName[24] = "";
  bool hasTarget() const { for (int i = 0; i < 6; i++) if (target[i]) return true; return false; }
  uint32_t lastPingMs = 0; int32_t lastPingLat = 0, lastPingLon = 0;
  // hashtag channels heard nearby that you're not on, and private channel traffic
  MMFound found[MM_MAX_FOUND]; int nFound = 0; uint32_t privMsgs = 0;
  // rooms (room servers): which ones are logged in this session, and the login in progress
  uint8_t roomOk[8][6]; int nRoomOk = 0;
  MMWhere where[MM_MAX_WHERE]; int nWhere = 0;
  MMWhere* findWhere(const uint8_t* key) { for (int i = 0; i < nWhere; i++) if (!memcmp(where[i].key, key, 6)) return &where[i]; return nullptr; }
  MMWhere& whereFor(const uint8_t* key, const char* nm) {
    MMWhere* w = findWhere(key);
    if (!w) {
      int slot = nWhere < MM_MAX_WHERE ? nWhere++ : -1;
      if (slot < 0) { slot = 0; for (int i = 0; i < nWhere; i++) if (!where[i].trackMin && where[i].ms < where[slot].ms) slot = i; }   // drop the oldest untracked
      w = &where[slot]; memset(w, 0, sizeof(MMWhere)); memcpy(w->key, key, 6);
    }
    if (nm && nm[0]) { strncpy(w->name, nm, sizeof(w->name) - 1); w->name[sizeof(w->name) - 1] = 0; }
    return *w;
  }
  void setWhere(const uint8_t* key, const char* nm, int32_t la, int32_t lo, uint8_t src) {
    MMWhere& w = whereFor(key, nm);
    bool moved = !w.nTrail || labs(w.trail[(w.trailHead + MM_TRAIL - 1) % MM_TRAIL][0] - la) > 60 || labs(w.trail[(w.trailHead + MM_TRAIL - 1) % MM_TRAIL][1] - lo) > 60;
    if (moved) { w.trail[w.trailHead][0] = la; w.trail[w.trailHead][1] = lo; w.trailHead = (w.trailHead + 1) % MM_TRAIL; if (w.nTrail < MM_TRAIL) w.nTrail++; }
    w.lat = la; w.lon = lo; w.ms = nowMs ? nowMs : 1; w.src = src; w.noAnswer = w.noShare = false;
  }
  uint8_t roomKey[6] = {0}; uint8_t roomState = 0; char roomMsg[80] = "";   // state: 0 idle, 1 logging in, 3 failed        // SD card map status (T-Deck), shown on the map when there's no street map

  MMPing& ping(int i) { return pings[(pingHead - 1 - i + MM_MAX_PINGS) % MM_MAX_PINGS]; }
  void addPing(const MMPing& p) {
    pings[pingHead] = p; pingHead = (pingHead + 1) % MM_MAX_PINGS;
    if (nPings < MM_MAX_PINGS) nPings++;
  }
  void addTrack(int32_t la, int32_t lo) {
    track[trackHead][0] = la; track[trackHead][1] = lo; trackHead = (trackHead + 1) % MM_MAX_TRACK;
    if (nTrack < MM_MAX_TRACK) nTrack++;
  }

  // ring helpers: i = 0 is the newest
  const MMPkt& pkt(int i) const { return pkts[(pktHead - 1 - i + MM_MAX_PKTS) % MM_MAX_PKTS]; }
  MMMsg& msg(int i) { return msgs[(msgHead - 1 - i + MM_MAX_MSGS) % MM_MAX_MSGS]; }

  void addPkt(const MMPkt& p) {
    pkts[pktHead] = p; pktHead = (pktHead + 1) % MM_MAX_PKTS;
    if (nPkts < MM_MAX_PKTS) nPkts++;
  }
  // When full, the oldest channel message makes room, so a busy channel can't push your direct
  // messages out (they used to vanish from the DM list). Only if every slot is a DM does the oldest DM go.
  void revMsgs(int a, int b) { MMMsg t; while (a < b) { t = msgs[a]; msgs[a] = msgs[b]; msgs[b] = t; a++; b--; } }
  MMMsg& addMsg() {
    if (nMsgs < MM_MAX_MSGS) {
      MMMsg& m = msgs[msgHead]; msgHead = (msgHead + 1) % MM_MAX_MSGS; nMsgs++;
      memset(&m, 0, sizeof(m));
      return m;
    }
    if (msgHead) {   // full: put the oldest at [0] and the newest at [MAX-1]
      // rotate in place (three reversals), so no second copy of the list is needed
      revMsgs(0, msgHead - 1); revMsgs(msgHead, MM_MAX_MSGS - 1); revMsgs(0, MM_MAX_MSGS - 1); msgHead = 0;
    }
    int drop = 0;
    for (int i = 0; i < MM_MAX_MSGS; i++) if (msgs[i].ch >= 0) { drop = i; break; }
    memmove(&msgs[drop], &msgs[drop + 1], sizeof(MMMsg) * (MM_MAX_MSGS - 1 - drop));
    MMMsg& m = msgs[MM_MAX_MSGS - 1];
    memset(&m, 0, sizeof(m));
    return m;
  }
  MMNode& node(const uint8_t* key) {
    for (int i = 0; i < nNodes; i++) if (!memcmp(nodes[i].key, key, 6)) return nodes[i];
    int slot = nNodes;
    if (nNodes < MM_MAX_NODES) nNodes++;
    else {  // replace the oldest
      slot = 0;
      for (int i = 1; i < nNodes; i++) if (nodes[i].ms < nodes[slot].ms) slot = i;
    }
    memset(&nodes[slot], 0, sizeof(MMNode));
    memcpy(nodes[slot].key, key, 6);
    return nodes[slot];
  }
  const char* chanName(int idx) const {
    for (int i = 0; i < nChans; i++) if (chans[i].idx == idx) return chans[i].name;
    return "Channel";
  }
  int packetsInLast(uint32_t ms) const {
    int n = 0;
    for (int i = 0; i < nPkts; i++) { if (nowMs - pkt(i).ms > ms) break; n++; }
    return n;
  }
};

// A shared location in a message: "Location: 42.58471,-87.82120" (ours) or "geo:42.58471,-87.82120".
#define MM_LOC_PREFIX "Location: "
static inline bool mmParseLoc(const char* t, int32_t& la, int32_t& lo) {
  const char* p = strstr(t, MM_LOC_PREFIX); if (p) p += sizeof(MM_LOC_PREFIX) - 1;
  else { p = strstr(t, "geo:"); if (!p) return false; p += 4; }
  char* e; double a = strtod(p, &e); if (e == p) return false;
  while (*e == ' ') e++; if (*e != ',') return false; e++;
  char* e2; double b = strtod(e, &e2); if (e2 == e) return false;
  if (a < -90 || a > 90 || b < -180 || b > 180 || (a == 0 && b == 0)) return false;
  la = (int32_t)(a * 1e6); lo = (int32_t)(b * 1e6); return true;
}

// What a tap asks the firmware to do
enum MMActionType { ACT_NONE = 0, ACT_SEND_CHAN, ACT_SEND_DM, ACT_ADVERT_ZERO, ACT_ADVERT_FLOOD,
                    ACT_CALIBRATE, ACT_SWITCH_FW, ACT_BRIGHTNESS, ACT_TIMEOUT, ACT_SAVE_SETTINGS,
                    ACT_PING, ACT_GPS_TOGGLE, ACT_AUTO_TOGGLE,
                    ACT_SET_NAME, ACT_APPLY_RADIO, ACT_ROTATE, ACT_THEME, ACT_PING_DEL, ACT_NODE,
                    ACT_JOIN_HASHTAG, ACT_ADD_PUBLIC,
                    ACT_REP_LOGIN, ACT_REP_STATUS, ACT_REP_NEIGH, ACT_REP_CLI, ACT_REP_OPEN, ACT_PIN_TOGGLE,
                    ACT_SAVER_PREVIEW, ACT_SET_CLOCK, ACT_PING_CLEAR, ACT_SET_TARGET, ACT_ROOM_LOGIN, ACT_ROOM_OPEN,
                    ACT_SEND_LOC, ACT_ASK_LOC, ACT_TRACK_SET, ACT_LOC_ALLOW, ACT_DEL_CONTACT, ACT_DEL_WHERE, ACT_DEL_SELECTED, ACT_ADD_BY_KEY, ACT_RESET_PATH,
                    ACT_FIND_ROUTE, ACT_SHARE_NEAR, ACT_SET_AUTOADD, ACT_SET_ADVLOC, ACT_SET_SCOPE, ACT_SET_PIN, ACT_SOUND, ACT_KEY_SAVE, ACT_KEY_LOAD };   // track: ch = minutes; allow: ch = 0/1
struct MMAction {
  MMActionType type = ACT_NONE;
  int16_t ch = -1;
  uint8_t key[6] = {0};
  const char* text = nullptr;
  int8_t power = 0; uint8_t hash = 0, preset = 0;
  float freq = 0, bw = 0; uint8_t sf = 0, cr = 0;   // custom radio (preset 1)
  int32_t lat = 0, lon = 0; uint32_t ts = 0;          // ping to delete
};

void mmSetTheme(int id);        // 0 Meshscout, 1 8-bit, 2 Matrix, 3 Field, 4 Clean, 5 Night (table in ui_view.cpp)
int mmTheme();
int mmThemeCount();
const char* mmThemeName(int id);
