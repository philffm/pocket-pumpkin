# Maps, transit, offgrid and mesh

Offline map packs, live transit, routing and radio nodes.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## departures.lua

`pumpkinos-kindle/departures.lua`

```text
departures.lua: a Transitous answer (JSON on stdin) -> lines for the Departures app (Windows-1252).
usage: lua departures.lua find|board|plan|live <seconds east of UTC>
  find:  "id<TAB>name<TAB>lat,lon": stops, and addresses or places as "@lat,lon"  (up to 6)
  pos:   "lat,lon" of the stop a board answer is for
  near:  (arg 3, 4: lat lon) a reverse-geocode answer -> the nearest stops, "id<TAB>name (230 m)"
  utf8:  Windows-1252 text on stdin (what Palm types) -> UTF-8
  board and plan: "leaves<TAB>delay<TAB>line<TAB>to<TAB>arrives<TAB>changes<TAB>flag"
    leaves, arrives: Unix seconds, UTC (arrives 0 on a board); delay in minutes;
    flag: L live, C cancelled, - timetable
  board with a file name as arg 3 also writes "leaves<TAB>line<TAB>trip id" for each row there: the key of the route view
  route: (the answer of /trip) the stops of one service, "name<TAB>arrives<TAB>leaves<TAB>track<TAB>delay<TAB>flag"
    (arrives 0 at the first stop, leaves 0 at the last; delay in minutes at that stop; flag L live, C stop cancelled, - timetable)
  plan with a file name as arg 3 also writes the legs of each connection there, for the detail view:
    "leaves<TAB>arrives<TAB>T|W<TAB>dep<TAB>arr<TAB>line<TAB>headsign<TAB>from<TAB>to<TAB>track<TAB>stops<TAB>delay<TAB>flag"
    (the first two name the connection)
Lua 5.1 (the Kindle's).
```

## departures.sh

`pumpkinos-kindle/departures.sh`

```text
departures.sh: the Departures app's helper. Started by run.sh. Live data and timetables come from
Transitous (api.transitous.org: free, no account, no key; public timetable and real-time feeds).
Your places are in PALM/Departures/favs, one a line:
  "labels<TAB>stop id<TAB>stop name<TAB>nickname<TAB>key<TAB>lat,lon"
(labels: any, comma separated; the first place labelled Home and the first labelled Work are the main ones; key
names the place's files). PALM/Departures/here: the key of the place you are at (none: the main Home).
PALM/Departures/next: "key<TAB>until", where your calendar sends you next (the app writes it).
Only what is asked for is fetched. The app appends lines to PALM/Departures/request (Windows-1252), <n> from 1:
  find <name or address>  search                      -> found ("id<TAB>name<TAB>lat,lon"; an address: "@lat,lon")
  near <n>                the stops near address n    -> found
  add <n> [labels]        keep the n-th stop found
  labels <n> [labels]     the labels of your n-th place
  nick <n> <name> | top <n> | remove <n>    your n-th place
  here <n>                you are at your n-th place (0: automatic)
  route <n> <leaves> <line>   the stops of the service on row <leaves> <line> of the board of place n -> route
  live <n>                    the vehicles moving around place n now (a box of about 4.5 km), placed on their way by the time -> live
  net <n>                     the suburban, underground and tram network around place n -> net_<key>
  netlive <n>                 where its trains and trams are now, placed on that network -> net_live
  netdest <n> <x> <y> <line>  where the one at x y on that plan is going -> net_dest
  trip <n> [epoch]        from here to your n-th place, or arriving there by then -> trip_<key>
  go <n> [epoch]          from here to the n-th thing found, without keeping it -> go, trip_go
  again                   the same once more ("keep": add it to your places, under Other)
  board <n>               departures at your n-th place -> board_<key>
  refresh                 the line for Home and the lock screen -> trip_next
  offline                 the next two days from here -> the same names with .off
A trip file starts "#fetched<TAB>label<TAB>from<TAB>to"; status: "ok HH:MM", "busy ...", "offline" or "error: ...".
The line goes from here to the calendar's next place, else to Work, else (you are there) to Home; it is
fetched again only when its first departure has left or it is half an hour old (never more than every
5 minutes; not at all while PALM/Departures/quiet exists).
```

