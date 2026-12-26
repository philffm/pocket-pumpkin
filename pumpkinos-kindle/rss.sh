#!/bin/sh
# rss.sh: network side of News. Two modes:
#  - Your own reader server (FreshRSS, Miniflux, anything with the Fever API), when there is an account for it in the Accounts app
#    (accounts/rss.conf, mode 600; an older /mnt/us/rss.conf is taken over):
#      RSS_URL=https://freshrss.example.org/api/fever.php     (Miniflux: https://miniflux.example.org/fever/)
#      RSS_USER=you
#      RSS_PASS=the API password (FreshRSS: profile > API password; Miniflux: settings > integrations > Fever)
#  - Otherwise plain feeds: the RSS and Atom addresses in PALM/News/feeds.txt (one a line; News adds and removes
#    them; a few to start with). Read and starred items are remembered here, in read.txt and saved.txt.
# The News app drops PALM/News/request, one command a line:
#   refresh               fetch: the feeds, up to 50 unread and 25 starred items
#   read|unread|saved|unsaved <item id>
# Both modes write the same files: feeds.json, unread.json, saved.json (Fever's JSON), status ("ok HH:MM" or
# "error ..."), then touch done.
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/News
. ./syncconf.sh
CONF=
# the reader server is an account of the Accounts app (use "news"); the older /mnt/us/rss.conf is taken over
resolve() {
  acc_migrate; CONF=$(acc_find news) || { acc_take news "${ACC_LEGACY_DIR:-/mnt/us}/rss.conf" rss News; CONF=$(acc_find news) || CONF=; }
}
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./rss.log; }

fever() {  # fever QUERY [extra form fields]: POSTs the api key, prints the JSON answer
  q=$1; shift
  curl -fsS -m 60 -k -X POST "$RSS_URL?api&$q" --data-urlencode "api_key=$KEY" "$@" 2>>./rss.log
}

offline() {   # nothing answered: what was saved stays, and the status says from when
  echo "offline $(cat "$D/ok.at" 2>/dev/null)" > "$D/status"
}

ids() {  # the "...ids" string of an answer: "3,7,12"
  sed -n 's/.*_ids":"\([0-9,]*\)".*/\1/p'
}

refresh() {
  fever feeds > "$D/feeds.tmp" || { rm -f "$D/feeds.tmp"; offline; return; }
  grep -q '"auth":1' "$D/feeds.tmp" || {
    echo "error: the server didn't accept the user or API password" > "$D/status"; rm -f "$D/feeds.tmp"; return; }
  mv "$D/feeds.tmp" "$D/feeds.json"
  un=$(fever unread_item_ids | ids | tr ',' '\n' | sort -n | tail -50 | tr '\n' ',' | sed 's/,$//')
  sv=$(fever saved_item_ids | ids | tr ',' '\n' | sort -n | tail -25 | tr '\n' ',' | sed 's/,$//')
  if [ -n "$un" ]; then fever "items&with_ids=$un" > "$D/unread.tmp" && mv "$D/unread.tmp" "$D/unread.json"; else echo '{"items":[]}' > "$D/unread.json"; fi
  if [ -n "$sv" ]; then fever "items&with_ids=$sv" > "$D/saved.tmp" && mv "$D/saved.tmp" "$D/saved.json"; else echo '{"items":[]}' > "$D/saved.json"; fi
  date +%H:%M > "$D/ok.at"; echo "ok $(date +%H:%M)" > "$D/status"
}


# ---- plain feeds (no server) ----
DEFAULT_FEEDS='https://feeds.bbci.co.uk/news/world/rss.xml
https://www.theguardian.com/world/rss
https://feeds.npr.org/1001/rss.xml
https://www.tagesschau.de/xml/rss2/
https://philwornath.com/api/rss/en.rss'

# Short names, typed in News > Add a feed (News puts https:// in front): hn, lobsters, r/<subreddit>, and "hn/best" etc.
expand() {
  case $1 in
    https://hn|http://hn) echo https://news.ycombinator.com/rss;;
    https://hn/best|http://hn/best) echo https://hnrss.org/best;;
    https://hn/newest|http://hn/newest) echo https://hnrss.org/newest;;
    https://lobsters|http://lobsters) echo https://lobste.rs/rss;;
    https://r/[A-Za-z0-9_]*|http://r/[A-Za-z0-9_]*) echo "https://www.reddit.com/r/${1#*://r/}.rss";;
    *) echo "$1";;
  esac
}
UA='Mozilla/5.0 (X11; Linux armv7l) PalmOS-Kindle-News'   # reddit turns plain curl away
get() { curl -fsSL --proto =http,https --proto-redir =http,https -m 60 -A "$UA" --url "$1" 2>/dev/null || curl -fsSL -k --proto =http,https --proto-redir =http,https -m 60 -A "$UA" --url "$1" 2>>./rss.log; }

