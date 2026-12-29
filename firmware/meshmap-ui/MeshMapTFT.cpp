#include "MeshMapTFT.h"

bool MeshMapTFT::begin() {
  if (_on) return true;
  pinMode(PIN_TFT_LEDA_CTL, OUTPUT);
  digitalWrite(PIN_TFT_LEDA_CTL, LOW);
#ifdef MESHMAP_TDECK
  // everything on the bus must be deselected before the screen talks
  pinMode(P_LORA_NSS, OUTPUT); digitalWrite(P_LORA_NSS, HIGH);
  pinMode(39, OUTPUT); digitalWrite(39, HIGH);            // SD card CS
  pinMode(PIN_TFT_CS, OUTPUT); digitalWrite(PIN_TFT_CS, HIGH);
  spi.begin(P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI);       // the radio's later begin() is a no-op
  _tft.init(240, 320);
  _tft.setRotation(3);          // landscape, keyboard below (1 is upside down on the T-Deck)
#else
  _spi.begin(PIN_TFT_SCL, -1, PIN_TFT_SDA, PIN_TFT_CS);
  _tft.init(240, 320);
  _tft.setRotation(3);          // landscape, 320 x 240
#endif
  _tft.setSPISpeed(40000000);
  _tft.fillScreen(0x0841);
  _tft.setTextColor(0xFFFF);
  _tft.setTextSize(2);
  _on = true;
  setBrightness(_bright);
  return true;
}

void MeshMapTFT::push(const uint16_t* buf, int w, int h) {
  _tft.startWrite();
  _tft.setAddrWindow(0, 0, w, h);
  _tft.writePixels((uint16_t*)buf, w * h, true, false);
  _tft.endWrite();
}

#ifdef MESHMAP_TDECK
void MeshMapTFT::blSet(uint8_t level) {   // 0 off, 1..16
  const uint8_t steps = 16;
  if (level > steps) level = steps;
  if (level == 0) { digitalWrite(PIN_TFT_LEDA_CTL, LOW); delay(3); _blLevel = 0; return; }
  if (_blLevel == 0) { digitalWrite(PIN_TFT_LEDA_CTL, HIGH); _blLevel = steps; delayMicroseconds(30); }
  int from = steps - _blLevel, to = steps - level;
  int num = (steps + to - from) % steps;
  for (int i = 0; i < num; i++) { digitalWrite(PIN_TFT_LEDA_CTL, LOW); digitalWrite(PIN_TFT_LEDA_CTL, HIGH); }
  _blLevel = level;
}
#endif

void MeshMapTFT::setBrightness(uint8_t pct) {
  if (pct > 100) pct = 100;
  if (pct) _bright = pct;
  if (!_on) return;
#ifdef MESHMAP_TDECK
  blSet(pct == 0 ? 0 : 1 + (15 * (int)pct) / 100);
  return;
#endif
  if (pct == 0) { analogWrite(PIN_TFT_LEDA_CTL, 0); return; }
  analogWrite(PIN_TFT_LEDA_CTL, 10 + (245 * (int)pct) / 100);
}

void MeshMapTFT::turnOn() {
  if (!_on) { begin(); return; }
  _tft.enableSleep(false);
  setBrightness(_bright);
}

void MeshMapTFT::turnOff() {
  setBrightness(0);
  _tft.enableSleep(true);
}

