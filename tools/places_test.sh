#!/bin/sh
# The places file of an Offgrid map pack (tools/osmpack/osmpack.py: kinds, short tags, what is left out, the format) on a
# small made-up mountain valley with every kind of place, and that make_catalog.py puts the file into the pack's tarball.
# Needs python3. Run: sh tools/places_test.sh   (under dash or busybox: SH is not used, the script itself is plain sh)
TL=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
OP="python3 -I $TL/osmpack/osmpack.py"

# ---------------------------------------------------------------- the valley: 47.40 to 47.46 N, 11.00 to 11.08 E
{
  echo '<?xml version="1.0" encoding="UTF-8"?>'; echo '<osm version="0.6">'
  echo ' <bounds minlat="47.4000" minlon="11.0000" maxlat="47.4600" maxlon="11.0800"/>'
  id=100
  node() { la=$1 lo=$2; shift 2; id=$((id + 1)); echo " <node id=\"$id\" lat=\"$la\" lon=\"$lo\">"
           for kv in "$@"; do echo "  <tag k=\"${kv%%=*}\" v=\"${kv#*=}\"/>"; done; echo " </node>"; }
  # plain nodes for the ways (ids 1-12), a valley road so the map has a line
  echo ' <node id="1" lat="47.4100" lon="11.0100"/>'; echo ' <node id="2" lat="47.4500" lon="11.0700"/>'
  echo ' <node id="3" lat="47.4300" lon="11.0300"/>'; echo ' <node id="4" lat="47.4300" lon="11.0302"/>'
  echo ' <node id="5" lat="47.4302" lon="11.0302"/>'; echo ' <node id="6" lat="47.4302" lon="11.0300"/>'
  echo ' <node id="7" lat="47.4200" lon="11.0500"/>'; echo ' <node id="8" lat="47.4200" lon="11.0510"/>'
  echo ' <node id="9" lat="47.4210" lon="11.0510"/>'; echo ' <node id="10" lat="47.4210" lon="11.0500"/>'
  node 47.4400 11.0400 tourism=alpine_hut "name=Meilerh&#252;tte" ele=2380 capacity=40 fee=yes
  node 47.4410 11.0420 tourism=wilderness_hut name=Biwak ele=2610.4 drinking_water=no
  node 47.4420 11.0440 amenity=shelter shelter_type=basic_hut name=Schutzraum
  node 47.4430 11.0460 amenity=shelter shelter_type=lean_to
  node 47.4440 11.0480 amenity=shelter shelter_type=public_transport name=Bushalt
  node 47.4450 11.0500 amenity=shelter shelter_type=field_shelter
  node 47.4460 11.0520 amenity=shelter access=private name=Privat
  node 47.4120 11.0200 amenity=drinking_water
  node 47.4130 11.0210 amenity=water_point drinking_water=no
  node 47.4140 11.0220 man_made=water_tap drinking_water=yes
  node 47.4150 11.0230 man_made=water_tap
  node 47.4160 11.0240 natural=spring drinking_water=yes ele=1650 name=Kaltwasser
  node 47.4170 11.0250 natural=spring
  node 47.4180 11.0260 amenity=toilets fee=no
  node 47.4190 11.0270 amenity=toilets access=customers
  node 47.4200 11.0280 tourism=viewpoint ele=1980 name=Aussicht
  node 47.4500 11.0600 natural=peak name=Zugspitze ele=2962
  node 47.4510 11.0610 natural=peak
  node 47.4520 11.0620 natural=peak ele=2100
  node 47.4050 11.0050 shop=supermarket "name=M|Preis" "opening_hours=Mo-Sa 07:00-20:00"
  node 47.4060 11.0060 shop=convenience name=Kiosk "opening_hours=Mo-Fr 06:00-12:00,14:00-18:30; Sa 06:00-12:00; PH off"
  node 47.4070 11.0070 shop=bakery "name=B&#228;ckerei M&#252;ller mit einem sehr langen Namen f&#252;r den Test"
  node 47.4080 11.0080 amenity=fuel name=Tankstelle "opening_hours=24/7"
  node 47.4090 11.0090 amenity=bicycle_repair_station service:bicycle:pump=yes
  node 47.4095 11.0095 shop=bicycle name=Radl
  node 47.4010 11.0010 amenity=pharmacy name=Apotheke
  node 47.4020 11.0020 amenity=hospital name=Klinik emergency=yes
  node 47.5000 11.0500 amenity=drinking_water name=Outside
  node 47.4030 11.0030 amenity=cafe name=Cafe
  way() { wid=$1 nodes=$2; shift 2; echo " <way id=\"$wid\">"; for x in $nodes; do echo "  <nd ref=\"$x\"/>"; done
          for kv in "$@"; do echo "  <tag k=\"${kv%%=*}\" v=\"${kv#*=}\"/>"; done; echo " </way>"; }
  way 1 "1 2" highway=track
  way 2 "3 4 5 6 3" building=yes tourism=alpine_hut "name=Haus am Berg"
  way 3 "7 8 9 10 7" tourism=camp_site name=Zeltplatz fee=no capacity=30
  echo '</osm>'
} > "$T/valley.osm"
$OP extract "$T/valley.osm" "$T/c.pickle" 2> "$T/log" || { echo "FAIL extract"; cat "$T/log"; exit 1; }
$OP build "$T/c.pickle" "$T/pk" --name Valley --date 2026-12-21 2>> "$T/log" || { echo "FAIL build"; cat "$T/log"; exit 1; }
chk "build: a places file" "$(test -s "$T/pk/places" && echo y)" y
chk "build: says how many" "$(grep '^places:' "$T/log" | cut -d' ' -f2)" 23
$OP places-list "$T/pk" > "$T/all"
pl() { grep "^$1|" "$T/all" | cut -d'|' -f4-; }
chk "alpine hut: name in Windows-1252, height, beds, fee" "$(grep '|47.44000|11.04000|' "$T/all" | cut -d'|' -f1,4,5)" "alpine_hut|Meilerhütte|2380 m, 40 beds, fee"
chk "alpine hut mapped as a building: its middle" "$(grep 'Haus am Berg' "$T/all" | cut -d'|' -f2,3)" "47.43010|11.03010"
chk "wilderness hut: height rounded, not drinkable is no tag for huts" "$(pl hut | head -n 1)" "Biwak|2610 m"
chk "shelter_type=basic_hut: a hut" "$(pl hut | tail -n 1)" "Schutzraum|"
chk "shelters: only the lean-to (no bus stop, no field shelter, no private)" "$(pl shelter | tr '\n' ' ')" "|lean to "
chk "camp site drawn as an area: its middle, free, room" "$(grep '^camp_site' "$T/all")" "camp_site|47.42050|11.05050|Zeltplatz|room for 30, free"
chk "water: the fountain, the water point (not drinkable), the tap with drinking water only" "$(pl drinking_water | tr '\n' ' ')" "| |not drinkable | "
chk "water: not the one outside the map" "$(grep -c Outside "$T/all")" 0
chk "springs: drinkable with height, and a plain one" "$(pl spring | tr '\n' ' ')" "Kaltwasser|1650 m, drinkable | "
chk "toilets: free; not for customers only" "$(pl toilets | tr '\n' ' ')" "|free "
chk "viewpoint with its height" "$(pl viewpoint)" "Aussicht|1980 m"
chk "peaks: with name, with height; a bare one left out" "$(pl peak | tr '\n' ' ')" "Zugspitze|2962 m |2100 m "
chk "supermarket: a | in the name is fine, short hours kept" "$(pl supermarket)" "M|Preis|Mo-Sa 07:00-20:00"
chk "convenience: long hours left out, not cut" "$(pl convenience)" "Kiosk|"
chk "bakery: a long name cut at a space, 40 bytes at most" "$(pl bakery)" "Bäckerei Müller mit einem sehr langen|"
chk "fuel: 24/7" "$(pl fuel)" "Tankstelle|24/7"
chk "bike repair: the stand with a pump, the shop" "$(pl bike_repair | tr '\n' ' ')" "|stand, pump Radl|shop "
chk "pharmacy, hospital with emergency" "$(pl pharmacy) $(pl hospital)" "Apotheke| Klinik|emergency"
chk "no cafe in the places file (the tiles keep it)" "$(grep -ci cafe "$T/all")" 0
chk "sorted by latitude" "$(cut -d'|' -f2 "$T/all" | sort -c 2>&1 && echo sorted)" sorted
chk "every kind there" "$(cut -d'|' -f1 "$T/all" | sort -u | wc -l | tr -d ' ')" 16
sz=$(wc -c < "$T/pk/places" | tr -d ' ')
chk "small: under 30 bytes a place here ($sz bytes for 23)" "$([ "$sz" -lt $((23 * 30)) ] && echo y)" y
# the format by hand: magic, count, the first record
chk "format: OGP1 and the count (23)" "$(head -c 8 "$T/pk/places" | od -An -tx1 | tr -d ' \n')" "4f47503117000000"
# the tiles are as before: the camp site and the cafe are still in the finest level
chk "tiles: still the place labels of before" "$($OP check "$T/pk" Zeltplatz | cut -d' ' -f1-4) / $($OP check "$T/pk" Cafe | cut -d' ' -f1-4)" \
    "level 0: camp Zeltplatz / level 0: cafe Cafe"

