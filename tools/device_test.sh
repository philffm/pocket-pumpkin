#!/bin/sh
# device.sh (pumpkinos-kindle) on made-up devices: a fake /sys, /proc and /etc under DEV_ROOT, a stand-in lipc-get-prop.
# Which model is chosen and how, the DEV_* values, PALM/System/caps, PALM/System/hardware (no serial, no address, no
# Bluetooth device name), run.sh's way of taking the values, and the helpers' old values when there is no device.sh.
# Run: sh tools/device_test.sh   (SH=dash or SH="busybox sh" picks the shell device.sh runs under)
SH=${SH:-sh}
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
has() { [ -e "$1" ] && echo y || echo n; }
R=$D/root P=$D/PALM L=$D/logs
mkdir -p $D/bin
printf '#!/bin/sh\n[ -f %s/lipchang ] && exec sleep 30\necho "Powerd state: Active"\n' $D > $D/bin/lipc-get-prop
chmod +x $D/bin/lipc-get-prop
export PATH=$D/bin:$PATH DEV_ROOT=$R DEV_PALM=$P DEV_LOGDIR=$L DEV_CONFDIR=$H/devices DEV_WAIT=1
unset DEVICE PUMPKIN_HOME
SERIAL=G0FAKE00SERIAL42 MAC=a1:b2:c3:d4:e5:f6
fresh() {   # $1: kt5 (the fingerprint holds) or other (a device nobody knows)
  rm -rf $R $P $L; mkdir -p $R/proc/bus/input $R/sys/class/graphics/fb0 $R/sys/class/thermal/thermal_zone0 $R/etc $R/lib $P $L
  echo $SERIAL > $R/proc/usid
  printf 'processor\t: 0\nHardware\t: Fake MT8110 board\n' > $R/proc/cpuinfo
  printf 'MemTotal:         512000 kB\nMemFree: 1 kB\n' > $R/proc/meminfo
  echo "Kindle 5.17.1.0.3 ($SERIAL)" > $R/etc/prettyversion.txt
  : > $R/lib/libc-2.20.so
  echo soc_thermal > $R/sys/class/thermal/thermal_zone0/type
  { printf 'I: Bus=0018 Vendor=0000\nN: Name="cyttsp5_mt"\nU: Uniq=%s\n\nI: Bus=0019 Vendor=0001\nN: Name="gpio-keys"\n\n' $MAC
    printf 'I: Bus=0005 Vendor=0001\nN: Name="Alice Keyboard"\nU: Uniq=%s\n\nI: Bus=0003 Vendor=0002\nN: Name="Bob Keyboard"\n\n' $MAC
    printf 'I: Bus=0006 Vendor=0003\nN: Name="Carol Headset %s"\n' $MAC; } > $R/proc/bus/input/devices
  if [ "$1" = kt5 ]; then
    mkdir -p $R/sys/class/power_supply/bd71827_bat $R/sys/class/bluetooth/hci0
    echo Battery > $R/sys/class/power_supply/bd71827_bat/type
    echo 1072,2896 > $R/sys/class/graphics/fb0/virtual_size
    echo $MAC > $R/sys/class/bluetooth/hci0/address
  else
    mkdir -p $R/sys/class/power_supply/other_bat; echo Battery > $R/sys/class/power_supply/other_bat/type
    echo 1236,1648 > $R/sys/class/graphics/fb0/virtual_size
  fi
  echo 8 > $R/sys/class/graphics/fb0/bits_per_pixel
}
val() { (cd $H && DEVICE=$DEVICE $SH ./device.sh env) | sed -n "s/^DEV_$1=//p"; }

