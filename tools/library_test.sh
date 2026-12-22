#!/bin/sh
# wiki.sh (pumpkinos-kindle): the packs for Offgrid's Library ("pack<TAB>survival<TAB>en|de|both", "pack<TAB>stop")
# and what they change in keeping articles, against tools/wiki-mock/mock.py (a stand-in for the Wikipedia API on
# 127.0.0.1) with made-up lists. One turn per step (WIKI_ONCE), Wi-Fi faked with WIKI_WIFI.
# Needs python3, curl and lua. Run: sh tools/library_test.sh   (SH=dash or SH="busybox sh" for the helper)
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
TL=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
PORT=${PORT:-$((20000 + $$ % 20000))}
mkdir -p "$T/P/Wiki" "$T/packs" "$T/tmp"
python3 -I "$TL/wiki-mock/mock.py" "$PORT" "$T/asked" > "$T/mock.log" 2>&1 & MP=$!
trap 'kill $MP 2>/dev/null; wait $MP 2>/dev/null; rm -rf "$T"' EXIT
export WIKI_PALM=$T/P WIKI_API=http://127.0.0.1:$PORT WIKI_WIFI=1 WIKI_ONCE=1 WIKI_LOG=$T/log WIKI_PACKS=$T/packs \
       WIKI_PACKPAUSE=0 PAUSESLEEP=1 TMPDIR=$T/tmp
SH=${SH:-sh}
export LC_ALL=C
W=$T/P/Wiki
TAB=$(printf '\t')
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
has() { [ -e "$1" ] && echo y || echo n; }
turn() { $SH "$H/wiki.sh"; }
ask() { for r in "$@"; do printf '%s\n' "$r" >> "$W/request"; done; turn; }
pst() { cat "$W/packstatus" 2>/dev/null; }
asked() { grep -c "^$1${TAB}extract${TAB}$2\$" "$T/asked" 2>/dev/null; }
drain() { i=0; while [ -s "$W/packjob" ] && [ $i -lt 40 ]; do turn; i=$((i + 1)); done; }
left() { { ls -a "$W" | grep '^\.' | grep -v '^\.\.\?$' | grep -v '^\.n$'; ls "$T/tmp"; } | tr '\n' ' '; }
for i in 1 2 3 4 5 6 7 8 9 10; do curl -s "http://127.0.0.1:$PORT/en.wikipedia/api.php?titles=Ping" > /dev/null && break; sleep 0.3; done
: > "$T/asked"

# the lists: comments and empty lines are no titles; a German title with an umlaut (UTF-8 in the file)
printf '# first aid\nFirst aid\n\nHypothermy\n  Nope one  \n# knots\nBowline\n' > "$T/packs/survival-en.txt"
printf '# Erste Hilfe\r\nErste Hilfe\r\nGr\303\274ner Knollenbl\303\244tterpilz\r\n' > "$T/packs/survival-de.txt"

# ---------------------------------------------------------------- start, refusals
turn
chk "start: the lists there are, with their titles" "$(cat "$W/packinfo" | tr '\n' ' ')" "survival de 2 survival en 4 "
(export WIKI_WIFI=0; ask "pack${TAB}survival${TAB}en")
chk "no Wi-Fi: refused" "$(pst)" "error: No Wi-Fi. The pack comes only over Wi-Fi."
chk "no Wi-Fi: no job" "$(has "$W/packjob")" n
chk "no Wi-Fi: nothing asked" "$(wc -l < "$T/asked" | tr -d ' ')" 0
rm -f "$W/packstatus"
ask "pack${TAB}evil${TAB}en" "pack${TAB}survival${TAB}fr" "pack${TAB}../x${TAB}en"
chk "a wrong pack request: left alone" "$(has "$W/packstatus")$(has "$W/packjob")" nn
ask "pack${TAB}survival${TAB}es"
chk "a language without a list" "$(has "$W/packjob")" n

