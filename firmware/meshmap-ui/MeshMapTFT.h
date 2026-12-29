// Heltec V4 TFT expansion (ST7789 320x240 SPI + CHSC6X touch on bit-banged I2C),
// or LilyGO T-Deck / T-Deck Plus (MESHMAP_TDECK: ST7789 on the radio's SPI bus, GT911 touch,
// I2C keyboard, trackball).
// DISPLAY_CLASS for the MeshMap UI build. Only the boot "Loading..." text uses
// the DisplayDriver calls; the UI pushes whole frames with push().
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_ST7789.h>
#include <helpers/ui/DisplayDriver.h>

#ifndef PIN_TOUCH_SDA
  #define PIN_TOUCH_SDA 47
#endif
#ifndef PIN_TOUCH_SCL
  #define PIN_TOUCH_SCL 48
#endif
#ifndef PIN_TOUCH_RST
  #define PIN_TOUCH_RST 44
#endif
#define TOUCH_ADDR 0x2E

#ifdef MESHMAP_TDECK
  extern SPIClass spi;            // the LoRa radio's bus (target.cpp); the screen and SD card share it
  #define MM_TFT_SPI (&spi)
#else
  #define MM_TFT_SPI (&_spi)
#endif

class MeshMapTFT : public DisplayDriver {
  SPIClass _spi;
#ifdef MESHMAP_TDECK
  uint8_t _blLevel = 0;           // T-Deck backlight: 16 steps, set by pulsing the pin
  void blSet(uint8_t level);
#endif
  Adafruit_ST7789 _tft;
  bool _on = false;
  uint8_t _bright = 80;
  int _ts = 2;
public:
  MeshMapTFT(void* unused = NULL) : DisplayDriver(320, 240), _spi(HSPI),
      _tft(MM_TFT_SPI, PIN_TFT_CS, PIN_TFT_DC, PIN_TFT_RST) { (void)unused; }

  bool begin();
  void push(const uint16_t* buf, int w = 320, int h = 240);   // RGB565 frame
  void setRotation(uint8_t r) { _tft.setRotation(r); }
  void setBrightness(uint8_t pct);       // 0..100, 0 = backlight off
  Adafruit_ST7789& tft() { return _tft; }

  // DisplayDriver
  bool isOn() override { return _on; }
  void turnOn() override;
  void turnOff() override;
  void clear() override { _tft.fillScreen(0); }
  void startFrame(ColorVal bkg = 0) override { _tft.fillScreen(0x0841); }
  void endFrame() override {}
  void setTextSize(int sz) override { _ts = sz < 2 ? 2 : sz; _tft.setTextSize(_ts); }
  void setColor(ColorVal c) override { _tft.setTextColor(0xFFFF); }
  void setCursor(int x, int y) override { _tft.setCursor(x, y + 90); }
  void print(const char* s) override { _tft.print(s); }
  void fillRect(int x, int y, int w, int h) override { _tft.fillRect(x, y, w, h, 0xFFFF); }
  void drawRect(int x, int y, int w, int h) override { _tft.drawRect(x, y, w, h, 0xFFFF); }
  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override { _tft.drawXBitmap(x, y, bits, w, h, 0xFFFF); }
  uint16_t getTextWidth(const char* s) override { return strlen(s) * 6 * _ts; }
};

#ifdef MESHMAP_TDECK
// GT911 touch on the shared I2C bus (Wire, SDA 18 / SCL 8), polled
class MeshMapTouch {
  uint8_t _addr = 0x5D;
  bool _held = false; uint32_t _lastSeen = 0; int _lx = 0, _ly = 0;
  bool rd(uint16_t reg, uint8_t* buf, int n);
  void wr8(uint16_t reg, uint8_t v);
public:
  bool ok = false;
  void begin();
  bool get(int& rx, int& ry);
};

// T-Deck keyboard (ESP32-C3 at I2C 0x55: one ASCII byte per key, 0 = none) and trackball
class MeshMapKeys {
public:
  bool ok = false;
  void begin();
  void beginKeyboard();
  void beginBall();
  void poll();                    // call often: counts trackball movement
  char key();                     // 0 if nothing pressed
  void light(uint8_t level);      // keyboard backlight, 0 = off
  void ball(int& dx, int& dy, bool& click);   // movement since the last call
};
#else
// CHSC6X touch controller, polled (no interrupt line on this board)
class MeshMapTouch {
  void dly() { delayMicroseconds(3); }
  void sdaLow() { pinMode(PIN_TOUCH_SDA, OUTPUT); digitalWrite(PIN_TOUCH_SDA, LOW); }
  void sdaRel() { pinMode(PIN_TOUCH_SDA, INPUT_PULLUP); }
  void sclLow() { pinMode(PIN_TOUCH_SCL, OUTPUT); digitalWrite(PIN_TOUCH_SCL, LOW); }
  void sclRel() {
    pinMode(PIN_TOUCH_SCL, INPUT_PULLUP);
    for (int i = 0; i < 200 && !digitalRead(PIN_TOUCH_SCL); i++) delayMicroseconds(2);  // clock stretch
  }
  void start() { sdaRel(); sclRel(); dly(); sdaLow(); dly(); sclLow(); dly(); }
  void stop() { sdaLow(); dly(); sclRel(); dly(); sdaRel(); dly(); }
  bool wr(uint8_t b);
  uint8_t rd(bool ack);
public:
  bool ok = false;
  void begin();
  bool read(uint8_t reg, uint8_t* buf, int n);
  bool get(int& rx, int& ry);            // raw panel coordinates while touched
};

#endif