# a pack made before: places added from the extract, without making the pack again
mkdir -p "$T/old"; cp "$T/pk/info" "$T/pk/l0.idx" "$T/pk/l0.dat" "$T/old/"
$OP places "$T/valley.osm" "$T/old" 2> /dev/null
chk "places for an old pack: the same file" "$(cmp "$T/pk/places" "$T/old/places" && echo same)" same
# an old cache (no places in it): the pack is made, without places, and says so
python3 -I -c "
import pickle, sys
d = pickle.load(open(sys.argv[1], 'rb')); del d['places']; pickle.dump(d, open(sys.argv[2], 'wb'))" "$T/c.pickle" "$T/old.pickle"
$OP build "$T/old.pickle" "$T/pk2" --name Valley --date 2026-12-21 2> "$T/log2"
chk "old cache: pack made, no places, a note" "$(test -s "$T/pk2/l0.dat" && echo y)$(test -e "$T/pk2/places" && echo y)$(grep -c 'run extract again' "$T/log2")" y1
# damaged files are refused by the reader
head -c 40 "$T/pk/places" > "$T/cut"; mkdir -p "$T/bad"; cp "$T/cut" "$T/bad/places"
chk "a cut places file: refused by the reader" "$($OP places-list "$T/bad" > /dev/null 2>&1 && echo read || echo refused)" refused

# more places than the app reads (40000): no file, a message
chk "too many places: none written, and said" "$(python3 -I -c "
import sys; sys.dont_write_bytecode = True; sys.path.insert(0, sys.argv[1]); import osmpack
print(osmpack.write_places(sys.argv[2], [(5, 470000000 + 100 * i, 110000000, b'', b'') for i in range(40001)]))" "$TL/osmpack" "$T/many" 2> "$T/log3")$(test -e "$T/many" && echo ' written') $(grep -c 'more than the app reads' "$T/log3")" "-1 1"

# the catalog's tarball carries the places file
python3 -I "$TL/osmpack/make_catalog.py" "$T/pk" valley "$T/v.tar" http://example.invalid/v.tar > "$T/line"
chk "make_catalog: places in the tarball and the line" "$(tar -tf "$T/v.tar" | tr '\n' ' ')/$(cut -d'|' -f6 "$T/line")" \
    "info l0.dat l0.idx l1.dat l1.idx l2.dat l2.idx places /info,l0.dat,l0.idx,l1.dat,l1.idx,l2.dat,l2.idx,places"
echo "$((n - fail)) ok, $fail failed"
[ $fail = 0 ]
