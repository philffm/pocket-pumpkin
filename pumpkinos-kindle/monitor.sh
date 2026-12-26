#!/bin/sh
# monitor.sh: once a minute, writes down how busy the Kindle is (CPU, memory, battery, the Palm app in front, the
# largest consumer) and, while the Monitor app is open, lays out what it draws. Started by run.sh.
#   PALM/Monitor/active   written by the app: "overview 24", "overview 7", "procs", "sens now", "sens batt" or
#                         "sens this"; gone when it closes
#   PALM/Monitor/view     what to draw
# The history stays in /tmp and is added to pumpkin/monitor.log every 10 minutes; a week is kept. A line is
# "time cpu*10 used-MB battery charging app largest its-cpu*10", or "time S seconds" for a sleep.
D=${MONDIR:-vfs/app_card/PALM/Monitor}
T=${MONTMP:-/tmp}
P=${MONPROC:-/proc}
HIST=$T/monitor.hist
NEW=$T/monitor.new                                   # lines not on the drive yet
KEEP=${MONKEEP:-${PUMPKIN_HOME:-.}/monitor.log}
LOG=${MONLOG:-${PUMPKIN_HOME:-.}/pumpkin.log}
PARENT=${MONPARENT:-$PPID}                           # run.sh: what runs under it and isn't a helper is its own
EVERY=${MONEVERY:-60}
SYS=${MONSYS:-/sys}                                  # the Sensors pages read from here, and only read
WEEK=604800

# one reading of the processes against the one before ($1): "cpu <percent*10>" (not on the first),
# "mem <used> <total>" in MB and "p <name> <percent*10> <MB>" for each group, tab separated
measure() {
  cat $P/[0-9]*/stat 2>/dev/null | awk -v prev="$1" -v parent="$PARENT" '
    BEGIN {
      FS = " "
      split("ncsync.sh=Nextcloud sync,weather.sh=Weather,shelf.sh=App Shelf,ha.sh=Home Control,accounts.sh=Accounts,rss.sh=News,mpd.sh=MPD speakers," \
            "mastodon.sh=Mastodon,mail.sh=Mail,departures.sh=Transit,wiki.sh=Wiki,highlights.sh=Highlights,videotext.sh=Videotext,web.sh=Web,wifi.sh=Wi-Fi,ride.sh=Ride," \
            "books.sh=Reader,usb.sh=USB watch,claude.sh=Claude,alarm.sh=Alarm,audio.sh=Sound,phone.sh=Phone," \
            "monitor.sh=Monitor,btvoice.sh=Headset mic,pumpkin=Palm OS,dropbear=SSH,baresip=Phone,run=Start script & network", m, ",")
      for (i in m) { split(m[i], kv, "="); nice[kv[1]] = kv[2] }
    }
    FILENAME != "-" {                                # /proc/stat and /proc/meminfo
      if ($1 == "cpu") { total = $2 + $3 + $4 + $5 + $6 + $7 + $8 + $9; busy = total - $5 - $6 }
      if ($1 == "MemTotal:") mt = $2
      if ($1 == "MemAvailable:") ma = $2
      next
    }
    {
      pid = $1
      a = index($0, "("); b = 0; rest = $0
      while ((i = index(rest, ")")) > 0) { b += i; rest = substr(rest, i + 1) }
      comm[pid] = substr($0, a + 1, b - a - 1)
      split(rest, f, " ")                            # f[1] state, f[2] parent, f[12..15] CPU ticks, f[22] pages
      pp[pid] = f[2]; ticks[pid] = f[12] + f[13] + f[14] + f[15]; rss[pid] = f[22]
    }
    function group(pid,    p, n) {
      p = pid
      for (n = 0; n < 20 && (p in comm); n++) {
        if (comm[p] ~ /\.sh$/ || comm[p] == "pumpkin") return comm[p]
        if (p == parent) return "run"
        p = pp[p]
      }
      if (pid == 2 || pp[pid] == 2) return "Linux kernel"
      return comm[pid]
    }
    END {
      for (pid in comm) {
        g = group(pid); if (g in nice) g = nice[g]
        sum[g] += ticks[pid]; mem[g] += rss[pid]
      }
      first = 1
      while ((getline line < prev) > 0) {
        split(line, q, "\t"); first = 0
        if (q[1] == "cpu") { wt = q[2]; wb = q[3] } else was[q[1]] = q[2]
      }
      close(prev)
      d = total - wt
      if (!first && d > 0) printf "cpu\t%d\n", (busy - wb) * 1000 / d + 0.5
      printf "mem\t%d\t%d\n", (mt - ma) / 1024, mt / 1024
      for (g in sum) {
        c = (!first && d > 0 && (g in was)) ? (sum[g] - was[g]) * 1000 / d : 0
        if (c < 0) c = 0
        if (c > 1000) c = 1000
        printf "p\t%s\t%d\t%d\n", g, c + 0.5, mem[g] / 256 + 0.5
      }
      printf "cpu\t%.0f\t%.0f\n", total, busy > prev
      for (g in sum) printf "%s\t%.0f\n", g, sum[g] > prev
    }' $P/stat $P/meminfo -
}

