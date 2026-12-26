#!/bin/sh
# Wiki: fetches Wikipedia and Wikivoyage for the Wiki app (PALM/Wiki). Every article read is kept, so it can be
# read again without a network; the oldest go when there are more than 40 (articles of a pack do not count and stay).
# Requests, one a line:
#   find<TAB>site<TAB>lang<TAB>words      -> found
#   get<TAB>site<TAB>lang<TAB>title       -> art/<n>.txt, listed in "list", its number in "latest"
#   remove<TAB>n
#   related<TAB>n                          -> related, "related" in status: the kept articles that share a category with
#                                            article n or link to it or from it (art/<n>.meta holds an article's
#                                            categories and links, fetched with it)
#   pack<TAB>NAME<TAB>en|de|both           -> keeps the Wikipedia articles listed in NAME-en.txt / NAME-de.txt (next to
#                                            this script; NAME: survival) one a turn, as "get" keeps them, over Wi-Fi
#                                            only. Kept ones are skipped (never fetched again), so starting again goes
#                                            on where it stopped. State in packstatus (not status: the Wiki app's own
#                                            requests are served between two articles):
#                                              busy pack N/M, done pack M NEW HAD FAILED, stopped pack N/M NEW HAD FAILED,
#                                              error: why
#                                            packfail: "lang<TAB>title<TAB>why" of the titles that did not come;
#                                            pack: "n<TAB>lang<TAB>title asked for" of the kept articles of the pack
#                                            (they do not count against the 40 and stay until removed by hand);
#                                            packinfo: "NAME lang count" of the lists there are.
#   pack<TAB>stop                          -> the pack stops after the article it is fetching
#   load<TAB>n                             -> art/<n>.txt is there (decrypted into RAM if it was out), its number in
#                                            "latest", status "ok" (or "error: ..."): the Wiki app asks so for a kept
#                                            article it cannot find
# With encryption on (pumpkin/vault.enc) and a Wiki app that asks with "load" (it writes PALM/Wiki/ondemand), the texts of
# the kept articles (art/<n>.txt) do not stay in the RAM copy: each is encrypted into pumpkin/private/wiki/<n>.a on the
# drive (padded to 4 KiB, a random key of its own in PALM/Wiki/.key, so a new passphrase changes nothing), and only the
# last WIKI_CACHE (4) opened stay decrypted in RAM ("load" brings one back). list, pack, sizes (n<TAB>bytes of the text,
# for Offgrid's Library) and art/<n>.meta stay in the RAM copy (small; Knowledge and "related" read them). See
# docs/ENCRYPTION.md. "sh wiki.sh restore VFS" (vault.sh, turning encryption off) decrypts them all back into VFS.
# Tests: WIKI_PALM (the PALM folder), WIKI_API (a stand-in for https://LANG.SITE.org/w/api.php: WIKI_API/LANG.SITE/api.php),
#        WIKI_WIFI (1, 0, or @FILE: as FILE says), WIKI_ONCE=1 (one turn), WIKI_LOG, WIKI_PACKS (where the lists are),
#        WIKI_PACKPAUSE (seconds between two articles of a pack, default 1, plus the turn's 1);
#        encrypted: WIKI_VAULT (vault.enc), WIKI_STORE (pumpkin/private/wiki), WIKI_VB (bin/vault), WIKI_SEALED (the
#        vault's "sealed" mark), WIKI_NOWAIT=1 (do not wait for the key to be saved), WIKI_CACHE.
export LC_ALL=C   # titles are bytes (Windows-1252 or UTF-8), compared as bytes
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
P=$(cd "$(dirname "$0")" && pwd); cd "$P" || exit 1
WH=$(dirname "$(readlink -f ./wiki.sh 2>/dev/null || echo "$P/wiki.sh")")   # pumpkin/ on the drive (from the RAM copy too)
D=${WIKI_PALM:-./vfs/app_card/PALM}/Wiki
T=${TMPDIR:-/tmp}/wiki.$$
LOG=${WIKI_LOG:-./wiki.log}
PK=${WIKI_PACKS:-.}
TAB=$(printf '\t')
status() { echo "$*" > "$D/status"; }
pstatus() { echo "$*" > "$D/.packstatus" && mv "$D/.packstatus" "$D/packstatus"; }
api() {  # api OUTFILE SITE LANG name=value...
  o=$1
  if [ -n "$WIKI_API" ]; then u=$WIKI_API/$3.$2/api.php; else u=https://$3.$2.org/w/api.php; fi
  shift 3
  gn=$#; while [ $gn -gt 0 ]; do set -- "$@" --data-urlencode "$1"; shift; gn=$((gn - 1)); done
  curl -fsS -G -m 40 --compressed -A "palmos-wiki/0.1 (+https://github.com/philffm/pocket-pumpkin)" --data format=json --data action=${ACT:-query} "$@" -o "$o" "$u" 2>>"$LOG"
}
wifi() {   # as maps.sh: the pack comes only over Wi-Fi
  case ${WIKI_WIFI:-} in 1) return 0;; 0) return 1;; @*) [ "$(cat "${WIKI_WIFI#@}" 2>/dev/null)" = 1 ]; return;; esac
  s=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)
  [ -n "$s" ] && { [ "$s" = CONNECTED ]; return; }
  [ "$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/operstate 2>/dev/null)" = up ] && ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | grep -q 'inet addr'
}
utf8() { if [ "$WIKI_UTF8" = 1 ]; then printf '%s' "$1"; else printf '%s' "$1" | lua ./wiki.lua utf8; fi; }   # without the Unicode plug-in what Palm types is Windows-1252
latin() { if [ "$WIKI_UTF8" = 1 ]; then printf '%s' "$1"; else printf '%s' "$1" | lua ./wiki.lua latin; fi; }   # UTF-8 (a pack's list) -> as the list is kept
setmode() {  # the app writes PALM/Wiki/utf8 when it shows UTF-8; kept texts follow a change of the mode
  m=0; [ -f "$D/utf8" ] && m=1
  old=$(cat "$D/.mode" 2>/dev/null); old=${old:-0}
  if [ "$old" != "$m" ]; then
    if [ $m = 1 ]; then c=utf8; else c=latin; fi
    wk_restore || log "wiki store: a kept text could not be decrypted for the change of the mode"   # the texts on the drive too
    for f in "$D"/list "$D"/found "$D"/related "$D"/pack "$D"/packfail "$D"/art/*.txt "$D"/art/*.meta; do
      [ -f "$f" ] && lua ./wiki.lua $c < "$f" > "$f.tmp" 2>>"$LOG" && mv "$f.tmp" "$f"
    done
    for e in "$WS"/*.a; do   # and encrypted again (a text that fails stays in RAM: the next sweep tries again)
      [ -f "$e" ] || continue
      k=${e##*/}; k=${k%.a}
      [ -f "$D/art/$k.txt" ] && { wk_put "$k" || rm -f "$e"; }
    done
    echo $m > "$D/.mode"
    wk_evict
  fi
  WIKI_UTF8=$m; export WIKI_UTF8
}
drop() {  # drop N: forget one article (and that it was of a pack)
  awk -F'\t' -v n="$1" '$1 != n' "$D/list" > "$D/.list" 2>/dev/null; mv "$D/.list" "$D/list"; rm -f "$D/art/$1.txt" "$D/art/$1.meta" "$WS/$1.a"
  if [ -f "$D/pack" ]; then awk -F'\t' -v n="$1" '$1 != n' "$D/pack" > "$D/.pack"; mv "$D/.pack" "$D/pack"; fi
  if [ -f "$D/sizes" ]; then awk -F'\t' -v n="$1" '$1 != n' "$D/sizes" > "$D/.sizes"; mv "$D/.sizes" "$D/sizes"; fi
  if [ -f "$D/.cache" ]; then grep -vx "$1" "$D/.cache" > "$D/.cache.t"; mv "$D/.cache.t" "$D/.cache"; fi
}