// ---- touch ----
#ifdef MESHMAP_TDECK
#include <Wire.h>
bool MeshMapTouch::rd(uint16_t reg, uint8_t* buf, int n) {
  Wire.beginTransmission(_addr);
  Wire.write(reg >> 8); Wire.write(reg & 0xFF);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)_addr, n) != n) return false;
  for (int i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
void MeshMapTouch::wr8(uint16_t reg, uint8_t v) {
  Wire.beginTransmission(_addr);
  Wire.write(reg >> 8); Wire.write(reg & 0xFF); Wire.write(v);
  Wire.endTransmission();
}
void MeshMapTouch::begin() {
  // MeshCore starts Wire on the default pins (for the clock chip) before asking for 18/8, and a
  // second begin() is ignored: restart it on the T-Deck's real I2C pins
  Wire.end();
  Wire.begin(18, 8, 400000);
  delay(5);
  pinMode(16, INPUT);                       // touch INT
  uint8_t id[4];
  const uint8_t addrs[2] = {0x5D, 0x14};
  for (int i = 0; i < 2 && !ok; i++) { _addr = addrs[i]; ok = rd(0x8140, id, 4); }
}
bool MeshMapTouch::get(int& rx, int& ry) {
  uint8_t st;
  uint32_t now = millis();
  if (rd(0x814E, &st, 1) && (st & 0x80)) {
    int n = st & 0x0F;
    if (n > 0) {
      uint8_t p[4];
      if (rd(0x8150, p, 4)) { _lx = p[0] | (p[1] << 8); _ly = p[2] | (p[3] << 8); _held = true; _lastSeen = now; }
    } else _held = false;
    wr8(0x814E, 0);
  } else if (_held && now - _lastSeen > 120) _held = false;   // missed the release report
  if (!_held) return false;
  rx = _lx; ry = _ly;
  return true;
}

// ---- keyboard + trackball ----
// Trackball: polled (no interrupts). Each move toggles its pin; count the changes.
static const uint8_t BALL_PINS[4] = {3, 15, 1, 2};   // up, down, left, right
static uint8_t s_ballLast[4];
static int16_t s_ballCnt[4];
void MeshMapKeys::beginKeyboard() {
  Wire.requestFrom(0x55, 1);
  ok = Wire.available() > 0;
  while (Wire.available()) Wire.read();
}
void MeshMapKeys::beginBall() {
  for (int i = 0; i < 4; i++) { pinMode(BALL_PINS[i], INPUT_PULLUP); s_ballLast[i] = digitalRead(BALL_PINS[i]); s_ballCnt[i] = 0; }
}
void MeshMapKeys::begin() { beginKeyboard(); beginBall(); }
void MeshMapKeys::poll() {
  for (int i = 0; i < 4; i++) {
    uint8_t v = digitalRead(BALL_PINS[i]);
    if (v != s_ballLast[i]) { s_ballLast[i] = v; s_ballCnt[i]++; }
  }
}
char MeshMapKeys::key() {
  if (!ok) return 0;
  if (Wire.requestFrom(0x55, 1) != 1) return 0;
  return (char)Wire.read();
}
void MeshMapKeys::light(uint8_t level) {   // LilyGO keyboard firmware: command 0x01 + brightness
  if (!ok) return;
  Wire.beginTransmission(0x55); Wire.write(0x01); Wire.write(level); Wire.endTransmission();
}
void MeshMapKeys::ball(int& dx, int& dy, bool& click) {
  // Calm it down: 8 pin changes per step, one step at a time, at most one step every 150 ms.
  // Anything extra from a fast flick is dropped instead of piling up.
  static int ax = 0, ay = 0; static uint32_t last = 0, lastMove = 0;
  uint32_t now = millis();
  int moved = s_ballCnt[0] + s_ballCnt[1] + s_ballCnt[2] + s_ballCnt[3];
  ay += s_ballCnt[1] - s_ballCnt[0]; ax += s_ballCnt[3] - s_ballCnt[2];
  for (int i = 0; i < 4; i++) s_ballCnt[i] = 0;
  dx = dy = 0; click = false;
  if (moved) lastMove = now;
  else if (now - lastMove > 600) { ax = 0; ay = 0; }   // a nudge that stopped short: forget it
  if (now - last < 150) return;
  if (ay >= 8 || ay <= -8) { dy = ay > 0 ? 1 : -1; ay = 0; ax = 0; last = now; }
  else if (ax >= 8 || ax <= -8) { dx = ax > 0 ? 1 : -1; ax = 0; ay = 0; last = now; }
}
#else
bool MeshMapTouch::wr(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    if (b & (1 << i)) sdaRel(); else sdaLow();
    dly(); sclRel(); dly(); sclLow();
  }
  sdaRel(); dly(); sclRel(); dly();
  bool ack = !digitalRead(PIN_TOUCH_SDA);
  sclLow(); dly();
  return ack;
}

uint8_t MeshMapTouch::rd(bool ack) {
  uint8_t b = 0;
  sdaRel();
  for (int i = 0; i < 8; i++) {
    dly(); sclRel(); dly();
    b = (b << 1) | (digitalRead(PIN_TOUCH_SDA) ? 1 : 0);
    sclLow();
  }
  if (ack) sdaLow(); else sdaRel();
  dly(); sclRel(); dly(); sclLow(); sdaRel();
  return b;
}

bool MeshMapTouch::read(uint8_t reg, uint8_t* buf, int n) {
  start();
  if (!wr(TOUCH_ADDR << 1)) { stop(); return false; }
  wr(reg);
  start();                                  // repeated start
  if (!wr((TOUCH_ADDR << 1) | 1)) { stop(); return false; }
  for (int i = 0; i < n; i++) buf[i] = rd(i < n - 1);
  stop();
  return true;
}

void MeshMapTouch::begin() {
  sdaRel(); sclRel();
  if (PIN_TOUCH_RST >= 0) {
    pinMode(PIN_TOUCH_RST, OUTPUT);
    digitalWrite(PIN_TOUCH_RST, HIGH); delay(20);
    digitalWrite(PIN_TOUCH_RST, LOW);  delay(30);
    digitalWrite(PIN_TOUCH_RST, HIGH); delay(120);
  }
  uint8_t b[4];
  ok = read(0, b, 4);
}

bool MeshMapTouch::get(int& rx, int& ry) {
  uint8_t b[16];
  if (!read(0, b, 16)) return false;
  if ((b[2] == 0 && b[3] == 0 && b[4] == 0 && b[6] == 0) || (b[2] == 0xFF && b[3] == 0xFF && b[4] == 0xFF && b[6] == 0xFF)) return false;
  if ((b[2] & 0x07) == 0) return false;
  if ((b[3] & 0xC0) == 0xC0) return false;
  rx = ((b[3] & 0x0F) << 8) | b[4];
  ry = ((b[5] & 0x0F) << 8) | b[6];
  return true;
}

#endif