echo "-- the Kindle 11th gen basic, by its fingerprint"
fresh kt5
chk "model" "$(val MODEL)" kt5
chk "found by the fingerprint" "$(val MATCH)" fingerprint
chk "name" "$(val NAME)" "Kindle 11th gen basic (2022)"
chk "battery as offgrid.sh had it" "$(val BATTERY_DIR)" /sys/class/power_supply/bd71827_bat
chk "power supplies as usb.sh had them" "$(val POWER_SUPPLY_DIR)" /sys/class/power_supply
chk "panel" "$(val PANEL_WIDTH)x$(val PANEL_HEIGHT) $(val PANEL_DPI)" "1072x1448 300"
chk "a value with a comment after it" "$(val SOC)" "MediaTek MT8110 / MT8512"
chk "a key that is only a comment: not set" "$(val USB_WET_DIR)" ""
chk "caps" "$(tr '\n' ' ' < $P/System/caps)" "bluetooth 1 frontlight 1 warmlight 0 color 0 touch 1 accel 0 uwb 0 "
chk "caps: nothing about what is unknown" "$(grep -c 'battery_current\|usb_wet\|adc' $P/System/caps)" 0
chk "no leftover" "$(ls $P/System)" caps
fresh kt5; echo 1072,1448 > $R/sys/class/graphics/fb0/virtual_size; chk "fingerprint: panel exactly" "$(val MODEL)" kt5
echo 1448,1072 > $R/sys/class/graphics/fb0/virtual_size; chk "fingerprint: panel turned" "$(val MODEL)" kt5
rm $R/sys/class/graphics/fb0/virtual_size; echo "U:1072x1448p-0" > $R/sys/class/graphics/fb0/modes; chk "fingerprint: panel from modes" "$(val MODEL)" kt5
rm $R/sys/class/graphics/fb0/modes; chk "fingerprint: no panel size, no match" "$(val MODEL)" generic
echo "-- the Kindle Paperwhite 12th gen, same battery chip as the KT5, told apart by the panel"
fresh kt5; echo 1272,3392 > $R/sys/class/graphics/fb0/virtual_size; echo "U:1272x1696p-0" > $R/sys/class/graphics/fb0/modes
chk "pw12: model" "$(val MODEL)" pw12
chk "pw12: name" "$(val NAME)" "Kindle Paperwhite 2024"
chk "pw12: caps say there is a warm light" "$(sed -n 's/^warmlight //p' $P/System/caps)" 1
chk "pw12: the glass is smaller than the frame buffer" "$(cat $P/System/inset 2>/dev/null)" "8 16"
fresh kt5; rm -r $R/sys/class/power_supply/bd71827_bat; chk "fingerprint: other battery, no match" "$(val MODEL)" generic

echo "-- by the screen library's name in an earlier log"
fresh other; echo "[FBInk] Detected a Kindle Basic 4 (Cava) (0x414)" > $L/previous-kual.log
chk "model" "$(val MODEL)" kt5; chk "how" "$(val MATCH)" fbink
fresh other; { i=0; while [ $i -lt 400 ]; do echo "line $i"; i=$((i + 1)); done; echo "Basic 4 (Cava)"; } > $L/pumpkin.log
chk "only the start of a log is read" "$(val MODEL)" generic

echo "-- encrypted: run from a folder in RAM that has device.sh as a link, the devices in pumpkin/"
fresh kt5; E=$D/ram; mkdir -p $E; ln -s $H/device.sh $E/device.sh
out=$(cd $E && unset DEV_CONFDIR DEV_PALM; PUMPKIN_HOME=$H $SH ./device.sh env | sed -n 's/^DEV_MODEL=//p')
chk "found" "$out" kt5
chk "caps in the RAM folder's PALM" "$(cat $E/vfs/app_card/PALM/System/caps 2>/dev/null | head -n 1)" "bluetooth 1"
chk "nothing in pumpkin/" "$(has $H/vfs)" n