## maps.sh

`pumpkinos-kindle/maps.sh`

```text
maps.sh: map packs for the Offgrid app, from a catalog on the internet (Region > Get maps). Started by run.sh.
The catalog (store/maps.txt of the repo, Windows-1252), # lines are comments, two kinds of line:
  id|Name|bytes|sha256|url|files   a ready-made pack: a plain tarball of the files named (tools/osmpack/make_catalog.py)
  id|Name|bytes|osm|url|bbox       an OpenStreetMap extract (.osm.gz, e.g. from download.bbbike.org) that the Kindle
                                   downloads and makes into a pack itself with bin/mapbuild (tools/mapbuild); bytes: about
                                   how big the download is (0: ask the server), bbox: "minlat,minlon,maxlat,maxlon" or empty
                                   (for the list only; the pack takes the extract's own). Older helpers skip these lines.
The app writes lines to PALM/Offgrid/mapreq:
  list          fetch the catalog again (kept in PALM/Offgrid/mapcat.txt) and write maplist
  get <id>      download that pack, check its size and SHA-256, unpack it to PALM/Offgrid/maps/<id>/, delete the tarball;
                for an "osm" line: build it (below), unless it is installed
  build <id>    for an "osm" line: check the room on the card and the free memory, then stream the extract from the
                server (Wi-Fi only) through gzip into bin/mapbuild (curl | gzip -dc | mapbuild, a few minutes): the
                extract is never saved, only mapbuild's work files and the pack, made in maps/.<id>.new and moved in
                place when it is whole; a download that breaks off gives no pack and nothing to resume (try again)
  remove <id>   delete PALM/Offgrid/maps/<id>/
  stop          stop a download or a build that runs (all it made is deleted)
and reads PALM/Offgrid/mapstatus, one line: "idle", "busy list", "busy get <id> <percent, in steps of 5>",
"busy get <id> <percent> build" (a build: 0 to 89 while the extract streams in and is read, then the pack's stages),
"busy check <id>", "ok <text>", "error: <text>"; and PALM/Offgrid/maplist, "id|Name|bytes|state" per pack, state:
new (not on the Kindle), have (installed, this version or one copied by hand), update (installed, the catalog has
another), local (on the Kindle, not in the catalog; bytes: what it takes on the card).
Network only over Wi-Fi (the catalog too): no download when Wi-Fi is off or not connected, nor on a mobile link.
A download that stops, a wrong size or SHA-256, or a tarball holding anything but the files named: nothing is
installed and the part fetched is deleted. An installed pack is replaced only once the new one is unpacked and checked.
The catalog's address: PALM/Offgrid/mapsurl (one line) if it is there, else the repo's store/maps.txt on GitHub.
Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
Tests: MAPS_PALM (the PALM folder), MAPS_URL (the catalog), MAPS_WIFI (1: there, 0: not, @FILE: as FILE says, 1 or 0,
       read anew each time), MAPS_ONCE=1 (one turn),
       MAPS_LOG, MAPS_STALL (seconds below 1 KB/s before a download counts as stopped, default 60),
       MAPS_MAPBUILD (the builder, default ./bin/mapbuild), MAPS_FREEKB / MAPS_MEMKB (room on the card, free memory).
Encryption on (docs/ENCRYPTION.md): run.sh sets PALM_PACKS, a folder on the drive outside the vault. The packs, and the
download or work files while one comes, are then in PALM_PACKS/Offgrid/maps/<id>, and PALM/Offgrid/maps/<id> (in RAM)
is a link to it; the room is measured there. Unset (encryption off, tests): everything in PALM/Offgrid/maps, as before.
```

## mesh.sh

`pumpkinos-kindle/mesh.sh`

