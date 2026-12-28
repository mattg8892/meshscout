#!/usr/bin/env python3
"""Meshtastic touch UI (device-ui) for the MeshMap dual-boot build: adds a
"Switch to MeshCore" button to Settings -> Reboot. Run from the Meshtastic
checkout after `pio pkg install -e <env>` (patches the downloaded library).
Does nothing for builds without the touch UI."""
import glob, sys

files = glob.glob('.pio/libdeps/*/*/source/graphics/TFT/TFTView_320x240.cpp')
if not files:
    print('no device-ui here: nothing to patch'); sys.exit(0)
anchor = '    lv_obj_add_event_cb(objects.cancel_reboot_button, ui_event_device_cancel_button, LV_EVENT_CLICKED, NULL);\n'
add = anchor + '''    {   // MeshMap dual-boot: Settings -> Reboot -> "Switch to MeshCore"
        extern void meshmapSwitchToMeshCore();
        lv_obj_t *b = lv_button_create(objects.reboot_panel);
        lv_obj_set_size(b, 200, 46);
        lv_obj_align(b, LV_ALIGN_CENTER, 0, 62);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x8a5cff), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(b, lv_color_hex(0x5a2ccf), LV_PART_MAIN | LV_STATE_PRESSED);
        lv_obj_set_style_radius(b, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, "Switch to MeshCore");
        lv_obj_set_style_text_color(l, lv_color_hex(0xffffff), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_center(l);
        lv_obj_add_event_cb(b, [](lv_event_t *e) { meshmapSwitchToMeshCore(); }, LV_EVENT_CLICKED, NULL);
    }
'''
for f in files:
    s = open(f).read()
    if 'meshmapSwitchToMeshCore' in s: continue
    if anchor not in s: sys.exit(f'anchor not found in {f}')
    open(f, 'w').write(s.replace(anchor, add, 1))
    print('patched', f)