# one feed (RSS 2.0 or Atom) on stdin -> "id<TAB>time<TAB>title<TAB>html" lines, then a "#title<TAB>feed title" line
parse_feed() {
  LC_ALL=C awk -v RS='\001' '
  function ord_init(  i) { for (i = 1; i < 256; i++) ORD[sprintf("%c", i)] = i }
  function hash(s,  h, i) { h = 7; for (i = 1; i <= length(s); i++) h = (h * 31 + ORD[substr(s, i, 1)]) % 2147483000; return h + 1 }
  function tag(s, name,  a, b, c, t) {   # the text of <name ...>text</name>, CDATA unwrapped
    a = index(s, "<" name); if (!a) return ""
    t = substr(s, a); b = index(t, ">"); if (!b) return ""
    if (substr(t, b - 1, 1) == "/") return ""
    t = substr(t, b + 1); c = index(t, "</" name); if (!c) return ""
    t = substr(t, 1, c - 1)
    gsub(/<!\[CDATA\[/, "", t); gsub(/\]\]>/, "", t)
    return t
  }
  function attr(s, name, at,  a, t, b) {   # an attribute of the first <name ...>
    a = index(s, "<" name); if (!a) return ""
    t = substr(s, a); t = substr(t, 1, index(t, ">"))
    b = index(t, at "=\""); if (!b) return ""
    t = substr(t, b + length(at) + 2); return substr(t, 1, index(t, "\"") - 1)
  }
  function unxml(t) { gsub(/&lt;/, "<", t); gsub(/&gt;/, ">", t); gsub(/&quot;/, "\"", t); gsub(/&apos;/, "\047", t); gsub(/&#39;/, "\047", t); gsub(/&amp;/, "\\&", t); return t }
  function days(y, m, d,  era, yoe, doy) {   # days since 1970-01-01 (days_from_civil)
    if (m <= 2) y--
    era = int(y / 400); yoe = y - era * 400
    doy = int((153 * (m > 2 ? m - 3 : m + 9) + 2) / 5) + d - 1
    return era * 146097 + yoe * 365 + int(yoe / 4) - int(yoe / 100) + doy - 719468
  }
  function when(t,  p, q, mon, y, m, d, hh, mm, ss, off, sg) {
    mon = "JanFebMarAprMayJunJulAugSepOctNovDec"
    if (t ~ /^[0-9][0-9][0-9][0-9]-/) {   # Atom: 2026-12-12T10:00:00+01:00 or Z
      y = substr(t, 1, 4); m = substr(t, 6, 2); d = substr(t, 9, 2); hh = substr(t, 12, 2); mm = substr(t, 15, 2); ss = substr(t, 18, 2)
      off = 0; p = substr(t, 20); sub(/^\.[0-9]+/, "", p)
      if (p ~ /^[+-][0-9][0-9]:?[0-9][0-9]/) { sg = substr(p, 1, 1) == "-" ? -1 : 1; gsub(/:/, "", p); off = sg * (substr(p, 2, 2) * 3600 + substr(p, 4, 2) * 60) }
    } else {   # RSS: Sat, 12 Dec 2026 10:00:00 +0100 (or GMT)
      sub(/^[A-Za-z]+, */, "", t); split(t, q, /[ :]+/)
      d = q[1]; m = (index(mon, substr(q[2], 1, 3)) + 2) / 3; y = q[3]; hh = q[4]; mm = q[5]; ss = q[6]
      off = 0; if (q[7] ~ /^[+-][0-9][0-9][0-9][0-9]$/) { sg = substr(q[7], 1, 1) == "-" ? -1 : 1; off = sg * (substr(q[7], 2, 2) * 3600 + substr(q[7], 4, 2) * 60) }
    }
    if (y < 1971) return 0
    return days(y + 0, m + 0, d + 0) * 86400 + hh * 3600 + mm * 60 + ss - off
  }
  BEGIN { ord_init() }
  {
    s = $0; n = 0
    ft = unxml(tag(s, "title")); gsub(/[\t\n\r]+/, " ", ft)
    while (n < 20) {
      a = index(s, "<item"); b = index(s, "<entry")
      if (!a && !b) break
      if (!a || (b && b < a)) { st = b; en = "</entry>" } else { st = a; en = "</item>" }
      s = substr(s, st); e = index(s, en); if (!e) break
      it = substr(s, 1, e - 1); s = substr(s, e + length(en))
      ti = unxml(tag(it, "title")); li = tag(it, "link"); if (li == "") li = attr(it, "link", "href")
      if (li == "") li = tag(it, "guid")
      h = tag(it, "content:encoded"); if (h == "") h = tag(it, "content"); if (h == "") h = tag(it, "description"); if (h == "") h = tag(it, "summary")
      h = unxml(h)
      d = tag(it, "pubDate"); if (d == "") d = tag(it, "updated"); if (d == "") d = tag(it, "published"); if (d == "") d = tag(it, "dc:date")
      gsub(/[\t\n\r]+/, " ", ti); gsub(/[\t\n\r]+/, " ", h)
      en = ""   # a podcast episode: the audio file the item carries (an enclosure, or an Atom link rel="enclosure")
      if (index(it, "<enclosure") || index(it, "rel=\"enclosure\"")) {
        en = attr(it, "enclosure", "url"); if (en == "") en = attr(it, "link", "href")
        ty = attr(it, "enclosure", "type")
        if (en !~ /^https?:/ || (ty != "" && ty !~ /^audio/ && en !~ /\.(mp3|m4a|aac|ogg|opus)(\?|$)/)) en = ""
        gsub(/&amp;/, "\\&", en)
      }
      if (en == "") en = "-"
      if (li != "" || ti != "") { print hash(li ti) "\t" when(d) "\t" ti "\t" en "\t" h; n++ }
    }
    print "#title\t" ft
  }'
}

json_str() {  # stdin text -> JSON string body (no quotes)
  LC_ALL=C awk -v RS='\001' '{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); gsub(/\t/, " "); gsub(/\r/, ""); gsub(/\n/, "\\n"); printf "%s", $0 }'
}

refresh_manual() {
  [ -s "$D/feeds.txt" ] || echo "$DEFAULT_FEEDS" > "$D/feeds.txt"
  sed -i 's#philwornath.com/api/rss/de.xml#philwornath.com/api/rss/en.rss#' "$D/feeds.txt" 2>/dev/null   # 0.25 started with the German one
  touch "$D/read.txt" "$D/saved.txt"
  : > "$D/all.tsv"; : > "$D/fnames.tsv"; fj='{"api_version":3,"auth":1,"feeds":['; fid=0; sep=''; fails=0
  while read -r url; do
    case $url in http*) ;; *) continue;; esac
    fid=$((fid + 1))
    if get "$(expand "$url")" > "$D/feed.tmp" && [ -s "$D/feed.tmp" ]; then
      parse_feed < "$D/feed.tmp" > "$D/feed.tsv"
      name=$(grep '^#title' "$D/feed.tsv" | cut -f2 | head -1)
      [ -n "$name" ] || name=$(echo "$url" | sed 's#https*://##; s#/.*##')
      grep -v '^#title' "$D/feed.tsv" | awk -v f="$fid" '{ print f "\t" $0 }' >> "$D/all.tsv"
    else
      fails=$((fails + 1)); name=$(echo "$url" | sed 's#https*://##; s#/.*##'); log "feed failed: $url"
    fi
    printf '%s\t%s\n' "$fid" "$name" >> "$D/fnames.tsv"
    fj="$fj$sep{\"id\":$fid,\"title\":\"$(printf '%s' "$name" | json_str)\",\"url\":\"$(printf '%s' "$url" | json_str)\"}"; sep=','
  done < "$D/feeds.txt"
  if [ "$fails" -gt 0 ] && [ "$fid" -eq "$fails" ]; then rm -f "$D/feed.tmp" "$D/feed.tsv" "$D/all.tsv"; offline; return; fi
  echo "$fj]}" > "$D/feeds.json"
  # newest first, at most 60; unread.json holds them all with their read and saved marks
  sort -t "$(printf '\t')" -k3,3nr "$D/all.tsv" | head -60 > "$D/top.tsv"
  { printf '{"api_version":3,"auth":1,"items":['; sep=''
    : > "$D/audio.tsv"
    while IFS="$(printf '\t')" read -r feed id t title enc html; do
      r=0; grep -qx "$id" "$D/read.txt" && r=1; sv=0; grep -qx "$id" "$D/saved.txt" && sv=1
      au=0; [ "$enc" != "-" ] && [ -n "$enc" ] && { au=1; printf '%s\t%s\t%s\t%s\n' "$id" "$enc" "$feed" "$title" >> "$D/audio.tsv"; }
      printf '%s{"id":%s,"feed_id":%s,"title":"%s","html":"%s","created_on_time":%s,"is_read":%s,"is_saved":%s,"has_audio":%s}' \
        "$sep" "$id" "$feed" "$(printf '%s' "$title" | json_str)" "$(printf '%s' "$html" | json_str)" "${t:-0}" "$r" "$sv" "$au"
      sep=','
    done < "$D/top.tsv"
    printf ']}'; } > "$D/unread.json"
  echo '{"items":[]}' > "$D/saved.json"
  rm -f "$D/feed.tmp" "$D/feed.tsv" "$D/all.tsv" "$D/top.tsv"
  tail -500 "$D/read.txt" > "$D/read.tmp" && mv "$D/read.tmp" "$D/read.txt"   # keep it small
  date +%H:%M > "$D/ok.at"; echo "ok $(date +%H:%M)" > "$D/status"
}