```text
mesh.sh: starts bin/meshd (tools/mesh: the link to a Meshtastic or MeshCore node) while the Mesh app is in use.
meshd ends by itself ten minutes after the app was closed, unless PALM/Mesh/keep is there (the Mesh app's menu, "Stay connected"):
(PALM/Mesh/use, written by the Offgrid app while it is open, keeps it too, for the position): then it stays and counts new messages in PALM/Mesh/unread (Home shows them); with PALM/Mesh/sound a chime plays for each.
Its log has states only, never messages.
```

## offgrid.sh

`pumpkinos-kindle/offgrid.sh`

```text
offgrid.sh: the Offgrid app's work while the app is closed or the screen is locked. Started by run.sh.
 - Safety timer: PALM/Offgrid/timer "END LEN" (unix UTC, seconds; written by the app only). Once END has passed this
   helper owns the alarm: it builds the text the app would ("Offgrid alarm: no I'm OK since ..."), keeps it in
   PALM/Offgrid/alarm "END SENT TRIES" + text (SENT: unix of the last send, 0: not yet) and PALM/Offgrid/sos, and appends
   "send c0 TEXT" to PALM/Mesh/request as soon as PALM/Mesh/status says "state on". Again (up to five sends) when
   PALM/Mesh/msgs shows it failed (after 60 s), or when meshd never took it (no line after 5 min).
   While a timer exists: PALM/Mesh/use is kept (meshd stays connected to the node) and PALM/Offgrid/awake is there
   (run.sh's power loop keeps the Kindle from sleeping, power.sh keeps Wi-Fi); both go when the app ends the timer.
 - Barometer: while PALM/Offgrid/barolog exists (Weather view), one pressure sample every ten minutes from a fresh
   PALM/Mesh/sensors into PALM/Offgrid/baro ("unix hPa*10", the last twelve hours, 48 at most); the app does not sample then.
 - PALM/Offgrid/helper is there while this helper runs (removed when it is stopped) and touched on every turn while there is
   work: the app sends the alarm itself only when it is older than 90 s. A timer file of the first Offgrid ("END LEN STATE
   SENT TRIES", END off by the zone) is left alone until the app has written it anew.
 - Track recording: while PALM/Offgrid/record "START MODE STATE" exists (written by the app; MODE normal or light, STATE rec,
   pause or stop), the node's own position from PALM/Mesh/fix ("WHEN GOT LAT LON ALT", written by meshd) goes into
   PALM/Offgrid/track.csv: a first line "start,START", then "unix,lat,lon,alt" (alt may be empty) and "seg,unix" where a new
   piece starts (after a pause or a gap of over 10 min). A point when moved 25 m, or after 60 s when moved 12 m (the node
   rounds; standing still writes nothing). A fix older than 2 min is never written, nor one seen before, nor a jump faster than
   70 m/s (three such in a row that agree with each other are taken: the first was wrong). Lines are appended whole, one write
   each; a line cut off by a power cut is taken away when the helper starts. 20000 points at most: then every second point of
   the older half goes. MODE normal keeps the node held and the Kindle awake as the timer does; light only holds the node and
   lets the Kindle sleep as set (nothing is recorded while it sleeps). STATE stop: the track goes to PALM/Offgrid/tracks/START.csv
   (the last ten kept; none without a point) and the record file is removed. Every 5 min while recording, the battery's
   capacity and current_now (OGSYS, read only, "-" if missing) go to PALM/Offgrid/recpower: "start START unix cap cur" first,
   then "unix cap cur", 48 lines at most. A turn every 5 s while recording.
Nothing happens and nothing is started while none of these files exists: one look every 30 s.
Runs on while the screen is locked (no PAUSE_LOCKED): that is when it is needed.
Tests: OGPALM (the PALM folder), OGNOW (a file with the unix time to use), OGWAIT (seconds between turns),
       OGONCE=1 (one turn, then exit), OGHOLD (the marker that this helper created PALM/Mesh/use), OGSYS (the battery's
       sysfs folder), OGRECMAX (points at most), OGRECWAIT (seconds between turns while recording), OGTICK (a file: the
       number of turns done, written after each).
```

## route.sh

`pumpkinos-kindle/route.sh`

