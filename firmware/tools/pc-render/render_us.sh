#!/usr/bin/env bash
# Meshscout whole-US street map, rendered on your own PC (runs inside WSL Ubuntu).
# Every street in the lower 48, zoom 5-14. Safe to stop (close the window) and run again:
# downloads resume and finished tiles are skipped.
# Map data (c) OpenStreetMap contributors, ODbL. Credit OpenStreetMap when you share the maps.
set -euo pipefail
KIT="${KIT_DIR:-$(cd "$(dirname "$0")" && pwd)}"   # the kit folder (the .bat passes it in)
OUTWIN="${1:-$KIT/output}"          # where the finished zips go (a Windows folder)
STYLE="${2:-dark}"                  # dark or light
ZMAX="${ZMAX:-14}"
W="$HOME/meshscout-maps"            # work folder on the Linux side (much faster than C: for millions of small files)
LIGHT=""; DIR=meshmap; TAG=""
if [ "$STYLE" = light ]; then LIGHT=--light; DIR=meshmap-light; TAG=-light; fi
mkdir -p "$W" "$OUTWIN"
cd "$W"
# tiles from an older map style get redrawn (resume only skips tiles drawn in this style)
STYLE=2   # 2: town names shrink as you zoom out
if [ -d out/maps ] && [ "$(cat out/.style 2>/dev/null)" != "$STYLE" ]; then echo "Map style changed: clearing old tiles"; rm -rf out/maps; fi
mkdir -p out && echo "$STYLE" > out/.style
JOBS=$(nproc)
MEMGB=$(awk '/MemTotal/ {print int($2/1048576)}' /proc/meminfo)
# workers each hold map data in memory: size the crowd to the RAM Linux has (WSL gets half the PC's by default)
J4=$(( MEMGB / 4 )); [ $J4 -lt 1 ] && J4=1; [ $J4 -gt 8 ] && J4=8
J5=$(( MEMGB * 2 / 3 )); [ $J5 -lt 2 ] && J5=2; [ $J5 -gt $JOBS ] && J5=$JOBS
say() { echo; echo "=== $* ==="; date; }

say "1/6 Tools (asks for your Ubuntu password the first time)"
if ! command -v osmium >/dev/null || ! python3 -c "import osmium, shapely, PIL, shapefile" 2>/dev/null; then
  sudo apt-get update -qq
  sudo apt-get install -y -qq osmium-tool python3-pip fonts-dejavu-core unzip wget zip
  pip3 install -q --break-system-packages osmium shapely pillow pyshp
fi
echo "CPU cores: $JOBS, memory for Linux: ${MEMGB} GB -> $J4 workers for zoom 5-9, $J5 for zoom 10-$ZMAX"; df -h "$W" | tail -1

say "2/6 Download OpenStreetMap, United States (about 11.5 GB, resumes if stopped)"
if [ ! -f us.osm.pbf ]; then
  wget -c -q --show-progress -O us-raw.osm.pbf https://download.geofabrik.de/north-america/us-latest.osm.pbf
  say "3/6 Keep only what the map draws"
  osmium tags-filter us-raw.osm.pbf \
    w/highway=motorway,motorway_link,trunk,trunk_link,primary,primary_link,secondary,secondary_link,tertiary,tertiary_link,residential,unclassified,living_street \
    w/waterway=river,riverbank w/railway=rail nwr/natural=water nwr/leisure=nature_reserve \
    nwr/boundary=national_park n/place=city,town,village,suburb,hamlet -o us.osm.pbf --overwrite
  rm -f us-raw.osm.pbf
fi
if [ ! -d water-polygons-split-4326 ]; then
  wget -c -q --show-progress -O water.zip https://osmdata.openstreetmap.de/download/water-polygons-split-4326.zip
  unzip -q -o water.zip && rm water.zip
fi
OCEAN=water-polygons-split-4326/water_polygons.shp
AREA="24.3,-125.0,49.4,-66.9"

say "4/6 Render zoom 5-9 (whole country)"
if [ ! -f us-major.osm.pbf ]; then   # the overview only draws big roads, water and towns: a much smaller file
  osmium tags-filter us.osm.pbf w/highway=motorway,motorway_link,trunk,trunk_link,primary,primary_link \
    w/waterway=river,riverbank nwr/natural=water nwr/boundary=national_park n/place=city,town,village -o us-major.osm.pbf --overwrite
fi
LAKES=lakes$TAG.pkl
if [ ! -f "$LAKES" ]; then
  python3 "$KIT/render_tiles.py" out --pbf us-major.osm.pbf --overview --classes motorway,trunk,primary \
    --min-water 0.0005 --skip-empty --save-water "$LAKES" --ocean $OCEAN --area "$AREA:5-9" --jobs $J4 $LIGHT
fi

say "5/6 Render zoom 10-$ZMAX, every street (the long part: hours)"
mkdir -p tmp
TMPDIR="$W/tmp" python3 "$KIT/render_tiles.py" out --pbf us.osm.pbf --overview --streets --resume \
  --min-water 0.000002 --skip-empty --chunk 2 --pad 0.3 --batch 3 --extra-water "$LAKES" \
  --ocean $OCEAN --area "$AREA:10-$ZMAX" --jobs $J5 $LIGHT

say "6/6 Zip into parts under 2 GB (GitHub's file limit) -> $OUTWIN"
cat > out/maps/README.txt <<'EOF'
Meshscout whole-US street map for the T-Deck (Meshscout and Meshtastic both read it).
Unzip EVERY part into the root of the SD card, so the card has /maps/meshmap/<zoom>/... (dark)
or /maps/meshmap-light/<zoom>/... (light).
Map data (c) OpenStreetMap contributors, ODbL. https://www.openstreetmap.org/copyright
EOF
python3 "$KIT/zip_parts.py" out "maps/$DIR" "$OUTWIN" "Meshscout-US-streets$TAG"
say "Done"
du -sh out/maps/$DIR; find out/maps/$DIR -name '*.png' | wc -l
ls -la "$OUTWIN"