# audio <id>: the episode of a podcast item, saved where Listen finds it: Library > Offline > Podcasts > <feed>.
# It runs in the background (an episode can be 50 MB); audio.status says "<id> loading", "<id> saved" or "<id> error".
MUSIC=${AUDIO_MUSIC:-/mnt/us/palm/Music}
safe() { printf '%s' "$1" | LC_ALL=C tr -c 'A-Za-z0-9 ._-' '_' | sed 's/^[ .]*//; s/[ .]*$//' | cut -c1-70; }
fetch_audio() {
  id=$1
  line=$(awk -F'\t' -v i="$id" '$1 == i { print; exit }' "$D/audio.tsv" 2>/dev/null)
  [ -n "$line" ] || { echo "$id error" > "$D/audio.status"; return; }
  url=$(printf '%s' "$line" | cut -f2); fid=$(printf '%s' "$line" | cut -f3); title=$(printf '%s' "$line" | cut -f4)
  fname=$(awk -F'\t' -v f="$fid" '$1 == f { print $2; exit }' "$D/fnames.tsv" 2>/dev/null)
  dir="$MUSIC/Podcasts/$(safe "${fname:-Podcast}")"; [ -n "$(safe "${fname:-Podcast}")" ] || dir="$MUSIC/Podcasts/Podcast"
  ext=$(printf '%s' "$url" | sed 's/[?#].*//; s/.*\.//'); case $ext in mp3|m4a|aac|ogg|opus) ;; *) ext=mp3;; esac
  out="$dir/$(safe "$title").$ext"; [ -n "$(safe "$title")" ] || out="$dir/episode-$id.$ext"
  [ -s "$out" ] && { echo "$id saved" > "$D/audio.status"; return; }
  mkdir -p "$dir"; echo "$id loading" > "$D/audio.status"
  if curl -fsSL --proto =http,https --proto-redir =http,https -m 3600 -C - -A "$UA" -o "$out.part" --url "$url" 2>>./rss.log && [ -s "$out.part" ]; then mv "$out.part" "$out"; echo "$id saved" > "$D/audio.status"
  else rm -f "$out.part"; echo "$id error" > "$D/audio.status"; log "audio failed: $url"; fi
}
mark_manual() {  # read|unread|saved|unsaved <id>
  case $1 in
    read) grep -qx "$2" "$D/read.txt" 2>/dev/null || echo "$2" >> "$D/read.txt";;
    unread) grep -vx "$2" "$D/read.txt" > "$D/r.tmp"; mv "$D/r.tmp" "$D/read.txt";;
    saved) grep -qx "$2" "$D/saved.txt" 2>/dev/null || echo "$2" >> "$D/saved.txt";;
    unsaved) grep -vx "$2" "$D/saved.txt" > "$D/r.tmp"; mv "$D/r.tmp" "$D/saved.txt";;
  esac
}

mkdir -p "$D"
log "rss started"
while :; do
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    resolve
    if [ -n "$CONF" ] && [ -f "$CONF" ]; then
      . "$CONF"; KEY=$(printf '%s:%s' "$RSS_USER" "$RSS_PASS" | md5sum | cut -d' ' -f1)
      while read -r verb id; do
        case $verb in
          refresh) refresh;;
          read|unread|saved|unsaved)
            case $id in *[!0-9]*|'') continue;; esac
            fever "" -d mark=item -d "as=$verb" -d "id=$id" >/dev/null || log "mark $verb $id failed";;
        esac
      done < "$D/request.run"
    else
      while read -r verb id; do
        case $verb in
          refresh) refresh_manual;;
          read|unread|saved|unsaved) case $id in *[!0-9]*|'') continue;; esac; mark_manual "$verb" "$id";;
          audio) case $id in *[!0-9]*|'') continue;; esac; [ -e "$D/audio.lock" ] || { touch "$D/audio.lock"; ( fetch_audio "$id"; rm -f "$D/audio.lock" ) & };;
        esac
      done < "$D/request.run"
    fi
    rm -f "$D/request.run"
    touch "$D/done"
  fi
  pause 2
done