```text
route.sh: bike routes for the Offgrid app's map (Map > tap the map > Route here). Started by run.sh.
The app writes one line to PALM/Offgrid/routereq:
  route <pack> <lat1> <lon1> <lat2> <lon2>   a route on PALM/Offgrid/maps/<pack>/graph from 1 to 2 (decimal degrees)
  clear                                     forget the route
and reads PALM/Offgrid/routestatus, one line: "idle", "busy", "ok", "error: <text>"; and PALM/Offgrid/route, what bin/route
wrote (tools/route/route.c: "ok METRES MINUTES SNAP1 SNAP2 N", "note <text>" lines, then N lines "lat lon"). The route file
is there only after an "ok", and it stays (also over a restart) until "clear" or the next request.
Of several lines only the last counts. bin/route gets at most ROUTE_WAIT seconds (60); it takes about a second.
The log has states only, never a place. Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
Tests: ROUTE_PALM (the PALM folder), ROUTE_BIN (the program), ROUTE_ONCE=1 (one turn), ROUTE_LOG, ROUTE_WAIT.
```

## tools/mapbuild/build.sh

`tools/mapbuild/build.sh`

```text
Builds mapbuild (static armv7) with the zig compiler from ../../setup.sh. No libraries besides libc and libm.
-ffp-contract=off: no fused multiply-add, so every rounding is the one Python makes (the pack's bytes depend on it).
```

## tools/mapbuild/mapbuild.c

`tools/mapbuild/mapbuild.c`

```text
mapbuild: an OpenStreetMap extract to an Offgrid map pack, made on the Kindle itself (no pack is ever uploaded by us).
Static, libc and libm only; built for the Kindle by build.sh. Started by pumpkinos-kindle/maps.sh ("build <id>").

  gzip -dc REGION.osm.gz | mapbuild OUTDIR WORKDIR [--name NAME] [--date YYYY-MM-DD] [--source TEXT]
                                   [--progress FILE] [--no-graph] [--no-places]

Reads the OSM XML (as osmium writes it: one element per line, nodes sorted by id, then ways, then relations) from
stdin, once, and writes into OUTDIR (made if missing) the same files as tools/osmpack/osmpack.py extract + build and
tools/osmpack/graph.py build would: info, l0.idx l0.dat l1.* l2.* (the map's three levels), places (the places list)
and graph (the bike routes). The formats are described in those two files; the rules (what is drawn, what a bike may
use, how lines are thinned and cut) are ported from them line by line, so the bytes are the same (docs/OFFGRID.md,
"Maps made on the Kindle", says where they can differ: the last bit of cos() of two numbers, and graph.py's order of
nodes in the same 10 m cell, which comes from Python's set order). Tests: tools/mapbuild_test.sh.
NAME and TEXT are written as given (Windows-1252, as the catalog). The input must end with </osm>: a cut download or
a broken gzip gives no pack (exit status 1, nothing left in WORKDIR).

Memory (Frankfurt's BBBike extract: 6.2 M nodes, 1.2 M ways, 1.6 GB of XML): every node's position stays in memory
(8 bytes) with its id packed in blocks (about 2.5 bytes); the map's tiles are made while the ways stream by. The refs of
every way (for relations: a lake's outline is an untagged way named only later) and the ways for bikes go to two files
in WORKDIR, which is made and removed again. Exit status 0 only when every file was written.
```

## tools/mesh/build.sh

`tools/mesh/build.sh`

Builds the mesh daemon.

## tools/mesh/core.h

`tools/mesh/core.h`

```text
MeshCore's companion radio over TCP: '<' len(2, little end first) to the radio, '>' len to us; the first byte of a
frame is the command or answer. One command at a time; codes from 0x80 come by themselves. Included by meshd.c.
```

## tools/mesh/fake_node.py

`tools/mesh/fake_node.py`

```text
A pretend mesh node for trying meshd and the Mesh app: a Meshtastic node or a MeshCore companion radio on a TCP
port, with a few made-up nodes and messages.  fake_node.py meshtastic|meshcore PORT   (serves until stopped)
fake_node.py test ./meshd  runs both against meshd and checks what it writes.
```

## tools/mesh/gen_emoji.py