# the Palm app in front: PumpkinOS logs when each app is called and when it returns; code 0 is a normal start.
# This starts before Palm OS does: what the log holds by then is from the run before
OFF=$(wc -c 2>/dev/null < "$LOG" || echo 0); OFF=$((OFF + 0))
: > $T/monitor.stack
front() {
  size=$(wc -c < "$LOG" 2>/dev/null) || return
  [ "$size" -lt "$OFF" ] && OFF=0 && : > $T/monitor.stack
  [ "$size" -gt "$OFF" ] || return
  tail -c +$((OFF + 1)) "$LOG" 2>/dev/null | head -c $((size - OFF)) | awk -v stack="$T/monitor.stack" '
    BEGIN { while ((getline l < stack) > 0) s[++n] = l; close(stack) }
    /calling pilot_main for "/ {
      split($0, q, "\""); split(q[3], w, " "); s[++n] = w[3] "\t" q[2] }      # q[3]: " with code N as ..."
    /pilot_main "[^"]*" returned/ {
      split($0, q, "\""); for (i = n; i > 0; i--) { split(s[i], e, "\t"); if (e[2] == q[2]) { n = i - 1; break } } }
    END { printf "" > stack; for (i = (n > 30 ? n - 29 : 1); i <= n; i++) print s[i] > stack }'
  OFF=$size
}
app() { awk -F'\t' '$1 == 0 { a = $2 } END { gsub(/ /, "_", a); print a == "" ? "-" : a }' $T/monitor.stack; }

batt() { bl=- bc=0; read -r bl bc 2>/dev/null < "${D%/*}/battery"; }
keep() { echo "$*" >> $HIST; echo "$*" >> $NEW; }

record() {   # one line of history
  front
  measure $T/monitor.prev > $T/monitor.now
  batt
  awk -F'\t' -v t="$(date +%s)" -v batt="${bl:--}" -v chg="${bc:-0}" -v app="$(app)" '
    $1 == "cpu" { cpu = $2; have = 1 }
    $1 == "mem" { used = $2 }
    $1 == "p" && $3 >= most { most = $3; top = $2 }
    END { gsub(/ /, "_", top); if (have) print t, cpu, used, batt, chg, app, (most > 0 ? top : "-"), most + 0 }
  ' $T/monitor.now > $T/monitor.line
  read -r line < $T/monitor.line && keep "$line"
}

flush() { [ -s $NEW ] && cat $NEW >> "$KEEP" 2>/dev/null && : > $NEW; }
trim() {     # a week, in /tmp and on the drive
  awk -v from=$(($(date +%s) - WEEK)) '$1 >= from' $HIST > $HIST.tmp && mv $HIST.tmp $HIST
  cp $HIST "$KEEP.tmp" 2>/dev/null && mv "$KEEP.tmp" "$KEEP" && : > $NEW
}

