// MeshMap on-device UI for the MeshCore companion firmware (Heltec V4 + TFT touch).
// Replaces companion-new's UITask: same interface, our own screens.
#pragma once
#include <MeshCore.h>
#include <Arduino.h>
#include <helpers/ui/DisplayDriver.h>
#include <helpers/SensorManager.h>
#include <helpers/BaseChatMesh.h>
#include <helpers/MultiSerialInterface.h>
#include <helpers/ui/AbstractUITask.h>
#include <helpers/CompanionNodePrefs.h>
#include "MeshMapTFT.h"
#include "ui_view.h"
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

class UITask : public AbstractUITask {
  DisplayDriver* _display;
  MeshMapTFT* _tft = nullptr;
  SensorManager* _sensors = nullptr;
  NodePrefs* _node_prefs = nullptr;
  BaseChatMesh* the_mesh = nullptr;
  uint32_t _ble_pin = 0;

  uint16_t* _fbmem = nullptr;
  MMFrameBuffer* _fb = nullptr;
  MMView* _view = nullptr;
  MeshMapTouch _touch;
#ifdef MESHMAP_TDECK
  MeshMapKeys _keys;
  uint32_t _nextKeys = 0;
#endif

  // touch state
  bool _down = false, _dragging = false, _wakeTouch = false;
  MMScreen _downScr = SCR_HOME;
  int _sx = 0, _sy = 0, _lastX = 0, _lastY = 0, _upCount = 0;
  long _rawSumX = 0, _rawSumY = 0; int _rawN = 0;
  int _calRaw[3][2];
  uint32_t _nextTouch = 0;

  // screen
  bool _screenOn = true, _dirty = true;
  uint32_t _lastInput = 0, _lastDraw = 0, _nextSync = 0, _nextBatt = 0;

  void loadSettings();
  void saveSettings();
  void mapTouch(int rx, int ry, int& x, int& y);
  void wake();
  void wakeMsg();            // a message came in: screen on if it was off (a screensaver stays)
  void setSaver(bool on);
  void sync();
  void doAction(const MMAction& a);
  void handleTouch();
  void processInput();
  static void renderTask(void* arg);
  enum { EV_TAP = 1, EV_DRAG, EV_CAL, EV_BTN_CLICK, EV_BTN_LONG, EV_SWITCH, EV_KEY, EV_BALL, EV_LOCK };
  struct Ev { uint8_t type; int16_t x, y; };
  Ev _ev[16]; volatile int _evHead = 0, _evTail = 0;
  void queue(uint8_t type, int16_t x, int16_t y);
  SemaphoreHandle_t _lock = nullptr, _pushLock = nullptr;
  TaskHandle_t _renderTaskH = nullptr;
  volatile bool _wakeReq = false;
  uint32_t _discoverAt = 0;
  void finishCal();
  // coverage mapping
  int _mapIdx = -1; uint8_t _mapHash = 0;
  uint8_t _pingTag[4];
  struct Heard { uint8_t key[8]; uint8_t keyLen; int16_t snr4; };
  Heard _heard[16]; int _nHeard = 0;
  int32_t _lastPingLat = 0, _lastPingLon = 0;
  uint32_t _lastPingMs = 0, _nextTrack = 0, _nextPlaces = 0;
  struct Pending { ContactInfo c; bool used; };
  Pending _pending[12];
  // repeats of the last channel message we sent (shown under its bubble)
  MMMsg* _trkMsg = nullptr; uint8_t _trkHash = 0, _trkSig[6]; bool _trkHaveSig = false;
  uint32_t _trkUntil = 0; uint8_t _trkFirst[8]; int _trkN = 0;
  void trackOut(int ch);
  int _pktsInPing = 0, _ctrlInPing = 0; bool _sentOk = false;
  bool ensureMapChannel();
  bool addChannel(const char* name, const uint8_t* secret16);
  // repeater admin: one request at a time
  uint8_t _repKind = 0;          // 1 login, 2 status, 3 neighbors, 4 console
  uint32_t _repMatch = 0, _repUntil = 0, _neighAt = 0;
  bool _repRetried = false;
  char _repPass[32], _repCmd[40];
  bool repSend(uint8_t kind);
  void repTimeout();
  // room login (separate from the repeater session)
  bool _roomPending = false, _roomRetried = false; uint32_t _roomMatch = 0, _roomUntil = 0; char _roomTried[40] = "";
  char _roomPass[32];
  // DM retries, the way the MeshCore app does it: up to 3 retries after the first try, the last one
  // forgets the saved route and floods (which also learns the new route); a short random wait before each retry
  struct DmRetry { bool on; uint8_t key[6]; uint32_t ts, ack, due; uint8_t attempt; bool waiting; char text[164]; };
  DmRetry _retry[4] = {};
  void retryTick(uint32_t now);

