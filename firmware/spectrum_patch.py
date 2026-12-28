#!/usr/bin/env python3
"""Adds a band-sweep ("spectrum") command to MeshCore's companion firmware.

The SX1262 can report the instantaneous signal level on whatever frequency it
is tuned to. This command steps the radio across a range, reads that level at
each step, and returns the list, then puts the radio straight back on the
mesh channel. Receive only: nothing is transmitted.

  request : 0x70, start_khz u32 LE, step_khz u16 LE, count u8, dwell (x100 us) u8
  reply   : 0x70, start_khz u32 LE, step_khz u16 LE, count u8, count x int8 dBm
  busy    : [1, 4] if a packet is being received/sent (try again shortly)

Run from the root of a MeshCore checkout.
"""
import re, sys

def patch(path, old, new, count=1):
    s = open(path).read()
    if new in s:
        return
    if old not in s:
        sys.exit(f'patch anchor not found in {path}: {old[:60]!r}')
    s = s.replace(old, new, count)
    open(path, 'w').write(s)

# 1) RadioLibWrapper: sweep method (lives in the .cpp so it can reset the RX state)
patch('src/helpers/radiolib/RadioLibWrappers.h',
      '  virtual float getCurrentRSSI() =0;',
      '''  virtual float getCurrentRSSI() =0;
  virtual void setFreqFast(float f) { _radio->setFrequency(f); }
  // MeshMap: step across a band reading RSSI; returns false if busy
  bool spectrumSweep(float start_mhz, float step_mhz, int n, uint16_t dwell_us, int8_t* out, float home_mhz);''')

s = open('src/helpers/radiolib/RadioLibWrappers.cpp').read()
if 'RadioLibWrapper::spectrumSweep' not in s:
    s += '''

// MeshMap spectrum sweep (receive only)
bool RadioLibWrapper::spectrumSweep(float start_mhz, float step_mhz, int n, uint16_t dwell_us, int8_t* out, float home_mhz) {
  if (state != STATE_RX || isReceivingPacket()) return false;
  for (int i = 0; i < n; i++) {
    _radio->standby();
    setFreqFast(start_mhz + step_mhz * i);
    _radio->startReceive();
    delayMicroseconds(dwell_us);
    float v = getCurrentRSSI();
    int iv = (int)(v < 0 ? v - 0.5f : v + 0.5f);
    if (iv < -127) iv = -127; if (iv > 0) iv = 0;
    out[i] = (int8_t)iv;
  }
  _radio->standby();
  setFreqFast(home_mhz);
  state = STATE_IDLE;
  startRecv();
  return true;
}
'''
    open('src/helpers/radiolib/RadioLibWrappers.cpp', 'w').write(s)

# 2) SX1262: retune without re-running image calibration (same band)
patch('src/helpers/radiolib/CustomSX1262Wrapper.h',
      '  float getCurrentRSSI() override {',
      '''  void setFreqFast(float f) override { ((CustomSX1262 *)_radio)->setFrequency(f, true); }
  float getCurrentRSSI() override {''')

# 3) Companion command
p = 'examples/companion_radio/MyMesh.cpp'
patch(p, '#define CMD_RUN_CLI_COMMAND', '#define CMD_MESHMAP_SPECTRUM          0x70\n#define CMD_RUN_CLI_COMMAND')
patch(p, '  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {', '''  } else if (cmd_frame[0] == CMD_MESHMAP_SPECTRUM && len >= 9) {
    uint32_t start_khz; uint16_t step_khz;
    memcpy(&start_khz, &cmd_frame[1], 4); memcpy(&step_khz, &cmd_frame[5], 2);
    int n = cmd_frame[7]; if (n > 160) n = 160; if (n < 1) n = 1;
    uint16_t dwell = (uint16_t)cmd_frame[8] * 100; if (dwell < 200) dwell = 200;
    if (start_khz < 150000 || start_khz > 2500000 || step_khz == 0) {
      writeErrFrame(ERR_CODE_ILLEGAL_ARG);
    } else {
      uint8_t reply[8 + 160];
      reply[0] = CMD_MESHMAP_SPECTRUM;
      memcpy(&reply[1], &start_khz, 4); memcpy(&reply[5], &step_khz, 2); reply[7] = (uint8_t)n;
      if (radio_driver.spectrumSweep(start_khz / 1000.0f, step_khz / 1000.0f, n, dwell, (int8_t*)&reply[8], _prefs.freq)) {
        _serial->writeFrame(reply, 8 + n);
      } else {
        writeErrFrame(ERR_CODE_BAD_STATE);
      }
    }
  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {''')

# 4) Fresh installs start on Chicagoland settings (stock default is the EU 869.618 MHz)
s = open('platformio.ini').read()
s = s.replace('-D LORA_FREQ=869.618', '-D LORA_FREQ=910.525').replace('-D LORA_SF=8', '-D LORA_SF=7')
open('platformio.ini', 'w').write(s)
print('MeshMap spectrum patch applied')