`tools/mesh/gen_emoji.py`

```text
Makes apps/emoji.h from pumpkinos-kindle/emoji_pic.lua: emoji code point -> picture index on the Unicode plug-in's emoji pages
(shown as U+E000 + index). meshd turns incoming emoji into those and outgoing ones back.  python3 gen_emoji.py > ../../apps/emoji.h
```

## tools/mesh/meshd.c

`tools/mesh/meshd.c`

```text
meshd: talks to a LoRa mesh node over the network for the Mesh app: a Meshtastic node (TCP 4403) or a MeshCore
companion radio (TCP 5000). The Kindle has no LoRa radio; the node does the radio. Both wire formats are written
here by hand from their field numbers and byte layouts (no code or .proto files of either project).

  meshd DIR
    DIR/account   "net meshtastic|meshcore", "host ADDRESS[:PORT]" or (MeshCore only) "ble ADDRESS TYPE"   (written by the app)
                  Bluetooth LE goes through kbt (its ctl and state in /var/local/kbt, or MESHD_KBT) and its mesh.sock, which
                  speaks the same frames as the TCP port does. The app answers the number the node shows with "pin 123456".
    DIR/request   "send CHAT text" | "reload"                        (appended by the app, taken here)
    DIR/active    exists while the app is open; meshd ends IDLE_S after it is gone
    DIR/status    "rev N", "state setup|connecting|pin|on|failed", "why ...", "net ...", "node NAME", "max N", "link wifi|ble"
    DIR/channels  "c<index>|name"
    DIR/nodes     "key|name|short|type|heard|hops|snr|battery"   (key: what a direct chat is called, d<hex>)
    DIR/msgs      "id|chat|from|state|time|text", oldest first; state: in, wait, sent, heard, delivered, failed
    DIR/positions "key|lat|lon" (degrees) for each node that has told its position; "me|lat|lon" for your own node
    DIR/fix       "when got lat lon alt": your own node's latest position report (see fix_write)
Text in these files is in Palm's character set (Windows-1252), or UTF-8 while the app has switched the Unicode plug-in on
(it writes DIR/utf8; then emoji and other scripts come through as they are). DIR/enc says which one the files hold.
Messages are never logged.
```

## tools/mesh/tastic.h

`tools/mesh/tastic.h`

```text
Meshtastic over TCP: frames 94 C3 len(2, big end first) and a protobuf ToRadio / FromRadio. Included by meshd.c.
```

## tools/osmpack/graph.py

`tools/osmpack/graph.py`

