#!/bin/sh
# wiki_private_test.sh: the kept Wiki texts with encryption on (pumpkinos-kindle/wiki.sh, vault/vault.sh, docs/ENCRYPTION.md).
# With encryption on and a Wiki app that asks with "load" (PALM/Wiki/ondemand), each text goes encrypted to
# pumpkin/private/wiki/<n>.a on the drive (only once the key of its own is saved in the vault), only the last 4 opened stay
# decrypted in RAM, "load<TAB>n" brings one back. Turning encryption on, changing the passphrase and turning it off
# (vault.sh) with the texts out; a damaged text, a missing key, a move cut short.
# Uses the REAL vault program (vault.c built with cc into a temp folder; a stand-in that only reverses bytes if there is
# no cc). vaultui is a stand-in; the "RAM disk" is a temp folder (no root, no tmpfs). Made-up articles only.
# Needs cc, python3, curl and lua (for one "get" against tools/wiki-mock). Run: sh tools/wiki_private_test.sh
# (SH=dash for the helper)
R=$(cd "$(dirname "$0")/.." && pwd)
H=$R/pumpkinos-kindle
SH=${SH:-sh}
export LC_ALL=C
TAB=$(printf '\t')
fail=0 n=0
ok() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fail=$((fail + 1)); fi; }
sum() { cksum < "$1" | cut -d' ' -f1; }
cnt() { ls $1 2>/dev/null | wc -l | tr -d ' '; }
TOP=$(mktemp -d)
PORT=${PORT:-$((20000 + $$ % 20000))}
python3 -I "$H/../tools/wiki-mock/mock.py" "$PORT" "$TOP/asked" > "$TOP/mock.log" 2>&1 & MP=$!
trap 'kill $MP 2>/dev/null; wait $MP 2>/dev/null; rm -rf "$TOP"' EXIT
export WIKI_ONCE=1 WIKI_LOG=$TOP/log PAUSESLEEP=1
for i in 1 2 3 4 5 6 7 8 9 10; do curl -s "http://127.0.0.1:$PORT/en.wikipedia/api.php?titles=Ping" > /dev/null && break; sleep 0.3; done

if cc -O2 -o "$TOP/vault" "$H/vault/vault.c" 2>/dev/null && "$TOP/vault" test > /dev/null; then REAL=1; echo "(the real vault program, built with cc)"
else REAL=0; echo "(NO cc: a stand-in vault that only reverses the bytes)"
  cat > "$TOP/vault" <<'X'
#!/bin/sh
case $1 in
  new) read p; echo "key-$p" > "$2" ;;
  seal) { printf 'KPV2'; rev; } > "$3.tmp" && mv "$3.tmp" "$3" ;;
  dec) [ -s "$2" ] && [ "$(head -c 4 "$3")" = KPV2 ] && tail -c +5 "$3" | rev ;;
  open) read p; echo "key-$p" > "$3"; tail -c +5 "$2" | rev ;;
esac
X
  chmod +x "$TOP/vault"
fi

