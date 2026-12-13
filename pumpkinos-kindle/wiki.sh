#!/bin/sh
# Wiki: fetches Wikipedia and Wikivoyage for the Wiki app (PALM/Wiki). Every article read is kept, so it can be
# read again without a network; the oldest go when there are more than 40. Requests, one a line:
#   find<TAB>site<TAB>lang<TAB>words      -> found
#   get<TAB>site<TAB>lang<TAB>title       -> art/<n>.txt, listed in "list", its number in "latest"
#   remove<TAB>n
P=$(cd "$(dirname "$0")" && pwd); cd "$P" || exit 1
D=./vfs/app_card/PALM/Wiki
T=/tmp/wiki.$$
TAB=$(printf '\t')
status() { echo "$*" > "$D/status"; }
api() {  # api OUTFILE SITE LANG name=value...
  o=$1; u=https://$3.$2.org/w/api.php; shift 3
  gn=$#; while [ $gn -gt 0 ]; do set -- "$@" --data-urlencode "$1"; shift; gn=$((gn - 1)); done
  curl -fsS -G -m 40 --compressed -A "palmos-wiki/0.1 (+https://github.com/philffm/kindle-palmos)" --data format=json --data action=query "$@" -o "$o" "$u" 2>>./wiki.log
}
utf8() { printf '%s' "$1" | lua ./wiki.lua utf8; }   # what Palm types is Windows-1252
drop() {  # drop N: forget one article
  awk -F'\t' -v n="$1" '$1 != n' "$D/list" > "$D/.list" 2>/dev/null; mv "$D/.list" "$D/list"; rm -f "$D/art/$1.txt"
}
get() {  # get SITE LANG TITLE
  api $T.json "$1" "$2" prop=extracts explaintext=1 redirects=1 "titles=$3" || { status "error: no answer (network?)"; return; }
  lua ./wiki.lua page "$1 $2" < $T.json > $T.txt 2>>./wiki.log || { status "error: no such article"; return; }
  title=$(head -n 1 $T.txt)
  old=$(awk -F'\t' -v s="$1" -v l="$2" -v t="$title" '$2 == s && $3 == l && $4 == t { print $1 }' "$D/list" 2>/dev/null)
  for n in $old; do drop "$n"; done
  n=$(cat "$D/.n" 2>/dev/null); n=$((${n:-0} + 1)); echo $n > "$D/.n"
  cp $T.txt "$D/art/$n.txt"
  { printf '%s\t%s\t%s\t%s\n' "$n" "$1" "$2" "$title"; cat "$D/list" 2>/dev/null; } > "$D/.list"; mv "$D/.list" "$D/list"
  for n2 in $(tail -n +41 "$D/list" | cut -f1); do drop "$n2"; done
  echo $n > "$D/latest"; status "ok"
}
serve() {
  while IFS="$TAB" read -r verb a b c <&3; do
    case $a in wikipedia|wikivoyage) ;; *) [ "$verb" = remove ] || continue;; esac
    case $b in ''|*[!a-z-]*) [ "$verb" = remove ] || continue;; esac
    case $verb in
      find) status "searching"
            if api $T.json "$a" "$b" list=search "srsearch=$(utf8 "$c")" srlimit=9 && lua ./wiki.lua find "$a $b" < $T.json > $T.txt 2>>./wiki.log
            then mv $T.txt "$D/found"; status "found"; else status "error: no answer (network?)"; fi;;
      get) status "fetching"; get "$a" "$b" "$(utf8 "$c")";;
      remove) case $a in ''|*[!0-9]*) ;; *) drop "$a";; esac;;
    esac
  done 3< "$D/request.run"
}
[ "$1" = test ] && return 0 2>/dev/null
mkdir -p "$D/art"
while :; do
  if [ -s "$D/request" ]; then mv "$D/request" "$D/request.run"; serve; rm -f "$D/request.run" $T.json $T.txt; fi
  sleep 1
done
