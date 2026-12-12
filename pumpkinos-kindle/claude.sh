#!/bin/sh
# claude.sh: network side of the Claude app. Started by run.sh. Talks to the Claude bridge on your computer
# (bridge/ in this repository), over Tailscale or the home network. The address and token live in
# /mnt/us/claude.conf (CLAUDE_URL, CLAUDE_TOKEN; mode 600).
# The app writes lines to PALM/Claude/request:
#   setup <address> <token>   e.g. "setup 100.101.102.103:8765 Xy..."; checks it and saves claude.conf
#   say                       send PALM/Claude/say.txt (Windows-1252) to the chat
#   new                       start a new chat
#   away 0|1                  at the desk / away: away, permission requests wait for the Kindle
# and answers in PALM/Claude/answers/<id> ("allow" or "deny"). It keeps PALM/Claude/feed.txt current (the
# bridge's feed, docs/CLAUDE-APP.md, plus "m|you|..." / "m|claude|..." chat lines) and PALM/Claude/status:
# "ok", "setup", "busy ..." or "error ...". While the app is open (PALM/Claude/active) the feed is held open
# (long poll: changes show at once); otherwise it is fetched once a minute.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Claude
CONF=${CLAUDE_CONF:-/mnt/us/claude.conf}
mkdir -p "$D/answers"
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./claude.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
load() { CLAUDE_URL=; CLAUDE_TOKEN=; CLAUDE_KNOWN=; [ -f "$CONF" ] && . "$CONF"; }
latin() {  # UTF-8 -> Windows-1252 for the letters Palm fonts have
  LC_ALL=C awk 'BEGIN { split("8364 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 381 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 382 376", u, " ")
      split("128 130 131 132 133 134 135 136 137 138 139 140 142 145 146 147 148 149 150 151 152 153 154 155 156 158 159", c, " ")
      for (i in u) cp[u[i] + 0] = c[i] + 0
      for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
    { o = ""; n = length($0)
      for (i = 1; i <= n; i++) { b = ord[substr($0, i, 1)]
        if (b < 128) { o = o substr($0, i, 1); continue }
        if (b >= 224 && i + 2 <= n) { v = (b - 224) * 4096 + (ord[substr($0, i + 1, 1)] - 128) * 64 + ord[substr($0, i + 2, 1)] - 128; i += 2 }
        else if (b >= 192 && i + 1 <= n) { v = (b - 192) * 64 + ord[substr($0, i + 1, 1)] - 128; i++ }
        else { i += 3; continue }   # 4 bytes (emoji): left out
        if (v >= 160 && v < 256) o = o sprintf("%c", v); else if (v in cp) o = o sprintf("%c", cp[v]); else o = o "?" }
      print o }'
}
utf8() {  # Windows-1252 -> UTF-8 (the letters Palm fonts type)
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i
    split("8364 129 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 141 381 143 144 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 157 382 376", w, " ") }
    function enc(u) { if (u < 128) return sprintf("%c", u); if (u < 2048) return sprintf("%c%c", 192 + int(u / 64), 128 + u % 64)
      return sprintf("%c%c%c", 224 + int(u / 4096), 128 + int(u / 64) % 64, 128 + u % 64) }
    { o = ""; for (i = 1; i <= length($0); i++) { c = ord[substr($0, i, 1)]; o = o enc(c >= 128 && c < 160 ? w[c - 127] + 0 : c) } print o }'
}
post() {  # post PATH [curl args]: the HTTP code
  p=$1; shift
  curl -sS -m 20 -o /dev/null -w '%{http_code}' -H "X-Token: $CLAUDE_TOKEN" "$CLAUDE_URL$p" "$@" 2>>./claude.log
}