# ------------------------------------------------------------------ the Sensors pages
# Nothing here is assumed about this Kindle: it looks at what /sys offers, reads it (never writes, never talks to a
# bus) and leaves a line out when the file isn't there or the value can't be right. Each answer starts "sen|<page>",
# so the app can tell it from an overview (a helper without these pages answers every request with an overview).
rd() { v=; { read -r v; } 2>/dev/null < "$1" || v=; }          # first line of a file, or nothing
isnum() { case $1 in ''|-|*[!0-9-]*|?*-*) return 1;; esac; return 0; }
clean() { printf %s "$1" | tr -cd 'A-Za-z0-9 _.:-' | cut -c1-${2:-24}; }   # a name that is safe in a view line
tenths() {     # $1: a temperature as thermal zones give it (milli-degrees, but some drivers give whole degrees)
  isnum "$1" || return 1
  if [ "$1" -ge 1200 ] || [ "$1" -le -1200 ]; then t=$(($1 / 100))
  elif [ "$1" -ge 200 ]; then t=$1
  else t=$(($1 * 10)); fi
  [ "$t" -ge -200 ] && [ "$t" -le 1200 ] && [ "$t" -ne 0 ]
}

sens_now() {
  gotcpu= gotbat= nextra=0
  for z in $SYS/class/thermal/thermal_zone*; do
    [ -d "$z" ] || continue
    rd $z/temp; tenths "$v" || continue
    tt=$t; rd $z/type; ty=$v
    case $ty in
      *[Cc][Pp][Uu]*|*[Ss][Oo][Cc]*|*[Cc][Oo][Rr][Ee]*) [ -n "$gotcpu" ] && continue; gotcpu=1; lab=Processor;;
      *[Bb][Aa][Tt]*) [ -n "$gotbat" ] && continue; gotbat=1; lab=Battery;;
      *) nextra=$((nextra + 1)); [ $nextra -gt 4 ] && continue         # the page has room for a few
         lab=$(clean "$ty" 20); [ -n "$lab" ] || lab=Sensor;;
    esac
    echo "t|$lab|$tt"
  done
  for d in $SYS/class/power_supply/*; do
    [ -d "$d" ] || continue
    rd $d/type; [ "$v" = Battery ] || continue
    rd $d/temp                                       # tenths of a degree
    if [ -z "$gotbat" ] && isnum "$v" && [ "$v" -ge -200 ] && [ "$v" -le 1200 ] && [ "$v" -ne 0 ]; then echo "t|Battery|$v"; fi
    rd $d/voltage_now                                # micro-volts (some drivers: milli-volts)
    if isnum "$v"; then
      [ "$v" -ge 100000 ] && v=$((v / 1000))
      [ "$v" -ge 2500 ] && [ "$v" -le 5500 ] && echo "b|volt|$v"
    fi
    rd $d/current_now                                # micro-amps (some drivers: milli-amps); the sign is left out
    if isnum "$v"; then
      v=${v#-}; [ "$v" -ge 10000 ] && v=$((v / 1000))
      [ "$v" -le 3000 ] && echo "b|cur|$v"
    fi
    rd $d/charge_full; f=$v; rd $d/charge_full_design; g=$v
    if ! isnum "$f" || ! isnum "$g"; then rd $d/energy_full; f=$v; rd $d/energy_full_design; g=$v; fi
    if isnum "$f" && isnum "$g" && [ "$f" -gt 0 ] && [ "$g" -gt 0 ]; then
      v=$((f * 100 / g)); [ "$v" -ge 20 ] && [ "$v" -le 120 ] && echo "b|health|$v"
    fi
    rd $d/cycle_count
    isnum "$v" && [ "$v" -ge 0 ] && [ "$v" -le 9999 ] && echo "b|cycles|$v"
    break                                            # the first battery
  done
  return 0
}

sens_batt() {   # the last week from the history that is kept anyway: battery steps, sleeps, charging
  batt
  awk -v hist="$HIST" -v now="$(date +%s)" -v span="$WEEK" -v n=42 -v every="$EVERY" -v bl="${bl:--}" -v bc="${bc:-0}" '
    BEGIN {
      width = span / n; from = now - span; lastcharge = ""; pb = ""; slept = 0
      while ((getline line < hist) > 0) {
        split(line, f, " "); t = f[1]
        if (f[2] == "S") { if (lok) { sb = lb; ss = f[3]; spend = 1 } slept += f[3]; continue }
        b = f[4]; c = f[5]
        if (c == 1) lastcharge = t
        if (spend) { if (c == 0 && b != "-" && ss >= 1800 && sb - b >= 0) { sdrop += sb - b; ssec += ss } spend = 0 }
        lok = (c == 0 && b != "-"); lb = b
        # the drain over wall-clock time, sleep included: from one reading to the next when the time between them is
        # asleep (a sleep line) or a few minutes; a charge, a gap nobody watched or a rise of the level starts afresh
        if (c == 1 || b == "-") pb = ""
        else {
          if (pb != "" && pt >= from && t <= now && t - pt - slept <= 3 * every && b - pb <= 2) { if (pb > b) drop += pb - b; el += t - pt }
          pb = b; pt = t
        }
        slept = 0
        if (t <= from || t > now) continue
        i = int((t - from) / width); if (i >= n) i = n - 1
        if (b != "-") bt[i] = b
      }
      bars = "bat|"
      for (i = 0; i < n; i++) { v = (i in bt) ? bt[i] : "-"; bars = bars v " " }
      print bars
      since = bc == 1 ? 0 : (lastcharge == "" ? "-" : int((now - lastcharge) / 60))
      day = el >= 21600 ? int(drop * 86400 / el * 10 + 0.5) : "-"
      night = ssec >= 3600 ? int(sdrop * 8 * 3600 / ssec * 10 + 0.5) : "-"
      print "bx|" since "|" day "|" night
      print "bn|" bl "|" bc
    }'
}

sens_this() {   # which of the parts the board asks about this Kindle reports; "y" or "n", and a name where there is one
  tch= pwr= cov= lgt= mot= oth= nin=0
  for n in $SYS/class/input/input*/name $SYS/bus/iio/devices/iio:device*/name; do
    [ -f "$n" ] || continue
    rd $n; nm=$(clean "$v" 28); [ -n "$nm" ] || continue
    lc=$(printf %s "$nm" | tr 'A-Z' 'a-z')
    case $lc in
      *touch*|*zforce*|*cyttsp*|*ft5*|*elan*|*goodix*|*hynitron*|*himax*|*pixcir*|*atmel_mxt*) [ -n "$tch" ] || tch=$nm;;
      *power*|*pwrkey*|*pwr-key*) [ -n "$pwr" ] || pwr=$nm;;
      *hall*|*lid*|*cover*|*magnet*) [ -n "$cov" ] || cov=$nm;;
      *accel*|*gyro*|*lis3*|*bma*|*mpu*|*orient*|*kxtj*|*kx0*|*mma*|*lsm*|*icm*) [ -n "$mot" ] || mot=$nm;;
      *lux*|*ambient*|*light*sensor*|*isl29*|*tsl2*|*opt300*|*apds9*|*ltr5*|*veml*) [ -n "$lgt" ] || lgt=$nm;;
      *) nin=$((nin + 1)); [ $nin -le 3 ] && oth="${oth:+$oth, }$nm";;
    esac
  done
  gauge= ntemp=0
  for d in $SYS/class/power_supply/*; do
    [ -d "$d" ] || continue
    rd $d/type; [ "$v" = Battery ] && { gauge=${d##*/}; break; }
  done
  for z in $SYS/class/thermal/thermal_zone*; do
    [ -d "$z" ] || continue
    rd $z/temp; tenths "$v" && ntemp=$((ntemp + 1))
  done
  nodrv=0 who=
  for c in $SYS/bus/i2c/devices/*; do
    [ -e "$c" ] || continue
    b=${c##*/}; case $b in [0-9]*-[0-9a-fA-F]*) ;; *) continue;; esac
    [ -e "$c/driver" ] && continue
    nodrv=$((nodrv + 1)); [ $nodrv -le 3 ] && who="${who:+$who, }$b"
  done
  part() { if [ -n "$2" ]; then echo "d|$1|y|$(clean "$2" 28)"; else echo "d|$1|n|"; fi; }
  part "Touch screen" "$tch"
  part "Power button" "$pwr"
  part "Battery gauge" "$gauge"
  part "Cover magnet" "$cov"
  if [ $ntemp -gt 0 ]; then echo "d|Temperature sensors|y|$ntemp found"; else echo "d|Temperature sensors|n|"; fi
  part "Light sensor" "$lgt"
  part "Motion sensor" "$mot"
  if [ $nodrv -gt 0 ]; then echo "d|Chips without a driver|y|$who"; else echo "d|Chips without a driver|n|"; fi
  [ -n "$oth" ] && echo "d|Other inputs|y|$oth"
  return 0
}