```text
graph: the bike routing graph of an Offgrid map pack, from the OpenStreetMap extract the pack was made from.

  python3 -I tools/osmpack/graph.py build  REGION.osm.gz  PACKDIR/graph   (the file "route" and the app read)
  python3 -I tools/osmpack/graph.py stats  PACKDIR/graph
  python3 -I tools/osmpack/graph.py verify PACKDIR/graph  ROUTE           (a route written by "route -s": only segments in the
                                                                          graph, joined end to end, none the wrong way)
Only the Python standard library; the XML is read line by line, as osmpack does. Nothing from the input is ever run.

Which ways a bike may use (bike(), below): cycleway; path, track and bridleway unless bicycle=no (bridleway only with
bicycle=yes); footway and pedestrian only with bicycle=yes/designated/permissive; living_street, residential, unclassified,
road, service; tertiary, secondary and primary (and their links) with a penalty that a cycle lane or track on them lowers.
Never: motorway, trunk, steps, construction, proposed, platforms, areas (area=yes), ferries (route=ferry is not a highway),
access=no/private/agricultural/forestry/delivery or vehicle=no unless bicycle=yes/designated/permissive, bicycle=no.
bicycle=dismount and use_sidepath stay in, at a walking cost. oneway (and junction=roundabout) is kept for bikes unless
oneway:bicycle=no, cycleway[:left|:right|:both]=opposite*, or cycleway:left/right:oneway=no or -1; oneway:bicycle=yes/-1
makes a two-way street one way for bikes; oneway=reversible/alternating is left out.
Cost of a segment: its length times a factor (100 = a quiet street): cycleway 85, cyclestreet/bicycle_road 85, path or
track with bicycle=designated 90, path 105, footway with bicycle 115, track 115, service 110, tertiary 115, secondary 140,
primary 170 (with a cycle lane or track: 105, 110, 120); bad surface (sett, cobblestone) x1.3, unpaved (gravel, dirt,
ground, compacted is fine) x1.25, grass/sand/mud x1.8, tracktype grade3-5 without a surface x1.25; pushing x4.
No elevation, no turn costs, no traffic lights.

Junctions only: a node is a graph node where two usable ways meet, or a way ends; the points between are a segment's
shape (thinned to 2 m). Where only two alike segments meet one after the other, they become one. Only the largest
connected part is kept (a closed campus road is not a place to start from). Frankfurt's pack region (46 x 47 km):
about 4 MB, 280 000 junctions (estimated from the map pack's lines; not yet built from the extract itself).

The file PACKDIR/graph (integers little-endian; varint: 7 bits a byte, low first; zigzag: (v << 1) ^ (v >> 31)):
  header, 48 bytes: "OGR1", u32 nodes N, u32 segments S, u32 shape points P, u16 kinds K, u16 0, i32 lat0 (degrees x 1e7,
                    the middle of the region), u32 bytes of the nodes, u32 bytes of the segments, u32 bytes of the shapes, 0
  kinds      K x (u8 class, u8 flags, u16 factor): class as osmpack (9 footway, 10 path, 12 track, 13 cycleway,
             14 pedestrian, 15 service, 16 residential, 17 tertiary, 18 secondary, 19 primary); flags 1: a to b allowed,
             2: b to a allowed, 4: bad surface, 8: push; the cost of a segment is length * factor / 100
  nodes      N x (zigzag lat, zigzag lon): degrees x 1e6, each from the node before (the first from 0, 0); in Z order
  segments   S x (varint a - the a before, varint b - a, varint length in decimetres, u8 kind), sorted by a; a < b
  shapes     S x (varint count, count x (zigzag lat, zigzag lon) from the point before, the first from a): the points
             between a and b, in the order of the segments
A route program reads it whole (tools/route/route.c). A catalog pack that has one lists "graph" in its files.
```

## tools/osmpack/make_catalog.py

`tools/osmpack/make_catalog.py`

```text
make_catalog: an Offgrid map pack (a folder made by osmpack.py) to a tarball for download, and its line for store/maps.txt.

  python3 -I tools/osmpack/make_catalog.py PACKDIR ID OUT.tar URL [--name "Frankfurt am Main"] [--catalog store/maps.txt]

The tarball is plain (uncompressed) ustar, so busybox tar on the Kindle needs no gzip and the size on the card is known
before the download. It is made the same every time from the same files: names sorted, no folder, mtime 0, owner 0,
mode 0644 (macOS's tar would add ._ files and extended headers). Only the pack's own files go in: info, lN.idx, lN.dat,
graph (the bike routes, graph.py) and places (the places list, osmpack.py) when they are there.
The line printed (and, with --catalog, put into that file in place of a line with the same ID):
  id|Name|bytes|sha256|url|files
Name comes from the pack's info file unless given; the catalog is Windows-1252, as store/index.txt (the app shows it as is).
Only the Python standard library.
```

## tools/osmpack/osmpack.py

`tools/osmpack/osmpack.py`

