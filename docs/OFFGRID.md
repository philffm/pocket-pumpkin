# Offgrid

For being on the road without a network. **Tried only in the simulator and with test data; not yet on a real trip.**

- **Compass, points, trip.** A compass, points you save and name (export and import as GPX), and a trip log.
- **Weather** from the Kindle's barometer: the pressure over the last hours, logged every ten minutes when you switch it on.
- **Map.** Offline, from map packs made from OpenStreetMap data (© OpenStreetMap contributors, ODbL). A pack has three zoom levels and sits in `PALM/Offgrid/maps/<name>/`; choose the region in the app. One for Frankfurt is included. Make your own with `tools/osmpack/osmpack.py` from an `.osm` or `.osm.gz` extract (for example from BBBike).
- **Send a point** over [Mesh](MESH.md) to a channel.
- **Safety timer.** Set how long you will be out; if you don't stop it in time, Offgrid sends your last position over your Mesh node, and again at longer gaps. While a timer runs the Kindle stays awake and keeps Wi-Fi on, which costs battery. If the Kindle is off or crashed, nothing is sent.

Times are shown in your time zone. Files are in `PALM/Offgrid/` (`timer`, `alarm`, `sos`, `last`, `barolog`); the helper is `offgrid.sh`.