# the Wi-Fi signal, as /proc/net/wireless gives it ("wlan0: status link level noise ...", level in dBm, some drivers
# count from 256). A line "w|dbm|-51" only when it is plausible; "w|t|seconds" changes with every turn, so the app
# sees a new reading even when the level stays the same. Reads only; nothing is scanned or changed.
sens_sig() {
  awk '$1 ~ /^[A-Za-z0-9]+:$/ && $1 != "lo:" { l = $4 + 0; if (l > 63) l -= 256; if (l <= -10 && l >= -100) { print "w|dbm|" l; exit } }' $P/net/wireless 2>/dev/null
  echo "w|t|$(date +%s)"
}
sens_view() {   # $1: now, batt, this or sig
  { echo "sen|$1"; "sens_$1"; } > $D/view.new
  mv $D/view.new $D/view
}

# ------------------------------------------------------------------ what the app draws
view() {     # $1: the request ("overview 24", "overview 7", "procs", "sens now", "sens batt", "sens this" or "sens sig")
  case $1 in
    "sens now") sens_view now; return;;
    "sens batt") sens_view batt; return;;
    "sens this") sens_view this; return;;
    "sens sig") sens_view sig; return;;
  esac
  batt
  now=$(date +%s)
  case $1 in *" 7") span=$WEEK n=42 ;; *) span=86400 n=48 ;; esac
  {
    awk -F'\t' -v batt="${bl:--}" -v chg="${bc:-0}" -v hist="$HIST" -v now="$now" -v span="$span" -v n="$n" -v every="$EVERY" '
      $1 == "cpu" { cpu = $2; have = 1 }
      $1 == "mem" { used = $2; total = $3 }
      END {
        width = span / n; from = now - span
        while ((getline line < hist) > 0) {
          k = split(line, f, " "); t = f[1]
          if (f[2] == "S") {                          # asleep from t for f[3] seconds: spread over the bars
            a = t > from ? t : from; e = t + f[3]; if (e > now) e = now
            for (; a < e; a += step) {
              i = int((a - from) / width); step = from + (i + 1) * width - a; if (a + step > e) step = e - a
              if (step <= 0) break
              zz[i] += step; asleep += step
            }
            last = 0; continue
          }
          # the drain: battery steps over time awake and not charging, the last 6 hours
          if (t > now - 21600 && f[5] == 0 && last && t - last <= 3 * every && f[4] != "-" && lb != "-") { drop += lb - f[4]; dt += t - last }
          last = f[5] == 0 ? t : 0; lb = f[4]
          if (t <= from || t > now) continue
          i = int((t - from) / width); if (i >= n) i = n - 1
          c[i] += f[2]; m[i]++; awake += every
          if (f[4] != "-") { bt[i] = f[4]; if (b0 == "") b0 = f[4]; b1 = f[4] }
        }
        drain = "-"
        if (dt >= 1800) drain = sprintf("%.1f", (drop > 0 ? drop : 0) * 3600 / dt)
        printf "now|%s|%d|%d|%s|%d|%s\n", have ? cpu : "-", total - used, total, batt, chg, drain
        cpus = "cpu|"; bats = "bat|"; max = 0
        for (i = 0; i < n; i++) {
          if (m[i]) { v = int(c[i] / m[i] / 10 + 0.5); if (v > max) max = v }
          else v = zz[i] > width / 2 ? "z" : "-"
          cpus = cpus v " "; bats = bats "" (i in bt ? bt[i] : "-") " "
        }
        printf "sum|%d|%d|%s|%s|%d\n%s\n%s\n", awake / 60, asleep / 60, b0 == "" ? "-" : b0, b1 == "" ? "-" : b1, max, cpus, bats
      }' $T/monitor.live
    awk -F'\t' '$1 == "p"' $T/monitor.live | sort -t '	' -k3,3nr -k4,4nr |
      awk -F'\t' '$3 >= 1 || $4 >= 3 { if (++k <= 30) { print "p|" $2 "|" $3 "|" $4; next } }
                  { c += $3; m += $4; rest++ } END { if (rest) print "p|" rest " more|" c "|" m }'
  } > $D/view.new
  mv $D/view.new $D/view
}

