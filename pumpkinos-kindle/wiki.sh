#!/bin/sh
# Wiki: fetches Wikipedia and Wikivoyage for the Wiki app (PALM/Wiki). Every article read is kept, so it can be
# read again without a network; the oldest go when there are more than 40. Requests, one a line:
#   find<TAB>site<TAB>lang<TAB>words      -> found
#   get<TAB>site<TAB>lang<TAB>title       -> art/<n>.txt, listed in "list", its number in "latest"
#   remove<TAB>n
#   related<TAB>n                          -> related, "related" in status: the kept articles that share a category with
#                                            article n or link to it or from it (art/<n>.meta holds an article's
#                                            categories and links, fetched with it)
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
P=$(cd "$(dirname "$0")" && pwd); cd "$P" || exit 1
D=./vfs/app_card/PALM/Wiki
T=/tmp/wiki.$$
TAB=$(printf '\t')
status() { echo "$*" > "$D/status"; }
api() {  # api OUTFILE SITE LANG name=value...
  o=$1; u=https://$3.$2.org/w/api.php; shift 3
  gn=$#; while [ $gn -gt 0 ]; do set -- "$@" --data-urlencode "$1"; shift; gn=$((gn - 1)); done
  curl -fsS -G -m 40 --compressed -A "palmos-wiki/0.1 (+https://github.com/philffm/kindle-palmos)" --data format=json --data action=${ACT:-query} "$@" -o "$o" "$u" 2>>./wiki.log
}
utf8() { if [ "$WIKI_UTF8" = 1 ]; then printf '%s' "$1"; else printf '%s' "$1" | lua ./wiki.lua utf8; fi; }   # without the Unicode plug-in what Palm types is Windows-1252
setmode() {  # the app writes PALM/Wiki/utf8 when it shows UTF-8; kept texts follow a change of the mode
  m=0; [ -f "$D/utf8" ] && m=1
  old=$(cat "$D/.mode" 2>/dev/null); old=${old:-0}
  if [ "$old" != "$m" ]; then
    if [ $m = 1 ]; then c=utf8; else c=latin; fi
    for f in "$D"/list "$D"/found "$D"/related "$D"/art/*.txt "$D"/art/*.meta; do
      [ -f "$f" ] && lua ./wiki.lua $c < "$f" > "$f.tmp" 2>>./wiki.log && mv "$f.tmp" "$f"
    done
    echo $m > "$D/.mode"
  fi
  WIKI_UTF8=$m; export WIKI_UTF8
}
drop() {  # drop N: forget one article
  awk -F'\t' -v n="$1" '$1 != n' "$D/list" > "$D/.list" 2>/dev/null; mv "$D/.list" "$D/list"; rm -f "$D/art/$1.txt" "$D/art/$1.meta"
}
get() {  # get SITE LANG TITLE
  api $T.json "$1" "$2" prop=extracts explaintext=1 redirects=1 "titles=$3" || { status "error: no answer (network?)"; return; }
  lua ./wiki.lua page "$1 $2" < $T.json > $T.txt 2>>./wiki.log || { status "error: no such article"; return; }
  title=$(head -n 1 $T.txt)
  old=$(awk -F'\t' -v s="$1" -v l="$2" -v t="$title" '$2 == s && $3 == l && $4 == t { print $1 }' "$D/list" 2>/dev/null)
  for n in $old; do drop "$n"; done
  n=$(cat "$D/.n" 2>/dev/null); n=$((${n:-0} + 1)); echo $n > "$D/.n"
  cp $T.txt "$D/art/$n.txt"
  # categories and links, for "related": one more question, and the article is kept without them if it fails
  # "q" is the Wikidata item (the same thing in every language); "f" are the facts of the infobox (Type, Place of origin, ...);
  # both stay at the top of the .meta file, which the Knowledge app reads from its start. The facts are also written at the top of the article.
  if api $T.m.json "$1" "$2" "prop=categories|links|pageprops" ppprop=wikibase_item "clshow=!hidden" cllimit=max pllimit=max plnamespace=0 redirects=1 "titles=$3"
  then
    : > $T.f.txt
    ACT=parse api $T.f.json "$1" "$2" redirects=1 "page=$3" prop=text section=0 disableeditsection=1 disablelimitreport=1 \
      && lua ./wiki.lua facts < $T.f.json > $T.f.txt 2>>./wiki.log
    if lua ./wiki.lua meta "$1 $2" < $T.m.json > $T.meta 2>>./wiki.log
    then { grep "^q$TAB" $T.meta; cat $T.f.txt; grep -v "^q$TAB" $T.meta; } > "$D/art/$n.meta"; fi
    if [ -s $T.f.txt ]; then
      { head -n 2 "$D/art/$n.txt"; printf '\001Facts\n'; awk -F'\t' '{ print $2 ": " $3 }' $T.f.txt; tail -n +3 "$D/art/$n.txt"; } > $T.a && mv $T.a "$D/art/$n.txt"
    fi
  fi
  rm -f $T.m.json $T.f.json $T.f.txt $T.meta $T.a
  { printf '%s\t%s\t%s\t%s\n' "$n" "$1" "$2" "$title"; cat "$D/list" 2>/dev/null; } > "$D/.list"; mv "$D/.list" "$D/list"
  for n2 in $(tail -n +41 "$D/list" | cut -f1); do drop "$n2"; done
  echo $n > "$D/latest"; status "ok"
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
serve() {
  while IFS="$TAB" read -r verb a b c <&3; do
    case $a in wikipedia|wikivoyage) ;; *) [ "$verb" = remove ] || [ "$verb" = related ] || continue;; esac
    case $b in ''|*[!a-z-]*) [ "$verb" = remove ] || [ "$verb" = related ] || continue;; esac
    case $verb in
      find) status "searching"
            if api $T.json "$a" "$b" list=search "srsearch=$(utf8 "$c")" srlimit=9 && lua ./wiki.lua find "$a $b" < $T.json > $T.txt 2>>./wiki.log
            then mv $T.txt "$D/found"; status "found"; else status "error: no answer (network?)"; fi;;
      get) status "fetching"; get "$a" "$b" "$(utf8 "$c")";;
      related) case $a in ''|*[!0-9]*) ;; *) status "working"; related "$a";; esac;;
      remove) case $a in ''|*[!0-9]*) ;; *) drop "$a";; esac;;
    esac
  done 3< "$D/request.run"
}
[ "$1" = test ] && return 0 2>/dev/null
mkdir -p "$D/art"
while :; do
  setmode
  if [ -s "$D/request" ]; then mv "$D/request" "$D/request.run"; serve; rm -f "$D/request.run" $T.json $T.txt $T.rel; fi
  pause 1
done
