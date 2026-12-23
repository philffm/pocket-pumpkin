# Home Control (Home Assistant)

Home Control shows your Home Assistant room by room: lights, switches, fans and covers with an On/Off button, temperature, humidity and power sensors with their value, and your scenes as buttons. Get it from App Shelf (category Cloud). It is not made by the Home Assistant project; it uses Home Assistant's REST API.

## Set up

1. In Home Assistant, open your profile ▸ **Security** ▸ **Long-lived access tokens** and create one (for example "Kindle").
2. Over SSH, write `/mnt/us/homeassistant.conf`:

   ```
   HA_URL=http://homeassistant.local:8123
   HA_TOKEN=paste-the-token-here
   ```

   then `chmod 600 /mnt/us/homeassistant.conf`. The file sits outside the `pumpkin` folder, so updates keep it, and the token never reaches Palm OS.
3. Open Home Control.

## How it works

`ha.sh` (started by `run.sh`) does the talking, and only while the app is open (`PALM/HomeAssistant/active`). Every 30 seconds it asks Home Assistant's template API for the entities of every area (lights, switches, fans, covers, scripts, and temperature, humidity and power sensors that aren't hidden) plus all scenes, and writes them to `PALM/HomeAssistant/states` as `area|entity_id|name|state|unit`, with umlauts in Windows-1252. A tap on On/Off or a scene appends `toggle <entity>` or `on <entity>` to `PALM/HomeAssistant/request`; `ha.sh` calls the matching service and refreshes. Errors go to `pumpkin/ha.log`.

Entities that aren't in an area don't show (except scenes). Assign them an area in Home Assistant to see them.