```text
osmpack: an OpenStreetMap extract (.osm or .osm.gz, XML) to an Offgrid map pack for the Kindle.

  python3 -I tools/osmpack/osmpack.py extract  REGION.osm.gz  CACHE.pickle
  python3 -I tools/osmpack/osmpack.py build    CACHE.pickle   OUTDIR  --name "Frankfurt am Main" [--date 2026-12-20] [--source "..."]
  python3 -I tools/osmpack/osmpack.py find     CACHE.pickle   "Hauptbahnhof"      (where a named feature is in the extract)
  python3 -I tools/osmpack/osmpack.py check    OUTDIR         "Hauptbahnhof"      (the same, read back from the pack)
  python3 -I tools/osmpack/osmpack.py at       OUTDIR         50.107 8.680        (what the finest level has at a place)
  python3 -I tools/osmpack/osmpack.py places   REGION.osm.gz  OUTDIR              (only the places file, for a pack made before)
  python3 -I tools/osmpack/osmpack.py places-list  OUTDIR [KIND]                  (the places file read back, one per line)
  python3 -I tools/osmpack/osmpack.py places-standin  OUTDIR  OUT                 (TESTS ONLY: a stand-in places file from the
                                                                                   pack's own tiles, see places_standin below)

Only the Python standard library. The XML is read line by line (osmium and the usual exporters write one element per line);
nothing from the input is ever run. Stage "extract" keeps only what the map shows, with coordinates, in a cache; "build"
makes the pack from that cache, so the pack can be tuned without reading the extract again.

The pack (all integers little-endian), in OUTDIR:
  info      text: name, bbox, origin, lat0, levels (tile size in metres), grids, date, source, attribution
  l0.idx l0.dat   finest level (tiles of 400 m), l1.* (1600 m), l2.* (6400 m)
  lN.idx    "OGI1", u16 nx, u16 ny, then (nx*ny + 1) u32 offsets into lN.dat; tile (tx, ty) is entry ty*nx + tx,
            its bytes are [off[i], off[i+1]). Tile (0, 0) is the north-west corner of the bbox.
  lN.dat    the tiles one after the other. A tile: varint count, then the features in drawing order:
              u8 class, then by class kind:
                line:  varint n, n points          (points: zigzag varint dx, dy from the point before; the first from 0,0)
                area:  varint rings, per ring varint n, n points   (closed: the last point is not repeated)
                point: u16 x, u16 y, u8 length, name (Windows-1252)
            Coordinates are tile-local, 0..4096 across the tile (x east, y south).
The projection is the pack's own: metres east of the bbox's west edge (lon * 111195 * cos(lat0)) and south of its north
edge (lat * 111195), the same sphere as the app's own distances. Good for a region a few hundred km across.

  places    the places for being out (shelter, water, food, help), with their symbols in the app and its Places list:
            "OGP1", u32 count, then count records sorted by latitude (then longitude):
              u8 kind, zigzag varint dlat, zigzag varint dlon (1e-5 degrees, about a metre, from the record before; the
              first from 0, 0), u8 length, name (Windows-1252, at most 40 bytes), u8 length, tags (at most 48 bytes)
            kind: KINDS below. tags: a short text made here ("1850 m, 40 beds", "Mo-Sa 07:00-20:00", "not drinkable"):
            only what is short and helps out there. Only places inside the bbox. The tiles keep their own place labels
            (classes 45 and 50 to 65, as before: older apps and Mesh draw those); Offgrid draws this file in their place.
```

## tools/route/build.sh

`tools/route/build.sh`

Builds the router.

## tools/route/route.c

`tools/route/route.c`

```text
route: a bike route on the graph of an Offgrid map pack (PALM/Offgrid/maps/<id>/graph, made by tools/osmpack/graph.py).
Static, libc only; built for the Kindle by build.sh. Started by pumpkinos-kindle/route.sh, one route per run.

  route [-s] GRAPH LAT1 LON1 LAT2 LON2

Both points are put on the nearest segment of the graph (anywhere along it, not only at a junction), then A* finds the
cheapest way between them (cost: length times the segment's factor, see graph.py; one way streets only the allowed way).
Writes to stdout:
  ok METRES MINUTES SNAP1 SNAP2 N     length of the route, minutes at 18 km/h, metres from each point to where it was put
  note TEXT                           (0 to 2 lines) when a point is more than 100 m from the nearest way
  LAT LON                             N lines, the route thinned to 3 m (more when there would be more than 1000 points)
  s SEG DIR                           with -s: the segments used, in order (DIR 0: a to b, 1: b to a), for graph.py verify
or "error: TEXT" and exit status 1. Memory: about 20 bytes per node and 20 per segment, plus the shapes (Frankfurt's
region: about 14 MB for a moment); the file itself is read once.
```
