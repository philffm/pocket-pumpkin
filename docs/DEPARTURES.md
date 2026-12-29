# Transit

The app was called Departures; files and folders still use that name, so your places carry over.

Trains and buses from where you are, on *App Shelf* ▸ Cloud. No account needed.

## Use
- **Where you are** is at the top right: tap it to pick one of your places, or **Automatic** (your Home). The Kindle has no GPS.
- **Where to**: tap a chip. There is one for each of your places, one for what your calendar says, and **Other...** to type a stop or an address. A typed stop can be kept with **Save place**. Only what you tap is fetched.
- **Places**: **Add** searches for a stop or an address; then give it any labels you like. The first place labelled **Home** and the first labelled **Work** drive the automatic choices. The labels at the top narrow the list. A tap on a place offers its departure board, **I am here**, labels, nickname and remove.
- **The board**: up to 100 departures, the arrow keys page through them. What left in the last ten minutes is there too, in gray; the board opens with the two that left last above the coming ones. Long-distance trains carry their own name (ICE 314), not the line's number.
- **A departure**: tap a row on a live board and its stops show at once (little data), and the map follows where that service is now (moved on every 5 s, asked again once a minute, its card open). **Stops** there lists all stops of the trip (time, platform, delay, cancelled stops). The saved offline board does not know the trips. When the map service does not list the vehicle, the ring is where the timetable puts it.
- **Map** (on the start screen) has two tabs. **Lines**, the first, is the plan of the rail network around the place you are at (see below). **Map** is the world and the area around your places: tap a dot for that place. The small dots are the places you have **visited** (below). **Live**, at the same spot on both, is off until tapped: the vehicles move on the plan, or the street map around the place opens with them on it. The Map tab needs no network; the plan is downloaded once per place and kept.
- **The small map** on the main screen (while nothing is picked) shows your favourites only; tap it for the big map.
- **Visited** (Places > Visited): every place you have been to or looked at, not only the favourites (up to 300, the oldest go first). A place you tap in a search is kept there. **Add** searches for one; tap a row, then **Favourite** (the usual way to keep a stop, with labels) or **Remove**. Other things go in by themselves: Offgrid's marked points and its last position, and your own Mesh node. A text file `PALM/Departures/import.txt` with `lat,lon,name` per line is taken in once and renamed `import.done`. Other apps can append lines `lat<TAB>lon<TAB>name` to `PALM/Departures/visited.in`.
- **Save offline** (in Places) keeps the next two days from where you are, for when there is no network. Busy stops reach less far.

## Lines

A vehicle on the **Lines** plan and on the **Live** map is drawn as a train carriage lying along its line, the line number turned with it; its rounded nose points the way it is going (no nose: not known). On the plan, tap one to see where it is going; that asks Transitous about this one trip.

The **Lines** tab shows the suburban (S), underground (U) and tram network in about 14 by 18 km around the place. `departures.sh` asks Transitous once for every vehicle moving in ten minutes of the next working day (about nine in the morning there) and `departures.lua` (mode `net`) makes stations and stretches of it, with the centre spread so it stays readable. The result is kept in `PALM/Departures/net_<place>`. **-** and **+** zoom, a tap on a station names it, a tap elsewhere moves the map. Public holidays and building work show as they are in the timetable. Where there is more than the app holds (500 stations), trams are left out. **Live** puts the trains and trams on the plan where they are now (positions from the timetable, live where the operator sends it), each on the stretch it is running; it asks again every 75 seconds and stops ten minutes after the last tap. Between two answers, here and on the Live map, the vehicles are moved on the Kindle: each answer is turned into where they will be every ten seconds for a minute and a half, from their timetable and delays. These are estimates, not GPS. Test: `sh tools/net_test.sh`.

## Calendar
The next 7 days of Date Book are read on the Kindle. An event names a place when it has a location (Nextcloud keeps it as the first line of the note) or when its title says `in <place>` or `@<place>`, such as *BBQ in Chiva*. A place you have is offered as a way there that arrives in time; any other is searched for when you tap it. Calendar text is only sent to the timetable service when you tap the chip. Repeating events count on their first date only.

## The line on Home and the lock screen
From where you are to the place your calendar names within 12 hours, else to Work, else (when you are at Work) to Home. It is fetched again when its first departure has left or after half an hour, never more than every 5 minutes. Turn it off under **System ▸ Settings ▸ Home and lock screen ▸ Next train on Home**.

## Data
- Timetables and live times: [Transitous](https://transitous.org), a community service for open source, non-commercial projects ([sources and their terms](https://transitous.org/sources/)). Address search uses data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).
- Map outlines: [Natural Earth](https://www.naturalearthdata.com), public domain (`apps/Departures/gen_map.py` makes `map.h`).

## How it works
`departures.sh` (started by `run.sh`) does the network and `departures.lua` reads the answers. The app appends requests to `PALM/Departures/request` and shows the files the helper writes; your places are in `PALM/Departures/favs`.
