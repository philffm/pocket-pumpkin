#!/bin/sh
# rss.sh: network side of News (FreshRSS, Miniflux and other servers with the Fever API). Started by run.sh;
# does nothing until /mnt/us/rss.conf exists (outside the pumpkin folder, mode 600):
#   RSS_URL=https://freshrss.example.org/api/fever.php     (Miniflux: https://miniflux.example.org/fever/)
#   RSS_USER=you
#   RSS_PASS=the API password (FreshRSS: profile > API password; Miniflux: settings > integrations > Fever)
# The News app drops PALM/News/request, one command a line:
#   refresh               fetch the feeds, up to 50 unread and 25 starred items
#   read|unread|saved|unsaved <item id>
# Then writes feeds.json, unread.json, saved.json and status ("ok HH:MM" or "error ..."), and touches done.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/News
CONF=/mnt/us/rss.conf
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./rss.log; }

fever() {  # fever QUERY [extra form fields]: POSTs the api key, prints the JSON answer
  q=$1; shift
  curl -fsS -m 60 -k -X POST "$RSS_URL?api&$q" --data-urlencode "api_key=$KEY" "$@" 2>>./rss.log
}

ids() {  # the "...ids" string of an answer: "3,7,12"
  sed -n 's/.*_ids":"\([0-9,]*\)".*/\1/p'
}

refresh() {
  fever feeds > "$D/feeds.tmp" && grep -q '"auth":1' "$D/feeds.tmp" || {
    echo "error: the server didn't accept the user or API password" > "$D/status"; rm -f "$D/feeds.tmp"; return; }
  mv "$D/feeds.tmp" "$D/feeds.json"
  un=$(fever unread_item_ids | ids | tr ',' '\n' | sort -n | tail -50 | tr '\n' ',' | sed 's/,$//')
  sv=$(fever saved_item_ids | ids | tr ',' '\n' | sort -n | tail -25 | tr '\n' ',' | sed 's/,$//')
  if [ -n "$un" ]; then fever "items&with_ids=$un" > "$D/unread.tmp" && mv "$D/unread.tmp" "$D/unread.json"; else echo '{"items":[]}' > "$D/unread.json"; fi
  if [ -n "$sv" ]; then fever "items&with_ids=$sv" > "$D/saved.tmp" && mv "$D/saved.tmp" "$D/saved.json"; else echo '{"items":[]}' > "$D/saved.json"; fi
  echo "ok $(date +%H:%M)" > "$D/status"
}

mkdir -p "$D"
log "rss started"
while :; do
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    if [ -f "$CONF" ]; then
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
      echo "setup" > "$D/status"
    fi
    rm -f "$D/request.run"
    touch "$D/done"
  fi
  sleep 2
done
