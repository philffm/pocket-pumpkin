#!/bin/sh
# monitor.sh: once a minute, writes down how busy the Kindle is (CPU, memory, battery, the Palm app in front, the
# largest consumer) and, while the Monitor app is open, lays out what it draws. Started by run.sh.
#   PALM/Monitor/active   written by the app: "overview 24", "overview 7" or "procs"; gone when it closes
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
WEEK=604800

# one reading of the processes against the one before ($1): "cpu <percent*10>" (not on the first),
# "mem <used> <total>" in MB and "p <name> <percent*10> <MB>" for each group, tab separated
measure() {
  cat $P/[0-9]*/stat 2>/dev/null | awk -v prev="$1" -v parent="$PARENT" '
    BEGIN {
      FS = " "
      split("ncsync.sh=Nextcloud sync,weather.sh=Weather,shelf.sh=Shelf,ha.sh=Home Control,rss.sh=News,mpd.sh=Music server," \
            "mastodon.sh=Mastodon,departures.sh=Departures,wiki.sh=Wiki,highlights.sh=Highlights,wifi.sh=Wi-Fi,ride.sh=Ride," \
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

# ------------------------------------------------------------------ what the app draws
view() {     # $1: the request ("overview 24", "overview 7" or "procs")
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
    every=20; [ "$want" = procs ] && every=10
    if [ "$want" != "$asked" ] || [ $((up - shown)) -ge $every ]; then
      measure $T/monitor.prevlive > $T/monitor.live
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