  void roomLogin(const uint8_t* key, const char* pass, bool autoLogin);
  // location: "ask location" requests (MeshCore telemetry), tracked contacts
  struct LocReq { uint32_t tag, until; uint8_t key[6]; bool manual; };
  LocReq _locReq[4] = {};
  bool askLoc(const uint8_t* key, bool manual);
  bool onLocResponse(const ContactInfo& c, const uint8_t* data, uint8_t len);
  void locTick(uint32_t now);
  void loadTracked(); void saveTracked();
  // hashtag channels we're not on: names to try against channel messages heard on the air
  struct Cand { char name[24]; uint8_t secret[32]; uint8_t hash; };
  Cand* _cand = nullptr; int _nCand = 0;
  void loadCandidates();
  void tryDiscover(const uint8_t* payload, int len);
public:
  void clockSet() { _clockSure = true; _clkLastEpoch = 0; }
  void setAuthor(const uint8_t* prefix4) { if (prefix4) { memcpy(_author, prefix4, 4); _haveAuthor = true; } else _haveAuthor = false; }
private:
  uint8_t _author[4]; bool _haveAuthor = false;
  // clock: confirmed by the phone or GPS, or still the power-on guess
  bool _clockSure = false; uint32_t _clkLastEpoch = 0, _clkLastMs = 0, _advTimeEst = 0; uint8_t _advTimeKey[4];
public:
  bool onRepResponse(const ContactInfo& c, const uint8_t* data, uint8_t len);
  bool onRepCli(const ContactInfo& from, const char* text);
private:
  void startPing();
  void finishPing();
  void addHeard(const uint8_t* key, int keyLen, int16_t snr4);
  void loadPings();
  void loadMsgs();
  void keepPath(MMMsg& m, mesh::Packet* pkt);
  void chime(uint8_t vol);
  void saveMsgs();
  uint32_t _msgsDirtyAt = 0;
  void msgStored();
  void savePings();
  // Name book: every advert name heard, saved, so neighbor lists and ping results show names
  // for nodes that aren't contacts.
  void loadNames();
  void loadPins();
  // saved repeater passwords (like the phone app): auto login when a repeater is opened
  const char* savedPass(const uint8_t* key);
  void setSavedPass(const uint8_t* key, const char* pass);
  void loadPass();
  void savePassFile();
  bool _repAuto = false;
  void savePins();
  void saveNames();
  void noteName(const uint8_t* key, const char* name);
  bool nameFor(const uint8_t* key, int keyLen, char* out, int outLen);
  uint32_t _namesDirtyAt = 0;
  bool gpsEnabled();
  void setGps(bool on);

public:
  UITask(mesh::MainBoard* board, DisplayDriver* display = NULL) : AbstractUITask(board), _display(display) {}
  void begin(DisplayDriver* display, SensorManager* sensors, NodePrefs* node_prefs, MultiSerialInterface* serial,
             BaseChatMesh* mesh, uint32_t ble_pin, const char* ver, const char* build_date);

  // raw radio hook (every packet heard) and phone-sent messages, from the MyMesh patch
  void onRxRaw(float snr, float rssi, const uint8_t* raw, int len);
  void onPhoneSent(int ch, const uint8_t* key, const char* text, int len);

  // MeshEventListener
  void onMessageRecv(mesh::Packet* pkt, const ContactInfo& from, uint8_t txt_type, uint32_t sender_timestamp, const char* text) override;
  void onChannelMessageRecv(mesh::Packet* pkt, ChannelDetails& channel_details, const char* text) override;
  void onQueueSizeChanged(int offline_queue_size) override {}
  void onDiscoveredContact(ContactInfo& contact, bool is_new, uint8_t path_len, const uint8_t* path) override;
  void onControlDataRecv(const mesh::Packet* pkt) override;
  void onACKRecv(uint32_t ack_crc) override;
  void noteDmAck(uint32_t ack);   // remember the ACK we expect for the DM just stored
  uint32_t _nextAckCheck = 0;

  void notify(UIEventType t = UIEventType::none) override;
  void loop() override;
};