mkdir -p $D
rm -f $D/active                # left over when Palm OS was closed with Monitor open: nobody is looking now
rm -f $T/monitor.prev $T/monitor.prevlive
[ -f $NEW ] || : > $NEW
if [ ! -f $HIST ]; then cp "$KEEP" $HIST 2>/dev/null || : > $HIST; fi
trim
bye() { flush; [ -n "$SL" ] && kill $SL 2>/dev/null; exit 0; }
trap bye TERM INT

# The wait between two looks at PALM/Monitor/active. A timed read from a pipe nobody writes to costs next to
# nothing; a "sleep" program started every few seconds is most of what this helper would use.
SL= QUIET=
rm -f $T/monitor.fifo
if [ -z "$MONSLEEP" ] && mkfifo $T/monitor.fifo 2>/dev/null; then
  exec 3<>$T/monitor.fifo
  read -r a _ < $P/uptime; read -t 2 x <&3 2>/dev/null; read -r b _ < $P/uptime
  [ $((${b%.*} - ${a%.*})) -ge 1 ] && QUIET=1       # a shell without "read -t" returns at once
fi
pause() {
  if [ -n "$QUIET" ]; then read -t 3 x <&3
  else ${MONSLEEP:-sleep} 3 & SL=$!; wait $SL; fi
}