# ---------------------------------------------------------------- one kept by hand before, then the pack
ask "get${TAB}wikipedia${TAB}en${TAB}Bowline"
chk "kept by hand: status" "$(cat "$W/status")" ok
chk "kept by hand: listed" "$(cut -f2- "$W/list")" "wikipedia${TAB}en${TAB}Bowline"
echo "theirs" > "$W/status"; rm -f "$W/latest"
ask "pack${TAB}survival${TAB}both"
chk "pack: started, nothing fetched in the same turn" "$(pst)" "busy pack 0/6"
chk "pack: the job, as in the files" "$(cut -f2 "$W/packjob" | tr '\n' '|')" "First aid|Hypothermy|Nope one|Bowline|Erste Hilfe|Gr$(printf '\303\274')ner Knollenbl$(printf '\303\244')tterpilz|"
turn
chk "pack: one article a turn" "$(pst)" "busy pack 1/6"
chk "pack: the first one kept" "$(head -n 1 "$W/list" | cut -f2-)" "wikipedia${TAB}en${TAB}First aid"
drain
chk "pack: done (6 titles, 4 new, 1 kept before, 1 missing)" "$(pst)" "done pack 6 4 1 1"
chk "pack: the missing title listed" "$(cat "$W/packfail")" "en${TAB}Nope one${TAB}not found"
chk "pack: the one kept by hand not fetched again" "$(asked en Bowline)" 1
chk "pack: the redirect kept under its own title" "$(grep -c "${TAB}Hypothermia\$" "$W/list")" 1
chk "pack: all five are of the pack" "$(cut -f2,3 "$W/pack" | sort | tr '\n' '|')" "de${TAB}Erste Hilfe|de${TAB}Gr$(printf '\374')ner Knollenbl$(printf '\344')tterpilz|en${TAB}Bowline|en${TAB}First aid|en${TAB}Hypothermy|"
chk "pack: the German title as the list keeps it (Windows-1252)" "$(grep -c "Gr$(printf '\374')ner" "$W/list")" 1
chk "pack: pack numbers are kept articles" "$(for k in $(cut -f1 "$W/pack"); do [ -f "$W/art/$k.txt" ] && [ -f "$W/art/$k.meta" ] && echo y; done | grep -c y)" 5
chk "pack: the same files as by hand (title, site, text)" "$(k=$(grep "${TAB}First aid\$" "$W/list" | cut -f1); head -n 2 "$W/art/$k.txt" | tr '\n' '|')" "First aid|wikipedia en|"
chk "pack: the Wiki app's status untouched" "$(cat "$W/status")" theirs
chk "pack: latest untouched" "$(has "$W/latest")" n
chk "pack: no leftovers" "$(left)" ""

# ---------------------------------------------------------------- again: what is kept is skipped
: > "$T/asked"
ask "pack${TAB}survival${TAB}both"; drain
chk "again: done, only the missing one asked again" "$(pst)" "done pack 6 0 5 1"
chk "again: one question" "$(grep -c "${TAB}extract${TAB}" "$T/asked")" 1
chk "again: nothing twice in the pack" "$(wc -l < "$W/pack" | tr -d ' ')" 5

# ---------------------------------------------------------------- stop
printf 'Alpha\nBeta\nGamma\nDelta\nEpsilon\n' > "$T/packs/survival-en.txt"
ask "pack${TAB}survival${TAB}en"; turn
chk "stop: one fetched" "$(pst)" "busy pack 1/5"
ask "pack${TAB}stop"
chk "stop: stopped, with the counts" "$(pst)" "stopped pack 1/5 1 0 0"
chk "stop: the job is gone" "$(has "$W/packjob")$(has "$W/packcount")" nn
turn
chk "stop: nothing more fetched" "$(asked en Beta)" 0
ask "pack${TAB}stop"
chk "stop without a job: nothing changes" "$(pst)" "stopped pack 1/5 1 0 0"

# ---------------------------------------------------------------- Wi-Fi goes away, Wikipedia does not answer
echo 1 > "$T/wifi"
(export WIKI_WIFI=@$T/wifi
 ask "pack${TAB}survival${TAB}en"; turn; echo 0 > "$T/wifi"; turn)
