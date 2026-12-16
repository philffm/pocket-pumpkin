# Wi-Fi sharing

System ▸ Wi-Fi ▸ **Share** turns the Kindle into a Wi-Fi repeater: it stays on your router and shares that connection as a hotspot on the other band (5 GHz in, 2.4 GHz out, or the other way round). The work is done by the **kindle-repeater** KUAL extension, which has to be installed in `/mnt/us/extensions/repeater`; nothing of it ships with Palm OS. Without it the page says so.

- **Start / Stop**: starting takes up to a minute (the Kindle rejoins your router through a second Wi-Fi service). While it runs the page shows the hotspot name and password, the band, the router it uses, how many devices are on it, and a QR code that joins them.
- **Band**: auto (the other band than the router), 2.4 GHz or 5 GHz. Changing it while sharing moves the hotspot without dropping the router.
- The hotspot name and password are the ones in the extension's `repeater.conf`. Change them there.
- Sharing keeps the Wi-Fi radio busy and the Kindle awake, so the battery drains fast. Use it on the charger.
- It stays on if you leave Palm OS; stop it here, in KUAL (*Repeater ▸ Stop*) or by restarting the Kindle.

`pumpkin/share.sh` is the helper: the page writes `PALM/Share/request` (`start auto|2437|5180`, `stop`, `band …`), the helper runs the extension and writes its `status` to `PALM/Share/status` while the page is open.

Not tried on a device here: the page, the helper and the QR text (`WIFI:T:WPA;S:…;P:…;;`) were tested with a fake extension and in the simulator.
