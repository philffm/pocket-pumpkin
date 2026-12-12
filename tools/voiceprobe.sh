#!/bin/sh
# voiceprobe.sh: could this Kindle ever do calls? Looks for the pieces a call needs and changes nothing:
# a microphone or sound input, Bluetooth hands-free (HFP/HSP, SCO), USB host for a USB headset.
# Headphones connected helps. The result is also in /mnt/us/voiceprobe.txt.
{
  echo "== kernel: $(uname -r)"
  echo "== sound cards"; cat /proc/asound/cards 2>&1; cat /proc/asound/pcm 2>&1; ls /dev/snd 2>&1 | tr '\n' ' '; echo
  for t in arecord aplay amixer; do command -v $t >/dev/null && echo "$t: yes"; done
  command -v arecord >/dev/null && arecord -l 2>&1 | head
  echo "== bluetooth stack"
  ls /usr/bin /usr/sbin /usr/lib 2>/dev/null | grep -i -E "bt|blue|ace_|bluedroid|a2dp|hfp|sco" | tr '\n' ' '; echo
  ls -la /data/misc/bluedroid /var/local/bluedroid /etc/bluetooth 2>/dev/null | head -20
  /usr/bin/ace_bt_cli 2>&1 | head -40
  /usr/bin/ace_bt_cli help 2>&1 | head -60
  echo "== hands-free in the libraries"
  for f in $(ls /usr/lib/*bt* /usr/lib/*blue* /usr/lib/*ace* /usr/bin/*bt* 2>/dev/null); do
    n=$(strings "$f" 2>/dev/null | grep -i -c -E "hf_client|hfp|handsfree|hands-free|headset|sco_|bta_ag|hsp")
    [ "$n" -gt 0 ] && echo "$f: $n" && strings "$f" | grep -i -E "hf_client|hfp|handsfree|sco_" | sort -u | head -8
  done
  grep -i -E "hfp|hsp|sco|profile" /etc/bluetooth/*.conf /data/misc/bluedroid/*.conf 2>/dev/null | head
  echo "== sco in the kernel"; cat /proc/net/bluetooth/sco 2>&1 | head -3; ls /proc/net/bluetooth 2>&1
  echo "== usb host"
  ls /sys/class/udc /sys/bus/usb/devices 2>&1 | tr '\n' ' '; echo
  (zcat /proc/config.gz 2>/dev/null || cat /boot/config* 2>/dev/null) | grep -E "CONFIG_USB_OTG|CONFIG_USB_EHCI|CONFIG_USB_XHCI|CONFIG_USB_MUSB|CONFIG_SND_USB_AUDIO|CONFIG_BT_|CONFIG_SND_SOC" | head -30
  ls /lib/modules/$(uname -r) 2>&1 | head
  echo "== audio services"
  for s in com.lab126.audiomgrd com.lab126.btfd com.lab126.playermgr; do echo "-- $s"; lipc-probe -v $s 2>&1 | head -40; done
} > /mnt/us/voiceprobe.txt 2>&1
cat /mnt/us/voiceprobe.txt