chk "Wi-Fi gone: stops with why" "$(pst)" "error: Wi-Fi went away after 2 of 5. Start again: what is kept is skipped."
chk "Wi-Fi gone: no job" "$(has "$W/packjob")" n
chk "Wi-Fi gone: nothing asked without it" "$(asked en Gamma)" 0
printf 'Down1\nDown2\nDown3\nDown4\n' > "$T/packs/survival-en.txt"
ask "pack${TAB}survival${TAB}en"; drain
chk "no answer three times: stops" "$(pst)" "error: Wikipedia did not answer three times (after 3 of 4). Start again later: what is kept is skipped."
chk "no answer: listed" "$(grep -c "no answer" "$W/packfail")" 3
chk "no answer: the fourth not asked" "$(asked en Down4)" 0

# ---------------------------------------------------------------- keeping by hand with a pack there
before=$(wc -l < "$W/pack" | tr -d ' ')
i=1; while [ $i -le 42 ]; do printf 'get\twikipedia\ten\tUser %s\n' $i >> "$W/request"; i=$((i + 1)); done; turn
pinned=$(cut -f1 "$W/pack" | tr '\n' ' ')
chk "40 by hand at most, the pack's not counted" "$(grep -vc -e "${TAB}First aid\$" -e "${TAB}Hypothermia\$" -e "${TAB}Bowline\$" -e "${TAB}Erste Hilfe\$" -e "Gr$(printf '\374')ner" -e "${TAB}Alpha\$" -e "${TAB}Beta\$" "$W/list")" 40
chk "the pack's articles all stay" "$(for k in $pinned; do grep -q "^$k$TAB" "$W/list" && echo y; done | grep -c y)" "$before"
chk "the oldest by hand went" "$(grep -c "${TAB}User 2\$" "$W/list")$(grep -c "${TAB}User 3\$" "$W/list")" 01
ask "get${TAB}wikipedia${TAB}en${TAB}Hypothermia"
k=$(head -n 1 "$W/list" | cut -f1)
chk "read again by hand: still of the pack, by the title asked for" "$(grep "^$k$TAB" "$W/pack" | cut -f2,3)" "en${TAB}Hypothermy"
chk "read again by hand: listed once" "$(grep -c "${TAB}Hypothermia\$" "$W/list")" 1
ask "remove${TAB}$k"
chk "removed by hand: no longer of the pack" "$(grep -c "^$k$TAB" "$W/pack")" 0
chk "no leftovers" "$(left)" ""

# ---------------------------------------------------------------- the app shows UTF-8: the pack file follows
touch "$W/utf8"; turn
chk "UTF-8: the pack's titles too" "$(grep -c "Gr$(printf '\303\274')ner" "$W/pack")" 1

# ---------------------------------------------------------------- the lists in the package
(export WIKI_PACKS=$H; turn)
chk "the real lists: about 40 titles each" "$(cat "$W/packinfo" | tr '\n' ' ')" "survival de 45 survival en 45 "
for l in en de; do
  chk "the real $l list: no title twice, no spaces at the ends, no tabs" \
      "$(grep -v -e '^#' -e '^$' "$H/survival-$l.txt" | sort | uniq -d; grep -c -e '^ ' -e ' $' -e "$TAB" "$H/survival-$l.txt")" 0
done

# Offgrid's place panel names pack titles (library.h, lbKind): each must be in its list as written
L=$H/../apps/Offgrid/library.h
sed -n 's/^  { [0-9]*, [0-9]*, { "\([^"]*\)", "\([^"]*\)" } }.*/\1|\2/p' "$L" > "$T/kinds"
chk "the place panel's titles: five pairs" "$(wc -l < "$T/kinds" | tr -d ' ')" 5
while IFS='|' read -r en de; do
  chk "the place panel's \"$en\" is in the English list" "$(grep -cx "$en" "$H/survival-en.txt")" 1
  chk "the place panel's \"$de\" is in the German list" "$(grep -cx "$de" "$H/survival-de.txt")" 1
done < "$T/kinds"

echo "$((n - fail)) of $n passed"
[ $fail = 0 ]
