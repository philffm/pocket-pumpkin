# Listen

One app for what you hear. **New; tried only in the simulator and with test data.** The four views are tabs: **Library**, **Radio**, **Podcasts**, **Speakers**. The list at the top right chooses the part of the library (Nextcloud, Offline, Favorites, Up next) and shows where the sound goes.

- **Library:** your music as in [Music](MUSIC.md) (Nextcloud, kept offline, favorites, up next).
- **Radio:** your stations (shared with Music) and a search on radio-browser.info by name, country, language or tag. Tap + to keep a station.
- **Podcasts:** subscribe by RSS address, list episodes, play, skip 30 seconds, sleep timer. Where you stopped is saved.
- **Sync:** with a Nextcloud that has GPodderSync. In Accounts, open your Nextcloud account, tap Sign in again, then Check, tick Podcasts and Save.
- **Speakers:** the MPD remote of Music.

Sound goes over Bluetooth through `audio.sh`; change the speaker in System > Bluetooth. Directory search is off; subscribe by address. The helper is `listen.sh`.
