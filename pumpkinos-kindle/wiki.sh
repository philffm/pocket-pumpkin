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
# Tests: WIKI_PALM (the PALM folder), WIKI_API (a stand-in for https://LANG.SITE.org/w/api.php: WIKI_API/LANG.SITE/api.php),
#        WIKI_WIFI (1, 0, or @FILE: as FILE says), WIKI_ONCE=1 (one turn), WIKI_LOG, WIKI_PACKS (where the lists are),
#        WIKI_PACKPAUSE (seconds between two articles of a pack, default 1, plus the turn's 1).
export LC_ALL=C   # titles are bytes (Windows-1252 or UTF-8), compared as bytes
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
P=$(cd "$(dirname "$0")" && pwd); cd "$P" || exit 1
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
  curl -fsS -G -m 40 --compressed -A "palmos-wiki/0.1 (+https://github.com/philffm/kindle-palmos)" --data format=json --data action=${ACT:-query} "$@" -o "$o" "$u" 2>>"$LOG"
}
wifi() {   # as maps.sh: the pack comes only over Wi-Fi
  case ${WIKI_WIFI:-} in 1) return 0;; 0) return 1;; @*) [ "$(cat "${WIKI_WIFI#@}" 2>/dev/null)" = 1 ]; return;; esac
  s=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)
  [ -n "$s" ] && { [ "$s" = CONNECTED ]; return; }
  [ "$(cat /sys/class/net/wlan0/operstate 2>/dev/null)" = up ] && ifconfig wlan0 2>/dev/null | grep -q 'inet addr'
}
utf8() { if [ "$WIKI_UTF8" = 1 ]; then printf '%s' "$1"; else printf '%s' "$1" | lua ./wiki.lua utf8; fi; }   # without the Unicode plug-in what Palm types is Windows-1252
latin() { if [ "$WIKI_UTF8" = 1 ]; then printf '%s' "$1"; else printf '%s' "$1" | lua ./wiki.lua latin; fi; }   # UTF-8 (a pack's list) -> as the list is kept
setmode() {  # the app writes PALM/Wiki/utf8 when it shows UTF-8; kept texts follow a change of the mode
  m=0; [ -f "$D/utf8" ] && m=1
  old=$(cat "$D/.mode" 2>/dev/null); old=${old:-0}
  if [ "$old" != "$m" ]; then
    if [ $m = 1 ]; then c=utf8; else c=latin; fi
    for f in "$D"/list "$D"/found "$D"/related "$D"/pack "$D"/packfail "$D"/art/*.txt "$D"/art/*.meta; do
      [ -f "$f" ] && lua ./wiki.lua $c < "$f" > "$f.tmp" 2>>"$LOG" && mv "$f.tmp" "$f"
    done
    echo $m > "$D/.mode"
  fi
  WIKI_UTF8=$m; export WIKI_UTF8
}
drop() {  # drop N: forget one article (and that it was of a pack)
  awk -F'\t' -v n="$1" '$1 != n' "$D/list" > "$D/.list" 2>/dev/null; mv "$D/.list" "$D/list"; rm -f "$D/art/$1.txt" "$D/art/$1.meta"
  if [ -f "$D/pack" ]; then awk -F'\t' -v n="$1" '$1 != n' "$D/pack" > "$D/.pack"; mv "$D/.pack" "$D/pack"; fi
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
    0) echo $n > "$D/latest"; status "ok";;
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
      pack) if [ "$a" = stop ]; then [ -s "$D/packjob" ] && packend stopped; else packstart "$a" "$b"; fi;;
    esac
  done 3< "$D/request.run"
}
[ "$1" = test ] && return 0 2>/dev/null
mkdir -p "$D/art"
packinfo
while :; do
  setmode
  if [ -s "$D/request" ]; then mv "$D/request" "$D/request.run"; serve; rm -f "$D/request.run" $T.json $T.txt $T.rel $T.q
  elif [ -s "$D/packjob" ]; then packstep; rm -f $T.json $T.txt
  fi
  [ -n "$WIKI_ONCE" ] && break
  pause 1
done
