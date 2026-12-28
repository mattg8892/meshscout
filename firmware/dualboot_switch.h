// MeshMap dual-boot helpers (shared by the MeshCore and Meshtastic patches).
// The other firmware lives in the other OTA app slot; switching just points the
// bootloader at it and restarts. Each firmware keeps its own filesystem.
#pragma once
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>

static inline bool meshmapBootSlot(esp_partition_subtype_t slot) {
  const esp_partition_t *p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, slot, NULL);
  if (!p) return false;
  return esp_ota_set_boot_partition(p) == ESP_OK;  // refuses if that slot has no valid firmware
}

// Boot window: for 4 s after power-on the LED blinks fast. Hold the PRG
// button for 1 s inside it to reboot into the other firmware.
static inline void meshmapBootButtonWindow(esp_partition_subtype_t other, int btn, int led) {
  pinMode(btn, INPUT_PULLUP);
  if (led >= 0) pinMode(led, OUTPUT);
  uint32_t t0 = millis(), held = 0;
  while (millis() - t0 < 4000) {
    if (led >= 0) digitalWrite(led, ((millis() - t0) / 100) & 1);
    if (digitalRead(btn) == LOW) {
      if (!held) held = millis();
      if (millis() - held > 1000) {
        if (led >= 0) digitalWrite(led, HIGH);
        if (meshmapBootSlot(other)) { delay(200); esp_restart(); }
        break;
      }
    } else held = 0;
    delay(10);
  }
  if (led >= 0) digitalWrite(led, LOW);
}

// Hold a button for 3 s at any time to reboot into the other firmware (TFT kit: the "35" button).
// configure=false when the firmware already set the pin up (don't disturb its interrupt).
static inline void meshmapHoldToSwitch(int btn, esp_partition_subtype_t other, bool configure) {
  static uint32_t down = 0;
  static bool ready = false;
  if (!ready) { if (configure) pinMode(btn, INPUT_PULLUP); ready = true; }
  if (digitalRead(btn) == LOW) {
    if (!down) down = millis() | 1;
    else if (millis() - down > 3000) {
      down = 0;
      if (meshmapBootSlot(other)) { delay(100); esp_restart(); }
    }
  } else down = 0;
}