echo "-- a device nobody knows"
fresh kt5; (cd $H && $SH ./device.sh caps); chk "caps there from before" "$(has $P/System/caps)" y
fresh other; mkdir -p $P/System; echo "bluetooth 0" > $P/System/caps
chk "generic" "$(val MODEL)" generic
chk "how" "$(val MATCH)" none
chk "name" "$(val NAME)" "Unknown device"
chk "no battery path: offgrid.sh keeps its own" "$(val BATTERY_DIR)" ""
chk "no feature set" "$( (cd $H && $SH ./device.sh env) | grep -c '^DEV_HAS_')" 0
chk "caps file taken away: System hides nothing" "$(has $P/System/caps)" n

echo "-- chosen by hand"
fresh other; echo "kt5 # my Kindle" > $P/device; chk "PALM/device" "$(val MODEL) $(val MATCH)" "kt5 override"
echo "../../etc/passwd" > $P/device; chk "PALM/device: not a device name, ignored" "$(val MODEL)" generic
echo "nosuchthing" > $P/device; chk "PALM/device: no such conf, ignored" "$(val MODEL)" generic
rm $P/device; DEVICE=kt5; chk "DEVICE" "$(val MODEL) $(val MATCH)" "kt5 env"; DEVICE=Bad/Name; chk "DEVICE: bad name ignored" "$(val MODEL)" generic; unset DEVICE

