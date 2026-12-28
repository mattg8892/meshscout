// Built-in base map for the V4 screen (see firmware/tools/make_map.py).
#pragma once
#include <stdint.h>
#define MM_MAP_LAT0 41.24f
#define MM_MAP_LON0 -90.26f
#define MM_MAP_Q 1e-4f
// class: 0 interstate, 1 federal, 2 state, 3 other road, 4 lake shore, 5 state line
struct MMMapLine { uint32_t off; uint16_t n; uint8_t cls; uint16_t x0, y0, x1, y1; };
struct MMMapPlace { uint16_t x, y; uint32_t pop; char name[20]; };
extern const MMMapLine MM_MAP_LINES[];
extern const uint16_t MM_MAP_PTS[];
extern const MMMapPlace MM_MAP_PLACES[];
extern const int MM_MAP_NLINES, MM_MAP_NPLACES;