# ------------------------------------------------------------------ encrypted on the drive (encryption on)
WV=${WIKI_VAULT:-$WH/vault.enc}
WS=${WIKI_STORE:-$WH/private/wiki}
WB=${WIKI_VB:-$WH/bin/vault}
WSEALED=${WIKI_SEALED:-/tmp/palmvault/sealed}
WCACHE=${WIKI_CACHE:-4}
WPEND=
enc_on() { [ -f "$WV" ] && [ -f "$D/ondemand" ]; }   # ondemand: the Wiki app asks with "load" for what is not in RAM
# 0: the key exists and the vault was saved with it in. Only then may a text leave the RAM copy (as private.sh, pv_ready)
wk_ready() {
  if [ ! -s "$D/.key" ]; then
    ls "$WS"/*.a >/dev/null 2>&1 && { log "wiki store: the key is missing although texts are stored: nothing is moved"; return 1; }
    head -c 48 /dev/urandom | od -An -tx1 | tr -d ' \n' | "$WB" new "$D/.key" 2>>"$LOG" || return 1
    log "wiki store: made the key"
  fi
  [ -n "${WIKI_NOWAIT:-}" ] && return 0
  [ -f "$WSEALED" ] || return 1
  made=$(date -r "$D/.key" +%s) saved=$(date -r "$WSEALED" +%s)
  [ $((saved - made)) -ge 120 ] && return 0
  [ $(($(date +%s) - made)) -ge 130 ] && touch "$D/.save-again"   # makes the vault's saver write it once more
  return 1
}
# wk_put N: art/N.txt (RAM) -> WS/N.a on the drive, padded with zero bytes to a whole 4 KiB (the size tells less about
# which article it is), then decrypted again and compared. 0 only when it comes back the same.
wk_put() {
  f=$D/art/$1.txt; s=$(wc -c < "$f" | tr -d ' ')
  mkdir -p "$WS" || return 1
  { cat "$f"; head -c $(( (4096 - s % 4096) % 4096 )) /dev/zero; } | "$WB" seal "$D/.key" "$WS/$1.a" 2>>"$LOG" || return 1
  "$WB" dec "$D/.key" "$WS/$1.a" 2>>"$LOG" | tr -d '\000' | cmp -s - "$f" || { rm -f "$WS/$1.a"; return 1; }
  { awk -F'\t' -v n="$1" '$1 != n' "$D/sizes" 2>/dev/null; printf '%s\t%s\n' "$1" "$s"; } > "$D/.sizes"; mv "$D/.sizes" "$D/sizes"
}
# wk_dec N: WS/N.a -> art/N.txt, in RAM, only when every tag checks out and all of it was written
wk_dec() {
  [ -s "$D/.key" ] && [ -f "$WS/$1.a" ] || return 1
  mkdir -p "$D/art"
  if "$WB" dec "$D/.key" "$WS/$1.a" > "$D/art/.$1.d" 2>>"$LOG" && tr -d '\000' < "$D/art/.$1.d" > "$D/art/.$1.t" && [ -s "$D/art/.$1.t" ]
  then rm -f "$D/art/.$1.d"; mv "$D/art/.$1.t" "$D/art/$1.txt"
  else rm -f "$D/art/.$1.d" "$D/art/.$1.t"; return 1; fi
}
wk_restore() {   # every text on the drive back into art/ (the drive's copies stay). 0: all of them are there
  r=0
  for e in "$WS"/*.a; do
    [ -f "$e" ] || continue
    k=${e##*/}; k=${k%.a}
    [ -f "$D/art/$k.txt" ] || wk_dec "$k" || r=1
  done
  return $r
}
wk_touch() { { echo "$1"; grep -vx "$1" "$D/.cache" 2>/dev/null; } > "$D/.cache.t"; mv "$D/.cache.t" "$D/.cache"; }   # opened last
wk_evict() {   # in RAM stay the last WCACHE opened and "latest"; a text goes from RAM only when it is on the drive
  [ -d "$WS" ] || return 0
  keep=" $(head -n "$WCACHE" "$D/.cache" 2>/dev/null | tr '\n' ' ')$(cat "$D/latest" 2>/dev/null) "
  for f in "$D"/art/*.txt; do
    k=${f##*/}; k=${k%.txt}
    [ -f "$WS/$k.a" ] || continue
    case $keep in *" $k "*) ;; *) rm -f "$f";; esac
  done
  [ -f "$D/.cache" ] && head -n "$WCACHE" "$D/.cache" > "$D/.cache.t" && mv "$D/.cache.t" "$D/.cache"
  return 0
}
wk_sweep() {   # encryption on: texts only in RAM go to the drive (after keeping, after turning encryption on), then evict
  enc_on || return 0
  WPEND=; rd=
  for f in "$D"/art/*.txt; do
    [ -f "$f" ] || continue
    k=${f##*/}; k=${k%.txt}
    case $k in ''|*[!0-9]*) continue;; esac
    [ -f "$WS/$k.a" ] && continue
    [ -n "$rd" ] || { wk_ready || { WPEND=1; return 0; }; rd=1; }
    if wk_put "$k"; then grep -qx "$k" "$D/.cache" 2>/dev/null || echo "$k" >> "$D/.cache"   # as the oldest opened
    else WPEND=1; log "wiki store: a text could not be encrypted, it stays in RAM"; fi
  done
  wk_evict
}
wk_load() {   # load N: the Wiki app opens a kept article that is not in RAM
  if [ -f "$D/art/$1.txt" ] || { grep -q "^$1$TAB" "$D/list" 2>/dev/null && wk_dec "$1"; }; then
    wk_touch "$1"; echo "$1" > "$D/latest"; wk_evict; status "ok"
  elif grep -q "^$1$TAB" "$D/list" 2>/dev/null; then status "error: could not decrypt it"
  else status "error: not kept"; fi
}
wk_home() {   # encryption off: texts left on the drive (turned off half way) come back, then the store and its key go
  [ -f "$WV" ] && return 0
  if ls "$WS"/*.a >/dev/null 2>&1; then
    wk_restore || { log "wiki store: kept texts on the drive could not be decrypted; they stay in $WS"; return 0; }
    rm -rf "$WS"; log "wiki store: the texts are back in vfs"
  fi
  rm -f "$D/.key" "$D/.cache" "$D/.save-again"
}
# keep SITE LANG TITLE [PIN]: fetches one article and keeps it as art/<n>.txt and .meta, listed first in "list"; its
# number in $n. PIN ("lang<TAB>title asked for") marks it as an article of a pack, written before the oldest go.
# 0: kept, 1: no such article, 2: no answer. Touches neither status nor latest.
keep() {
  api $T.json "$1" "$2" prop=extracts explaintext=1 redirects=1 "titles=$3" || return 2
  lua ./wiki.lua page "$1 $2" < $T.json > $T.txt 2>>"$LOG" || return 1
  title=$(head -n 1 $T.txt)
  old=$(awk -F'\t' -v s="$1" -v l="$2" -v t="$title" '$2 == s && $3 == l && $4 == t { print $1 }' "$D/list" 2>/dev/null)
  pin=$4
  for n in $old; do   # kept before: replaced; an article of a pack stays one
    [ -n "$pin" ] || pin=$(awk -F'\t' -v n="$n" '$1 == n { print $2 "\t" $3; exit }' "$D/pack" 2>/dev/null)
    drop "$n"
  done
  n=$(cat "$D/.n" 2>/dev/null); n=$((${n:-0} + 1)); echo $n > "$D/.n"
  cp $T.txt "$D/art/$n.txt"
  # categories and links, for "related": one more question, and the article is kept without them if it fails
  # "q" is the Wikidata item (the same thing in every language); "f" are the facts of the infobox (Type, Place of origin, ...);
  # both stay at the top of the .meta file, which the Knowledge app reads from its start. The facts are also written at the top of the article.
  if api $T.m.json "$1" "$2" "prop=categories|links|pageprops" ppprop=wikibase_item "clshow=!hidden" cllimit=max pllimit=max plnamespace=0 redirects=1 "titles=$3"
  then
    : > $T.f.txt
    ACT=parse api $T.f.json "$1" "$2" redirects=1 "page=$3" prop=text section=0 disableeditsection=1 disablelimitreport=1 \
      && lua ./wiki.lua facts < $T.f.json > $T.f.txt 2>>"$LOG"
    if lua ./wiki.lua meta "$1 $2" < $T.m.json > $T.meta 2>>"$LOG"
    then { grep "^q$TAB" $T.meta; cat $T.f.txt; grep -v "^q$TAB" $T.meta; } > "$D/art/$n.meta"; fi
    if [ -s $T.f.txt ]; then
      { head -n 2 "$D/art/$n.txt"; printf '\001Facts\n'; awk -F'\t' '{ print $2 ": " $3 }' $T.f.txt; tail -n +3 "$D/art/$n.txt"; } > $T.a && mv $T.a "$D/art/$n.txt"
    fi
  fi
  rm -f $T.m.json $T.f.json $T.f.txt $T.meta $T.a
  { printf '%s\t%s\t%s\t%s\n' "$n" "$1" "$2" "$title"; cat "$D/list" 2>/dev/null; } > "$D/.list"; mv "$D/.list" "$D/list"
  [ -n "$pin" ] && printf '%s\t%s\n' "$n" "$pin" >> "$D/pack"
  # more than 40 read: the oldest go, not counting the articles of a pack
  for n2 in $({ cut -f1 "$D/pack" 2>/dev/null | sed 's/^/P\t/'; sed 's/^/L\t/' "$D/list"; } |
              awk -F'\t' '$1 == "P" { p[$2] = 1; next } !($2 in p) { if (++k > 40) print $2 }'); do drop "$n2"; done
  return 0
}
get() {  # get SITE LANG TITLE
  keep "$1" "$2" "$3"
  case $? in
    0) wk_touch $n; echo $n > "$D/latest"; status "ok";;
    1) status "error: no such article";;
    *) status "error: no answer (network?)";;
  esac
}
related() {  # related N
  { awk -F'\t' '{ print "T\t" $1 "\t" $4 }' "$D/list" 2>/dev/null
    for m in $(cut -f1 "$D/list" 2>/dev/null); do
      [ -f "$D/art/$m.meta" ] && awk -F'\t' -v m="$m" '{ print $1 "\t" m "\t" $2 }' "$D/art/$m.meta"
    done
  } | awk -F'\t' -v n="$1" '
    $1 == "T" { title[$2] = $3; ids[++ni] = $2; next }
    $1 == "c" { cat[$2, $3] = 1; nc[$2]++; cn[$2, nc[$2]] = $3; next }
    $1 == "l" { lk[$2, $3] = 1; next }
    END {
      if (!(n in title)) exit 1
      print "#" n "\t" title[n]
      for (i = 1; i <= ni; i++) {
        m = ids[i]; if (m == n) continue
        sc = 0; why = ""; s = 0; first = ""
        for (j = 1; j <= nc[n]; j++) { c = cn[n, j]; if ((m, c) in cat) { s++; if (first == "") first = c } }
        if ((n, title[m]) in lk) { sc += 4; why = "linked from here" }
        if ((m, title[n]) in lk) { sc += 4; why = (why == "" ? "links here" : "links both ways") }
        sc += s
        if (s > 0) { r = "both in " first; if (s > 1) r = r " +" (s - 1); why = (why == "" ? r : why "; " r) }
        if (sc > 0) out[++no] = sc "\t" m "\t" title[m] "\t" why
      }
      for (i = 2; i <= no; i++) {
        v = out[i]; split(v, a, "\t"); j = i - 1
        while (j > 0) { split(out[j], b, "\t"); if (b[1] + 0 >= a[1] + 0) break; out[j + 1] = out[j]; j-- }
        out[j + 1] = v
      }
      for (i = 1; i <= no && i <= 8; i++) { split(out[i], a, "\t"); print a[2] "\t" a[3] "\t" a[4] }
    }' > $T.rel && { mv $T.rel "$D/related"; status "related"; } || { rm -f $T.rel; status "error: not kept"; }
}

# ------------------------------------------------------------------ packs (Offgrid > Library > Get survival pack)
# The job: packjob ("lang<TAB>title" still to do, UTF-8 as in the list file), packcount ("NAME M DONE NEW HAD FAILED NET":
# NET counts answers missed in a row). One article a turn, so the Wiki app is answered in between.
packinfo() {   # the lists there are, with how many titles each has
  for f in "$PK"/survival-[a-z][a-z].txt; do
    [ -f "$f" ] || continue
    b=${f##*/}; b=${b%.txt}
    printf '%s %s %s\n' "${b%-*}" "${b##*-}" "$(grep -cv -e '^[[:space:]]*#' -e '^[[:space:]]*$' "$f")"
  done > "$D/.packinfo"; mv "$D/.packinfo" "$D/packinfo"
}
kept() {   # kept LANG TITLE (as the list keeps it): the number of the kept Wikipedia article, by the title asked for or its own
  k=$(awk -F'\t' -v l="$1" -v t="$2" '$2 == l && $3 == t { print $1; exit }' "$D/pack" 2>/dev/null)
  [ -n "$k" ] || k=$(awk -F'\t' -v l="$1" -v t="$2" '$2 == "wikipedia" && $3 == l && $4 == t { print $1; exit }' "$D/list" 2>/dev/null)
  [ -n "$k" ] && echo "$k"
}
packstart() {   # packstart NAME en|de|both
  if [ -s "$D/packjob" ]; then return; fi   # one is under way already
  case $2 in both) ls="en de";; *) ls=$2;; esac
  wifi || { pstatus "error: No Wi-Fi. The pack comes only over Wi-Fi."; return; }
  : > $T.q
  for l in $ls; do
    f=$PK/$1-$l.txt
    [ -r "$f" ] || { rm -f $T.q; pstatus "error: There is no list $1-$l.txt next to wiki.sh."; return; }
    tr -d '\r' < "$f" | awk -v l="$l" '/^[ \t]*#/ || /^[ \t]*$/ { next } { sub(/^[ \t]+/, ""); sub(/[ \t]+$/, ""); print l "\t" $0 }' >> $T.q
  done
  m=$(wc -l < $T.q | tr -d ' ')
  [ "$m" -gt 0 ] || { rm -f $T.q; pstatus "error: The list is empty."; return; }
  : > "$D/packfail"
  echo "$1 $m 0 0 0 0 0" > "$D/packcount"
  mv $T.q "$D/packjob"
  log "pack $1 $2: $m titles"
  pstatus "busy pack 0/$m"
}
packend() {   # packend done|stopped
  read -r name m dn new had failed net < "$D/packcount"
  rm -f "$D/packjob" "$D/packcount"
  if [ "$1" = done ]; then pstatus "done pack $m $new $had $failed"; else pstatus "stopped pack $dn/$m $new $had $failed"; fi
  log "pack $name $1: $dn of $m, $new new, $had kept already, $failed did not come"
}
packstep() {   # the next title of the job: skips the kept ones, fetches one
  read -r name m dn new had failed net < "$D/packcount" || { rm -f "$D/packjob"; return; }
  while [ -s "$D/packjob" ]; do
    line=$(head -n 1 "$D/packjob")
    l=${line%%"$TAB"*}; t=${line#*"$TAB"}
    lt=$(latin "$t")
    k=$(kept "$l" "$lt")
    [ -n "$k" ] || break
    # kept already (read by hand, or by a pack before): never fetched again, but now one of the pack
    awk -F'\t' -v n="$k" '$1 == n { f = 1 } END { exit !f }' "$D/pack" 2>/dev/null || printf '%s\t%s\t%s\n' "$k" "$l" "$lt" >> "$D/pack"
    tail -n +2 "$D/packjob" > "$D/.packjob"; mv "$D/.packjob" "$D/packjob"
    dn=$((dn + 1)); had=$((had + 1))
  done
  if [ -s "$D/packjob" ]; then
    if ! wifi; then
      rm -f "$D/packjob" "$D/packcount"
      pstatus "error: Wi-Fi went away after $dn of $m. Start again: what is kept is skipped."
      log "pack $name: Wi-Fi went away at $dn of $m"
      return
    fi
    keep wikipedia "$l" "$t" "$l$TAB$lt"; r=$?
    case $r in
      0) new=$((new + 1)); net=0;;
      1) failed=$((failed + 1)); net=0; printf '%s\t%s\t%s\n' "$l" "$lt" "not found" >> "$D/packfail";;
      *) failed=$((failed + 1)); net=$((net + 1)); printf '%s\t%s\t%s\n' "$l" "$lt" "no answer" >> "$D/packfail";;
    esac
    tail -n +2 "$D/packjob" > "$D/.packjob"; mv "$D/.packjob" "$D/packjob"
    dn=$((dn + 1))
  fi
  echo "$name $m $dn $new $had $failed $net" > "$D/packcount"
  if [ "$net" -ge 3 ]; then
    rm -f "$D/packjob" "$D/packcount"
    pstatus "error: Wikipedia did not answer three times (after $dn of $m). Start again later: what is kept is skipped."
    log "pack $name: no answer three times at $dn of $m"
    return
  fi
  if [ -s "$D/packjob" ]; then pstatus "busy pack $dn/$m"; pause "${WIKI_PACKPAUSE:-1}"; else packend done; fi
}
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # counts only: no titles

