#!/bin/sh
# Read-only probe: can the Kindle run Tailscale? Full mode needs a TUN device; otherwise Tailscale runs in
# userspace networking (apps reach the tailnet through a local proxy). Changes nothing.
echo "== arch / kernel"; uname -m; uname -r
echo "== /dev/net/tun"; ls -l /dev/net/tun 2>&1
echo "== tun in kernel"
grep -i tun /proc/misc 2>/dev/null || echo "not in /proc/misc"
( zcat /proc/config.gz 2>/dev/null || cat /proc/config 2>/dev/null ) | grep -E "CONFIG_TUN=|CONFIG_WIREGUARD" || echo "no kernel config readable"
ls /lib/modules/"$(uname -r)" 2>/dev/null | head -3
find /lib/modules -name "tun.ko*" 2>/dev/null | head -2
echo "== iptables / ip"; command -v iptables ip ifconfig
echo "== space and memory"; df -h /mnt/us | tail -1; free | head -2