# a pumpkin/ folder with the helper in it (as on the Kindle), made-up kept articles: titles and texts that must never be
# seen on the drive, one with a Windows-1252 letter (for the change to UTF-8), sizes 1 to 30 KB
setup() {
  cd /
  T=$TOP/t$1; rm -rf "$T"; mkdir -p "$T"
  P=$T/pumpkin; U=$T/us; RAM=$T/ram
  mkdir -p "$P/bin" "$P/vfs/app_storage" "$P/vfs/app_install" "$P/vfs/app_card/PALM/Security" "$U" "$RAM"
  cp "$TOP/vault" "$P/bin/vault"
  cp "$H/wiki.sh" "$H/wiki.lua" "$H/pause.sh" "$H/syncconf.sh" "$P/"
  cat > "$P/bin/vaultui" <<'X'
#!/bin/sh
case $1 in unlock) cat "${VUI_DIR}/cur" ;; new) cat "${VUI_DIR}/new" ;; esac
X
  chmod +x "$P/bin/vaultui"
  echo "first secret pass" > "$T/cur"; echo "first secret pass" > "$T/new"; export VUI_DIR=$T
  echo db > "$P/vfs/app_storage/x.pdb"
  W0=$P/vfs/app_card/PALM/Wiki; mkdir -p "$W0/art"; : > "$W0/list"
  for k in 1 2 3 4 5 6; do
    printf '%s\twikipedia\ten\tSECRETTITLE%s\n' "$k" "$k" >> "$W0/list"
    { printf 'SECRETTITLE%s\nwikipedia en\n' "$k"; i=0; while [ $i -lt $((k * 100)) ]; do printf 'SECRETBODY%s line %s of the text\n' "$k" $i; i=$((i + 1)); done; } > "$W0/art/$k.txt"
    printf 'c\tCat%s\nl\tSECRETTITLE1\n' "$k" > "$W0/art/$k.meta"
  done
  printf 'Gr\374ner Knollenbl\344tterpilz\n' >> "$W0/art/2.txt"
  echo 6 > "$W0/.n"
  mkdir -p "$T/orig"; cp "$W0"/art/*.txt "$T/orig/"
  touch "$W0/ondemand"
}
# one turn of the helper as Palm OS runs it with encryption on: from the RAM copy, where wiki.sh is a link to pumpkin/
turn() { (cd "$RUN" && WIKI_PALM=$RUN/vfs/app_card/PALM WIKI_SEALED=$RAM/sealed $SH ./wiki.sh); }
ask() { for q in "$@"; do printf '%s\n' "$q" >> "$W/request"; done; turn; }
vsh() {   # vault.sh as run.sh uses it, with the folders of this test
  cd "$P" || exit 1
  . "$H/vault/vault.sh"
  RAM=$T/ram; VAULT=$P/vault.enc; KEY=$RAM/key; RUN=$RAM/run; VB=$P/bin/vault; VUI=$P/bin/vaultui   # (vault.sh sets RAM=/tmp/palmvault)
  CONF_PLAIN=$U/nextcloud.conf; CONF_NEW=$U/sync.conf; ACC_PLAIN=$U/accounts; export ACC_LEGACY_DIR=$U
  vault_room() { mkdir -p "$RAM"; return 0; }; vault_umount() { true; }
}
sleep() { :; }
plain_on_drive() { grep -rl -e SECRETBODY -e SECRETTITLE "$P" 2>/dev/null | grep -v "^$RAM" | wc -l | tr -d ' '; }
inram() { ls "$W"/art/*.txt 2>/dev/null | wc -l | tr -d ' '; }
same() { r=; for k in "$@"; do cmp -s "$W/art/$k.txt" "$T/orig/$k.txt" && r="${r}y" || r="${r}n"; done; echo "$r"; }
dec() { "$P/bin/vault" dec "$W/.key" "$P/private/wiki/$1.a" 2>/dev/null | tr -d '\000'; }

# ================================================================ turning on, then the texts move out
setup a; vsh
echo on > "$P/vfs/app_card/PALM/Security/request"; vault_request "$P/vfs"
W=$RUN/vfs/app_card/PALM/Wiki
ok "on: vault written" "$([ -s "$P/vault.enc" ] && echo y)" y
ok "on: the texts are in the RAM copy" "$(inram)" 6
ok "on: nothing readable left on the drive" "$(plain_on_drive)" 0

rm -f "$W/ondemand"; (WIKI_NOWAIT=1; export WIKI_NOWAIT; turn)
ok "an old Wiki app (no ondemand): the texts stay in RAM, as before" "$(inram)$(cnt "$P/private/wiki")" 60
touch "$W/ondemand"
rm -f "$RAM/sealed"; turn
ok "the key is made in the RAM copy" "$([ -s "$W/.key" ] && echo y)" y
ok "the key not yet saved in the vault: nothing moves" "$(inram)$(cnt "$P/private/wiki")" 60
touch "$RAM/sealed"; turn
ok "saved just after the key was made (could have missed it): nothing moves" "$(inram)$(cnt "$P/private/wiki")" 60
touch -t 203001010000 "$RAM/sealed"; turn
ok "saved later: all six on the drive" "$(cnt "$P/private/wiki")" 6
ok "and only the four opened last (none yet: the first four) in RAM" "$(inram)" 4
ok "the drive's file names are numbers only" "$(ls "$P/private/wiki" | grep -vc '^[0-9]*\.a$')" 0
ok "no title or text on the drive" "$(plain_on_drive)" 0
ok "the drive's sizes are whole 4 KiB (+52 bytes of header and tag)" "$(for f in "$P"/private/wiki/*.a; do s=$(wc -c < "$f"); [ $(( (s - 52) % 4096 )) = 0 ] && echo y; done | grep -c y)" 6
ok "sizes: the text's own bytes, for Offgrid's Library" "$(awk -F'\t' '{ print $1 "=" $2 }' "$W/sizes" | sort | tr '\n' ' ')" \
   "$(for k in 1 2 3 4 5 6; do printf '%s=%s ' $k "$(wc -c < "$T/orig/$k.txt" | tr -d ' ')"; done)"
ok "the .meta files stay in RAM (Knowledge, related)" "$(cnt "$W/art/*.meta")" 6
ok "the drive's copies decrypt to the very texts" "$(for k in 1 2 3 4 5 6; do dec $k | cmp -s - "$T/orig/$k.txt" && echo y; done | grep -c y)" 6

# ---------------------------------------------------------------- load
gone=$(for k in 1 2 3 4 5 6; do [ -f "$W/art/$k.txt" ] || echo $k; done | head -n 1)
echo theirs > "$W/status"
ask "load${TAB}$gone"
ok "load: the text is back in RAM, the same" "$(same "$gone")" y
ok "load: latest and ok, as after get" "$(cat "$W/latest") $(cat "$W/status")" "$gone ok"
ok "load: the opened one is first in the cache" "$(head -n 1 "$W/.cache")" "$gone"
ok "load: still at most four (+ latest) in RAM" "$([ "$(inram)" -le 5 ] && echo y)" y
for k in 1 2 3 4 5 6; do ask "load${TAB}$k"; done
ok "load all six in turn: each came back the same" "$(same 1 2 3 4 5 6 | tr -d 'n\n' | wc -c | tr -d ' ')" "$(inram)"
ok "load all six in turn: four in RAM, the four opened last" "$(ls "$W"/art/*.txt | sed 's/.*\///' | sort | tr '\n' ' ')" "3.txt 4.txt 5.txt 6.txt "
ask "load${TAB}99"
ok "load of one not kept: an error" "$(cat "$W/status")" "error: not kept"
k=1; cp "$P/private/wiki/$k.a" "$T/good.a"
printf 'X' | dd of="$P/private/wiki/$k.a" bs=1 seek=200 conv=notrunc 2>/dev/null
ask "load${TAB}$k"
if [ $REAL = 1 ]; then
  ok "a damaged text: an error, nothing decrypted" "$(cat "$W/status") $([ -e "$W/art/$k.txt" ] && echo there)" "error: could not decrypt it "
fi
ok "a damaged text: no work files left" "$(ls -a "$W/art" | grep -c '^\.[0-9]')" 0
cp "$T/good.a" "$P/private/wiki/$k.a"

# ---------------------------------------------------------------- keeping a new one, removing
WIKI_API=http://127.0.0.1:$PORT WIKI_WIFI=1 TMPDIR=$T; export WIKI_API WIKI_WIFI TMPDIR
ask "get${TAB}wikipedia${TAB}en${TAB}Bowline"
ok "get: kept and opened" "$(cat "$W/status") $(cat "$W/latest")" "ok 7"
ok "get: encrypted on the drive at once, and in RAM (opened last)" "$([ -f "$P/private/wiki/7.a" ] && echo d)$([ -f "$W/art/7.txt" ] && echo r)$(head -n 1 "$W/.cache")" dr7
ask "remove${TAB}3"
ok "remove: gone from the drive, from RAM, from sizes" "$([ -e "$P/private/wiki/3.a" ] && echo d)$([ -e "$W/art/3.txt" ] && echo r)$(grep -c "^3$TAB" "$W/sizes")" 0

# ---------------------------------------------------------------- cut short, missing key
cp "$T/orig/5.txt" "$W/art/5.txt"; rm -f "$P/private/wiki/5.a"   # a crash before the text was encrypted
: > "$P/private/wiki/2.a.tmp"                                    # and a seal cut short
turn
ok "cut short before the seal: done at the next turn" "$([ -f "$P/private/wiki/5.a" ] && echo y)" y
dec 5 > "$T/d5"; ok "and the same text" "$(cmp -s "$T/d5" "$T/orig/5.txt" && echo y)" y
ask "load${TAB}1"; ask "load${TAB}2"; ask "load${TAB}4"; ask "load${TAB}6"
ok "a cut short seal's work file is never taken for a text" "$(ls "$W/art" | grep -c 'tmp')" 0
mv "$W/.key" "$T/key.bak"; printf 'x\n' > "$W/art/9.txt"; printf '9\twikipedia\ten\tSECRETTITLE9\n' >> "$W/list"
turn
ok "key missing although texts are stored: no new key, nothing moved" "$([ -e "$W/.key" ] && echo key)$([ -e "$P/private/wiki/9.a" ] && echo moved)" ""
mv "$T/key.bak" "$W/.key"; turn
ok "key back: moved" "$([ -e "$P/private/wiki/9.a" ] && echo y)" y
ask "remove${TAB}9"
chmod a-w "$P/private/wiki"; printf 'y\n' > "$W/art/8.txt"; printf '8\twikipedia\ten\tSECRETTITLE8\n' >> "$W/list"
turn
ok "the drive cannot be written: the text stays in RAM" "$([ -f "$W/art/8.txt" ] && echo y)$([ -e "$P/private/wiki/8.a" ] && echo moved)" y
chmod u+w "$P/private/wiki"; ask "remove${TAB}8"

# ---------------------------------------------------------------- the app shows UTF-8: the texts on the drive follow
touch "$W/utf8"; turn
ok "UTF-8: a text on the drive was changed too" "$(dec 2 | grep -c "Gr$(printf '\303\274')ner")" 1
ok "UTF-8: still four in RAM afterwards, all of them on the drive" "$([ "$(inram)" -le 5 ] && echo y)$(cnt "$P/private/wiki/*.a")" y6
rm -f "$W/utf8"; turn
ok "back to Windows-1252" "$(dec 2 | cmp -s - "$T/orig/2.txt" && echo y)" y

# ---------------------------------------------------------------- passphrase changed: the texts still open
echo "second pass phrase" > "$T/new"
echo change > "$W/../Security/request"; vault_request "$RUN/vfs"
echo "second pass phrase" > "$T/cur"
if [ $REAL = 1 ]; then
  rm -rf "$T/chk"; mkdir -p "$T/chk"
  printf 'second pass phrase\n' | "$P/bin/vault" open "$P/vault.enc" "$T/chk.key" | tar xf - -C "$T/chk"
  ok "change: the new vault holds the texts' key" "$(cmp -s "$T/chk/app_card/PALM/Wiki/.key" "$W/.key" && echo y)" y
  ok "change: the vault itself holds at most the cache, not all texts" "$([ "$(ls "$T/chk/app_card/PALM/Wiki/art/"*.txt | wc -l)" -le 5 ] && echo y)" y
fi
r=; for k in 1 2 4 5 6 7; do rm -f "$W/art/$k.txt"; ask "load${TAB}$k"; [ "$(cat "$W/status")" = ok ] && r="${r}y"; done
ok "change: every text still opens" "$r" yyyyyy

# ---------------------------------------------------------------- turning off
cp "$W/art/7.txt" "$T/orig/7.txt" 2>/dev/null
printf 'X' | dd of="$P/private/wiki/6.a" bs=1 seek=100 conv=notrunc 2>/dev/null; cp "$P/private/wiki/6.a" "$T/bad6.a"
rm -f "$W/art/6.txt"
printf 'touch "%s/books-restored"\n' "$T" > "$P/private.sh"   # a stand-in: did the private books go back to the drive?
echo off > "$W/../Security/request"; vault_request "$RUN/vfs"
if [ $REAL = 1 ]; then
  ok "off with a damaged text: not turned off" "$([ -f "$P/vault.enc" ] && echo y)$(cnt "$P/private/wiki/*.a")" y6
  ok "off with a damaged text: the private books not touched either" "$([ -e "$T/books-restored" ] && echo touched)" ""
fi
rm -f "$P/private.sh"
# 6 put right: the text in RAM again, encrypted anew
cp "$T/orig/6.txt" "$W/art/6.txt"; rm -f "$P/private/wiki/6.a"; (cd "$RUN" && WIKI_PALM=$RUN/vfs/app_card/PALM WIKI_NOWAIT=1 $SH ./wiki.sh)
for k in 1 2 4 5 6 7; do [ -f "$W/art/$k.txt" ] && [ -f "$P/private/wiki/$k.a" ] && rm -f "$W/art/$k.txt"; done   # all out
echo off > "$W/../Security/request"; vault_request "$RUN/vfs"
D0=$P/vfs/app_card/PALM/Wiki
ok "off: the vault is gone" "$([ -e "$P/vault.enc" ] && echo there)" ""
ok "off: every text plain in vfs again, byte for byte" "$(r=; for k in 1 2 4 5 6 7; do cmp -s "$D0/art/$k.txt" "$T/orig/$k.txt" && r="${r}y" || r="${r}n"; done; echo $r)" yyyyyy
ok "off: the drive's encrypted copies and the key are gone" "$([ -e "$P/private/wiki" ] && echo store)$([ -e "$D0/.key" ] && echo key)" ""
ok "off: the list kept" "$(cut -f1 "$D0/list" | sort | tr '\n' ' ')" "1 2 4 5 6 7 "

# ================================================================ turned off half way: the next start brings them back
setup b; vsh
echo on > "$P/vfs/app_card/PALM/Security/request"; vault_request "$P/vfs"
W=$RUN/vfs/app_card/PALM/Wiki
(cd "$RUN" && WIKI_PALM=$RUN/vfs/app_card/PALM WIKI_NOWAIT=1 $SH ./wiki.sh)
ok "b: out on the drive" "$(cnt "$P/private/wiki/*.a") $(inram)" "6 4"
# off stopped after the copy back and the removal of vault.enc, before the store went
cp -a "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$P/vfs/"; rm -f "$P/vault.enc"
D0=$P/vfs/app_card/PALM/Wiki
(cd "$P" && WIKI_PALM=$P/vfs/app_card/PALM $SH ./wiki.sh)
ok "b: the next start without encryption decrypts the rest into vfs" "$(r=; for k in 1 2 3 4 5 6; do cmp -s "$D0/art/$k.txt" "$T/orig/$k.txt" && r="${r}y" || r="${r}n"; done; echo $r)" yyyyyy
ok "b: then the store and the key go" "$([ -e "$P/private/wiki" ] && echo store)$([ -e "$D0/.key" ] && echo key)" ""
(cd "$P" && WIKI_PALM=$P/vfs/app_card/PALM $SH ./wiki.sh)
ok "b: without encryption nothing moves" "$(cnt "$D0/art/*.txt")$([ -e "$P/private/wiki" ] && echo store)" 6

echo "$((n - fail)) of $n passed"
[ $fail = 0 ]