poller() {  # in the background: keeps feed.txt current
  v=0
  while :; do
    load
    if [ -z "$CLAUDE_URL" ]; then sleep 5; continue; fi
    if [ -f "$D/active" ]; then w=25; else w=0; fi
    code=$(curl -sS -m $((w + 15)) -o "$D/.feed" -w '%{http_code}' -H "X-Token: $CLAUDE_TOKEN" "$CLAUDE_URL/feed?v=$v&wait=$w" 2>>./claude.log)
    case $code in
      200) nv=$(sed -n '1s/^v|//p' "$D/.feed")
           if [ "$nv" != "$v" ] || [ ! -s "$D/feed.txt" ]; then latin < "$D/.feed" > "$D/feed.tmp" && mv "$D/feed.tmp" "$D/feed.txt"; fi
           v=${nv:-0}; [ "$(cat "$D/status" 2>/dev/null)" = ok ] || status ok;;
      403) status "error: the bridge refused the token"; sleep 30;;
      *) status "error: can't reach the bridge at $CLAUDE_URL"; sleep 20;;
    esac
    if [ ! -f "$D/active" ]; then n=0; while [ $n -lt 60 ] && [ ! -f "$D/active" ]; do sleep 1; n=$((n + 1)); done; fi
  done
}

setup() {
  u=$(printf %s "$1" | tr -cd 'A-Za-z0-9.:/_-' | sed 's#/*$##'); case $u in http://*|https://*) ;; *) u="http://$u";; esac
  case $u in https://*|*:[0-9]*) ;; *) u="$u:8765";; esac   # https (e.g. Tailscale Funnel) keeps port 443
  t=$(printf %s "$2" | tr -cd 'A-Za-z0-9_-')
  load
  if [ ${#t} -lt 10 ]; then   # "-" typed as the token: the saved one, but only for an address it has worked with before
    case " $CLAUDE_KNOWN $CLAUDE_URL " in
      *" $u "*) t=$CLAUDE_TOKEN;;
      *) status "error: new address, type the token too"; return;;
    esac
  fi
  known="$CLAUDE_KNOWN $CLAUDE_URL"; [ "$t" = "$CLAUDE_TOKEN" ] || known=
  case " $known " in *" $u "*) ;; *) known="$known $u";; esac
  known=$(printf '%s\n' $known | awk '!seen[$0]++' | tr '\n' ' ')
  status "busy checking $u"
  code=$(curl -sS -m 15 -o /dev/null -w '%{http_code}' -H "X-Token: $t" "$u/feed?v=0&wait=0" 2>>./claude.log)
  case $code in
    200) umask 077; { echo "CLAUDE_URL='$u'"; echo "CLAUDE_TOKEN='$t'"; echo "CLAUDE_KNOWN='${known% }'"; } > "$CONF.tmp" && mv "$CONF.tmp" "$CONF"; chmod 600 "$CONF"
         log "connected to $u"; status ok;;
    403) status "error: the bridge refused the token";;
    *) status "error: no bridge at $u (is it running? same network or Tailscale?)";;
  esac
}

load
[ -n "$CLAUDE_URL" ] || status setup
poller &
PPID_=$!
trap 'kill $PPID_ 2>/dev/null; exit 0' TERM INT
while :; do
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a b; do
      load
      case $verb in
        setup) setup "$a" "$b";;
        say) if [ -s "$D/say.txt" ]; then utf8 < "$D/say.txt" > "$D/.say"
               c=$(post /say --data-binary @"$D/.say"); [ "$c" = 200 ] || status "error: couldn't send ($c)"; rm -f "$D/say.txt" "$D/.say"; fi;;
        new) post /new -d x >/dev/null;;
        away) case $a in 0|1) [ "$(post /away -d "$a")" = 409 ] && status "error: Away can only be switched on in your own network";; esac;;
      esac
    done < "$D/request.run"
    rm -f "$D/request.run"
  fi
  for f in "$D"/answers/*; do   # Allow / Deny: sent once, then marked
    [ -f "$f" ] || continue
    case $f in *.sent) continue;; esac
    [ -f "$f.sent" ] && continue
    load; [ -n "$CLAUDE_URL" ] || break
    id=${f##*/}; ans=$(tr -cd 'a-z' < "$f")
    c=$(post /answer -d "$id $ans"); log "answer $id $ans: $c"
    case $c in 200|404) : > "$f.sent";;
      409) : > "$f.sent"; status "error: Allow works only in your own network, not from outside";; esac
  done
  find "$D/answers" -type f -mtime +1 -exec rm -f {} \; 2>/dev/null
  sleep 1
done
