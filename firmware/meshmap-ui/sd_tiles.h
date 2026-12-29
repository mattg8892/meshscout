#pragma once
// Street map from the T-Deck's SD card: PNG tiles in the usual OpenStreetMap layout,
//   /maps/<style>/<z>/<x>/<y>.png   (256 x 256)
// "meshmap" (dark) or "meshmap-light" is used if present, else the first folder in /maps (Meshtastic's T-Deck map packs work too).
#include "ui_view.h"

#ifdef MESHMAP_TDECK
class SDTiles : public MMTiles {
public:
  bool begin();                       // mount the card, find the map; false = no card or no map
  const uint16_t* get(int z, int x, int y) override;
  void setLight(bool light) override;   // /maps/meshmap-light when it's on the card
  bool cardOk = false;
  bool recolor = false;               // light mode with only the dark pack: tiles are turned light as they load
  int zReal = -1;                     // most detailed zoom actually on the card (zMax adds 2 enlarged steps)
  static const int EXTRA_Z = 0;       // no enlarged steps past the most detailed tiles
  static const int MAX_Z = 13;        // closest view: zoom 13, about 1/2 mile across (zoom 14 is slow to read and not needed on this screen)
  char style[24] = "";
  char status[48] = "SD card not checked";
  int loaded = 0, failed = 0;         // stats for the Tools screen
};
// Ping log on the SD card: /meshscout/pings.bin, every ping forever (16 bytes each).
// The newest MM_HIST_MAX are kept in PSRAM for the map.
#define MM_HIST_MAX 250000
int mmHistLoad(MMModel& m);                   // after SDTiles::begin; returns pings loaded
void mmHistAppend(MMModel& m, const MMPing& p);
void mmHistDelete(MMModel& m, int32_t lat, int32_t lon, uint32_t ts);   // mark one ping deleted (memory + card)
void mmHistThin(MMModel& m, int32_t lat, int32_t lon, int keepOld, float radiusM);   // keep only the newest keepOld nearby
void mmHistClear(MMModel& m);                 // delete the whole ping log (memory and card)
int mmSdReadText(const char* path, char* buf, int cap);   // a small text file from the card (0 = none)
#endif
