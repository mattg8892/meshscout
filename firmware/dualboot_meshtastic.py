#!/usr/bin/env python3
"""Meshtastic side of the MeshMap dual-boot build (run from a meshtastic/firmware checkout).
 - PRG-button boot window switches to MeshCore (app1)
 - an OTA request carrying MeshMap's magic hash switches to MeshCore instead of the OTA loader
"""
import os, shutil, sys
here = os.path.dirname(os.path.abspath(__file__))

def patch(path, old, new):
    s = open(path).read()
    if new in s: return
    if old not in s: sys.exit(f'anchor not found in {path}: {old[:60]!r}')
    open(path, 'w').write(s.replace(old, new, 1))

shutil.copy(os.path.join(here, 'dualboot_switch.h'), 'src/dualboot_switch.h')

patch('src/main.cpp', 'void setup()\n{\n', '#include "dualboot_switch.h"\nvoid meshmapSwitchToMeshCore() { if (meshmapBootSlot(ESP_PARTITION_SUBTYPE_APP_OTA_1)) { delay(200); esp_restart(); } }  // touch UI button\nvoid setup()\n{\n#if defined(T_DECK)\n    pinMode(10, OUTPUT); digitalWrite(10, HIGH);  // T-Deck peripheral power on, so the backlight can blink\n    meshmapBootButtonWindow(ESP_PARTITION_SUBTYPE_APP_OTA_1, 0, 42);  // T-Deck: the screen backlight blinks; push the trackball in for 1 s (GPIO35 is PSRAM here)\n#elif defined(PIN_BUTTON2)\n    meshmapBootButtonWindow(ESP_PARTITION_SUBTYPE_APP_OTA_1, 0, -1);  // TFT kit: GPIO35 is a button, not the LED\n#else\n    meshmapBootButtonWindow(ESP_PARTITION_SUBTYPE_APP_OTA_1, 0, 35);\n#endif\n')
# TFT kit: hold the "35" button 3 s at any time to switch to MeshCore
patch('src/main.cpp', 'void loop()\n{\n', 'void loop()\n{\n#ifdef PIN_BUTTON2\n    meshmapHoldToSwitch(PIN_BUTTON2, ESP_PARTITION_SUBTYPE_APP_OTA_1, false);\n#endif\n')

a = 'src/modules/AdminModule.cpp'
patch(a, '    case meshtastic_AdminMessage_ota_request_tag: {\n#if defined(ARCH_ESP32) && !MESHTASTIC_EXCLUDE_WIFI\n        LOG_INFO("OTA Requested");\n',
'''    case meshtastic_AdminMessage_ota_request_tag: {
#if defined(ARCH_ESP32)
        {   // MeshMap dual-boot: "MESHMAP-SWITCH-TO-MESHCORE" in the hash field = reboot into MeshCore
            static const char magic[] = "MESHMAP-SWITCH-TO-MESHCORE";
            if (r->ota_request.ota_hash.size == 32 && memcmp(r->ota_request.ota_hash.bytes, magic, sizeof(magic) - 1) == 0) {
                const esp_partition_t *mc = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, NULL);
                if (mc && esp_ota_set_boot_partition(mc) == ESP_OK) {
                    LOG_INFO("Switching to MeshCore");
                    rebootAtMsec = Time::timerEndsAtMillis(1000);
                } else {
                    LOG_WARN("MeshCore slot missing or invalid");
                }
                break;
            }
        }
#endif
#if defined(ARCH_ESP32) && !MESHTASTIC_EXCLUDE_WIFI
        LOG_INFO("OTA Requested");
''')
s = open(a).read()
if '#include <esp_ota_ops.h>' not in s:
    s = s.replace('#include "AdminModule.h"', '#include "AdminModule.h"\n#ifdef ARCH_ESP32\n#include <esp_ota_ops.h>\n#endif', 1)
    open(a, 'w').write(s)
print('MeshMap dual-boot (Meshtastic side) applied')