echo "-- serial prefix (a conf made up for the test)"
C=$D/conf; mkdir -p $C; cp $H/devices/*.conf $C/
printf 'name Test reader\nserial_prefix G0FA\nhas_bluetooth 0\nbad-key 1\nx $(touch %s/pwned)\nroot /elsewhere\nwait 99\n' $D > $C/test.conf
fresh other
chk "serial prefix" "$(DEV_CONFDIR=$C val MODEL) $(DEV_CONFDIR=$C val MATCH)" "test serial"
chk "a value is never run" "$(DEV_CONFDIR=$C val X)" "\$(touch $D/pwned)"
chk "a bad key is left out" "$( (cd $H && DEV_CONFDIR=$C $SH ./device.sh env) | grep -c 'bad')" 0
chk "keys named like the test settings are left out" "$( (cd $H && DEV_CONFDIR=$C $SH ./device.sh env) | grep -c '^DEV_ROOT\|^DEV_WAIT')" 0
chk "caps from that conf" "$(cat $P/System/caps)" "bluetooth 0"
echo "-- run.sh takes the values line by line"
# run.sh's own lines (from the file), with a bad line added to what device.sh says
{ echo "cd $H; DEV_CONFDIR=$C; export DEV_CONFDIR"
  sed -n "/^  while IFS='=' read -r k v; do/,/^DEVEOF/p" $H/run.sh | sed '/device\.sh env/a\
DEV_BAD;KEY=1'
  echo 'echo "$DEV_MODEL|$DEV_NAME|$DEV_X|${DEV_BAD:-none}"'; } > $D/take.sh
chk "run.sh lines found" "$(grep -c 'DEVEOF\|DEV_BAD;KEY' $D/take.sh)" 3
out=$($SH $D/take.sh)
chk "values taken, nothing run" "$out|$(has $D/pwned)" "test|Test reader|\$(touch $D/pwned)|none|n"

echo "-- sourced"
fresh kt5
out=$(cd $H && . ./device.sh; echo "$DEV_MODEL $DEV_BATTERY_DIR"; env | grep -c '^DEV_MODEL=kt5$')
chk "defines and exports" "$out" "kt5 /sys/class/power_supply/bd71827_bat
1"
chk "sourcing writes nothing" "$(ls $P)" ""
out=$(cd $H && sh -c '. ./device.sh; echo still here')
chk "sourcing does not end the shell" "$out" "still here"

echo "-- show"
chk "show" "$(cd $H && $SH ./device.sh show | head -n 1)" "model kt5 (fingerprint)"
chk "show writes nothing" "$(ls $P)" ""

echo "-- hardware report"
fresh kt5
(cd $H && $SH ./device.sh report)
W=$P/System/hardware
chk "written" "$(has $W)" y
chk "model" "$(sed -n 's/^model //p' $W)" kt5
chk "firmware, serial taken out" "$(sed -n 's/^firmware //p' $W)" "Kindle 5.17.1.0.3 ((serial))"
chk "no serial anywhere" "$(grep -c "$SERIAL\|G0FAKE" $W)" 0
chk "no MAC anywhere" "$(grep -ci "$MAC\|a1:b2" $W)" 0
chk "no keyboard or headset names (Bluetooth, USB, virtual bus)" "$(grep -c 'Alice\|Bob\|Carol' $W)" 0
chk "built-in inputs by name" "$(grep '^input [a-z]' $W | tr '\n' ' ')" "input cyttsp5_mt input gpio-keys "
chk "the others: bus only" "$(grep '^input (' $W | tr '\n' ' ')" "input (bus 0005, name left out) input (bus 0003, name left out) input (bus 0006, name left out) "
chk "cpu" "$(sed -n 's/^cpu_hardware //p' $W) / $(sed -n 's/^cpu_count //p' $W)" "Fake MT8110 board / 1"
chk "memory" "$(sed -n 's/^mem_total_kb //p' $W)" 512000
chk "panel" "$(sed -n 's/^fb_virtual_size //p' $W) $(sed -n 's/^fb_bits_per_pixel //p' $W)" "1072,2896 8"
chk "battery path found" "$(grep -c '^path /sys/class/power_supply/bd71827_bat found$' $W)" 1
chk "udc path missing" "$(grep -c '^path /sys/class/udc missing$' $W)" 1
chk "power supplies" "$(grep '^power_supply' $W)" "power_supply bd71827_bat Battery"
chk "thermal" "$(grep '^thermal' $W)" "thermal thermal_zone0 soc_thermal"
chk "glibc" "$(sed -n 's/^glibc //p' $W)" 2.20
chk "lipc" "$(sed -n 's/^lipc //p' $W)" works
chk "bluetooth" "$(sed -n 's/^bluetooth //p' $W)" present
chk "no leftover" "$(ls $P/System | tr '\n' ' ')" "caps hardware "
: > $D/lipchang; t0=$(date +%s); (cd $H && $SH ./device.sh report); t1=$(date +%s); rm $D/lipchang
chk "lipc that hangs: given up" "$(sed -n 's/^lipc //p' $W)" fails
chk "lipc that hangs: within seconds" "$([ $((t1 - t0)) -le 5 ] && echo y || echo "$((t1 - t0)) s")" y
fresh other; (cd $H && $SH ./device.sh report)
chk "unknown device: report all the same" "$(sed -n 's/^model //p' $W) $(sed -n 's/^bluetooth //p' $W)" "generic absent"

echo "-- the helpers without device.sh: their old values"
(cd $H; unset DEV_BATTERY_DIR DEV_POWER_SUPPLY_DIR DEV_UDC_DIR OGSYS USBSYS USBUDC
  eval "$(grep '^SYS=' offgrid.sh)"; chk "offgrid.sh" "$SYS" /sys/class/power_supply/bd71827_bat
  eval "$(grep '^S=\|^U=' usb.sh)"; chk "usb.sh" "$S $U" "/sys/class/power_supply /sys/class/udc"
  b=$(sed -n 's/^  for b in \(.*\)\/\*; do$/\1/p' usbwatch.sh); eval "b=$b"; chk "usbwatch.sh" "$b" /sys/class/power_supply
  b=$(sed -n 's/^  for b in \(.*\)\/\*; do$/\1/p' run.sh); eval "b=$b"; chk "run.sh" "$b" /sys/class/power_supply
  DEV_BATTERY_DIR=/x; eval "$(grep '^SYS=' offgrid.sh)"; chk "offgrid.sh with a device value" "$SYS" /x
  OGSYS=/t; eval "$(grep '^SYS=' offgrid.sh)"; chk "offgrid.sh: its test hook still first" "$SYS" /t
  DEV_UDC_DIR=/u; eval "$(grep '^S=\|^U=' usb.sh)"; chk "usb.sh with a device value" "$U" /u
  exit $fail) || fail=1

echo "-- shelf.sh: model and caps in PALM/System/info"
S=$D/shelf; mkdir -p $S/vfs/app_card/PALM/System
printf 'bluetooth 0\nfrontlight 1\n' > $S/vfs/app_card/PALM/System/caps
awk '/^system_info\(\) \{/ { on = 1 } on { print } on && /^\}/ { exit }' $H/shelf.sh > $D/si.sh
out=$(cd $S && current() { echo 1.3.1; }; ssh_state() { echo none; }; HOME_P=.; DEV_NAME="Kindle 11th gen basic (2022)"; . $D/si.sh; system_info; cat vfs/app_card/PALM/System/info)
chk "model line" "$(printf '%s\n' "$out" | sed -n 's/^model //p')" "Kindle 11th gen basic (2022)"
chk "caps line" "$(printf '%s\n' "$out" | sed -n 's/^caps //p')" "bluetooth=0 frontlight=1"
chk "the old lines unchanged" "$(printf '%s\n' "$out" | sed -n 1p; printf '%s\n' "$out" | grep -c '^storage \|^wifi \|^radio \|^ssh ')" "version 1.3.1
4"
rm $S/vfs/app_card/PALM/System/caps
out=$(cd $S && current() { echo 1.3.1; }; ssh_state() { echo none; }; HOME_P=.; unset DEV_NAME; . $D/si.sh; system_info; cat vfs/app_card/PALM/System/info)
chk "without device.sh: as before" "$(printf '%s\n' "$out" | grep -c '^model\|^caps')" 0

echo "-- the Wi-Fi interface: DEV_WIFI_IF, wlan0 when not set"
printf 'Inter-| sta-|   Quality        |   Discarded packets\n face | tus | link level noise |  nwid  crypt\n  wlan0: 0000   60.  -50.  -256        0      0\n  wlan1: 0000   30.  -70.  -256        0      0\n' > $D/wireless
(cd $H; unset DEV_WIFI_IF
  # a function, not a file in PATH: busybox sh may run its own ifconfig before looking there
  ifconfig() { echo "$1" >> $D/ifc.log; [ "$1" = "$WANT_IF" ] && echo "          inet addr:10.1.2.3  Bcast:10.1.2.255"; return 0; }
  eval "$(grep '^myip()' screen.sh)"
  : > $D/ifc.log; chk "screen.sh: wlan0 by default" "$(WANT_IF=wlan0 myip) $(cat $D/ifc.log)" "10.1.2.3 wlan0"
  : > $D/ifc.log; chk "screen.sh: the device's interface" "$(DEV_WIFI_IF=wlan1 WANT_IF=wlan1 myip) $(cat $D/ifc.log)" "10.1.2.3 wlan1"
  sigline=$(grep '^    sig=$(awk' run.sh | sed "s|/proc/net/wireless|$D/wireless|")
  chk "run.sh signal line found" "$(printf '%s\n' "$sigline" | grep -c "$D/wireless")" 1
  eval "$sigline"; chk "run.sh: signal of wlan0 by default" "$sig" 80
  DEV_WIFI_IF=wlan1; eval "$sigline"; chk "run.sh: signal of the device's interface" "$sig" 40
  # every script that names the interface takes it from DEV_WIFI_IF (comments aside)
  left=$(grep -n 'wlan0' run.sh shelf.sh wifi.sh dict.sh maps.sh wiki.sh screen.sh mastodon.sh phone.sh cast.sh | grep -v '^[^:]*:[0-9]*: *#' | sed 's/\${DEV_WIFI_IF:-wlan0}//g' | grep 'wlan0')
  chk "no wlan0 written in a helper but as the default" "$left" ""
  exit $fail) || fail=1

[ $fail = 0 ] && echo "all ok" || echo "SOME FAILED"
exit $fail