serve() {
  while IFS="$TAB" read -r verb a b c <&3; do
    case $verb in
      find|get) case $a in wikipedia|wikivoyage) ;; *) continue;; esac
                case $b in ''|*[!a-z-]*) continue;; esac;;
      pack) case $a in stop) ;; survival) case $b in en|de|both) ;; *) continue;; esac;; *) continue;; esac;;
    esac
    case $verb in
      find) status "searching"
            if api $T.json "$a" "$b" list=search "srsearch=$(utf8 "$c")" srlimit=9 && lua ./wiki.lua find "$a $b" < $T.json > $T.txt 2>>"$LOG"
            then mv $T.txt "$D/found"; status "found"; else status "error: no answer (network?)"; fi;;
      get) status "fetching"; get "$a" "$b" "$(utf8 "$c")";;
      related) case $a in ''|*[!0-9]*) ;; *) status "working"; related "$a";; esac;;
      remove) case $a in ''|*[!0-9]*) ;; *) drop "$a";; esac;;
      load) case $a in ''|*[!0-9]*) ;; *) wk_load "$a";; esac;;
      pack) if [ "$a" = stop ]; then [ -s "$D/packjob" ] && packend stopped; else packstart "$a" "$b"; fi;;
    esac
  done 3< "$D/request.run"
}
[ "$1" = test ] && return 0 2>/dev/null
# vault.sh, turning encryption off: every text back into VFS (in RAM); 0 only when all came back. The drive's copies stay
[ "$1" = restore ] && { D=$2/app_card/PALM/Wiki; wk_restore; exit $?; }
mkdir -p "$D/art"
packinfo
wk_home
wk_sweep
wt=0
while :; do
  setmode
  if [ -s "$D/request" ]; then mv "$D/request" "$D/request.run"; serve; rm -f "$D/request.run" $T.json $T.txt $T.rel $T.q; wk_sweep
  elif [ -s "$D/packjob" ]; then packstep; rm -f $T.json $T.txt; wk_sweep
  elif [ -n "$WPEND" ]; then wt=$((wt + 1)); [ $((wt % 30)) = 0 ] && wk_sweep   # waiting for the key to be saved
  fi
  [ -n "$WIKI_ONCE" ] && break
  pause 1
done