sampled=0 flushed=0 trimmed=0 before=0 shown=0 asked=
while :; do
  read -r up _ < $P/uptime; up=${up%.*}
  [ $flushed = 0 ] && flushed=$up && trimmed=$up
  # /proc/uptime counts on through suspend: a long step between two turns of this loop was a sleep
  if [ $before != 0 ] && [ $((up - before)) -gt ${MONGAP:-45} ]; then
    keep "$(($(date +%s) - (up - before))) S $((up - before))"
  fi
  before=$up
  if [ $sampled = 0 ] || [ $((up - sampled)) -ge $EVERY ]; then record; sampled=$up; fi
  want=; [ -f $D/active ] && read -r want < $D/active
  if [ -n "$want" ]; then
    # just opened: two readings a moment apart, so there is a CPU figure at once
    [ -n "$asked" ] || { measure $T/monitor.prevlive > /dev/null; ${MONSLEEP:-sleep} 1; shown=0; }
    every=20; case $want in "sens sig") every=3;; procs|sens*) every=10;; esac
    if [ "$want" != "$asked" ] || [ $((up - shown)) -ge $every ]; then
      case $want in "sens sig") ;; *) measure $T/monitor.prevlive > $T/monitor.live;; esac
      view "$want"
      shown=$up
    fi
  fi
  asked=$want
  [ $((up - flushed)) -ge 600 ] && { flush; flushed=$up; }
  [ $((up - trimmed)) -ge 86400 ] && { trim; trimmed=$up; }
  [ -n "$MONONCE" ] && break
  pause
done
flush
