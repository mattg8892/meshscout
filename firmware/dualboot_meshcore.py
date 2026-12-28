#!/usr/bin/env python3
"""MeshCore side of the MeshMap dual-boot build (run from a MeshCore checkout,
after spectrum_patch.py). Build with -D MESHMAP_DUALBOOT=1.
 - mounts its own filesystem partition ("mcfs") so Meshtastic's is untouched
 - factory reset no longer erases the shared NVS
 - PRG-button boot window and companion command 0x71 switch to Meshtastic (app0)
 - its own Bluetooth address, so the phone keeps both pairings
"""
import os, shutil, sys
here = os.path.dirname(os.path.abspath(__file__))

def patch(path, old, new):
    s = open(path).read()
    if new in s: return
    if old not in s: sys.exit(f'anchor not found in {path}: {old[:60]!r}')
    open(path, 'w').write(s.replace(old, new, 1))

shutil.copy(os.path.join(here, 'dualboot_switch.h'), 'examples/companion_radio/dualboot_switch.h')

m = 'examples/companion_radio/main.cpp'
patch(m, '#elif defined(ESP32)\n  SPIFFS.begin(true);', '#elif defined(ESP32)\n#ifdef MESHMAP_DUALBOOT\n  SPIFFS.begin(true, "/spiffs", 10, "mcfs");\n#else\n  SPIFFS.begin(true);\n#endif')
patch(m, 'void setup() {\n  Serial.begin(115200);', '''#ifdef MESHMAP_DUALBOOT
#include "dualboot_switch.h"
#include <esp_system.h>
#endif
void setup() {
#ifdef MESHMAP_DUALBOOT
#if defined(MESHMAP_TDECK)
  // T-Deck: no boot window (it would hold up the boot screen); switch from Tools -> "To Meshtastic"
#elif defined(HELTEC_LORA_V4_TFT)
  meshmapBootButtonWindow(ESP_PARTITION_SUBTYPE_APP_OTA_0, 0, -1);  // TFT kit: GPIO35 is a button
#else
  meshmapBootButtonWindow(ESP_PARTITION_SUBTYPE_APP_OTA_0, 0, 35);
#endif
  { // Own Bluetooth address (locally administered copy of the chip's), so the phone
    // keeps separate pairings for the MeshCore and Meshtastic sides: no unpairing on switch.
    uint8_t mac[6];
    if (esp_efuse_mac_get_default(mac) == ESP_OK) { mac[0] |= 0x02; esp_base_mac_addr_set(mac); }
  }
#endif
  Serial.begin(115200);''')

d = 'examples/companion_radio/DataStore.cpp'
patch(d, '  esp_err_t nvs_err = nvs_flash_erase(); // no need to reinit, will be done by reboot',
      '#ifdef MESHMAP_DUALBOOT\n  esp_err_t nvs_err = ESP_OK;  // NVS is shared with Meshtastic: leave it\n#else\n  esp_err_t nvs_err = nvs_flash_erase(); // no need to reinit, will be done by reboot\n#endif')

y = 'examples/companion_radio/MyMesh.cpp'
patch(y, '#include "MyMesh.h"', '#include "MyMesh.h"\n#ifdef MESHMAP_DUALBOOT\n#include "dualboot_switch.h"\n#endif')
patch(y, '#define CMD_RUN_CLI_COMMAND', '#define CMD_MESHMAP_SWITCH_FW         0x71\n#define CMD_RUN_CLI_COMMAND')
patch(y, '  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {', '''#ifdef MESHMAP_DUALBOOT
  } else if (cmd_frame[0] == CMD_MESHMAP_SWITCH_FW) {
    if (meshmapBootSlot(ESP_PARTITION_SUBTYPE_APP_OTA_0)) {
      writeOKFrame();
      delay(400);
      esp_restart();
    } else {
      writeErrFrame(ERR_CODE_NOT_FOUND);
    }
#endif
  } else if (cmd_frame[0] == CMD_EXPORT_PRIVATE_KEY) {''')
print('MeshMap dual-boot (MeshCore side) applied')
