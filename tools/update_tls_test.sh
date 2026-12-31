# test of the software update and the store downloads on a hostile network (no curl -k, nothing half installed)
#   sh tools/update_tls_test.sh          (or SH=dash sh tools/update_tls_test.sh)
# A fake curl on the PATH serves files from a folder, or fails as told (60: certificate, 7: no connection) and logs
# every call. shelf.sh runs in a temp folder (as in shelf_stale_test.sh); run.sh's do_update is cut out of run.sh
# and run with its /tmp paths moved into the temp folder, with a fake tar for a tar that fails.
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); SH=${SH:-sh}
SRC=${UPDATE_TEST_SRC:-$R/pumpkinos-kindle}   # another folder of the scripts (mutation checks)
trap 'kill $HP 2>/dev/null; wait $HP 2>/dev/null; rm -rf "$T"' EXIT
fails=0; n=0; ok() { n=$((n+1)); if [ "$2" = "$3" ]; then :; else echo "FAIL $1: '$2' != '$3'"; fails=$((fails+1)); fi; }
export FAKE=$T/fake; mkdir -p "$FAKE/srv" "$T/bin"
cat > "$T/bin/curl" <<'EOF'
#!/bin/sh
echo "$*" >> "$FAKE/curl.log"
o=; u=; while [ $# -gt 0 ]; do case $1 in -o) o=$2; shift;; -m|--retry|--cacert|-K|-A|-X|-H|-r|-w) shift;; -*) ;; *) u=$1;; esac; shift; done
case $(cat "$FAKE/mode" 2>/dev/null) in
  tls) echo "curl: (60) SSL certificate problem: self-signed certificate in certificate chain" >&2; exit 60;;
  down) echo "curl: (7) Failed to connect" >&2; exit 7;;
esac
f=$FAKE/srv/${u##*/}; [ -f "$f" ] || { echo "curl: (22) 404" >&2; exit 22; }
cat "$f" > "$o"
EOF
chmod +x "$T/bin/curl"
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
mode() { echo "$1" > "$FAKE/mode"; : > "$FAKE/curl.log"; }
calls() { wc -l < "$FAKE/curl.log" | tr -d ' '; }
insecure() { grep -c -E '(^| )(-k|--insecure)( |$)' "$FAKE/curl.log"; }

# ---- a package 9.9 and its latest.txt
pkg() {  # pkg NAME [extra top folder]: srv/NAME, a package whose run.sh says "new"
  s=$T/stage-$1; rm -rf "$s"; mkdir -p "$s/pumpkin/bin" "$s/extensions/palmos"
  printf 'echo new > "%s/ran"\n' "$T" > "$s/pumpkin/run.sh"; echo 9.9 > "$s/pumpkin/VERSION"; echo newbin > "$s/pumpkin/bin/tool"
  echo menu > "$s/extensions/palmos/menu.json"; [ -n "$2" ] && { mkdir -p "$s/$2"; echo x > "$s/$2/x"; }
  (cd "$s" && tar czf "$FAKE/srv/$1" pumpkin extensions ${2:+"$2"})
}
latest() { printf 'version 9.9\nfile %s\nsize %s\nsha256 %s\n- new\n' "$1" "$(wc -c < "$FAKE/srv/$1" | tr -d ' ')" "${2:-$(sha "$FAKE/srv/$1")}" > "$FAKE/srv/latest.txt"; }
pkg good.tgz; latest good.tgz

# ---- shelf.sh: the update check and download
start() {  # start DIR [no-tlsget]
  mkdir -p "$1/vfs/app_card/PALM/Shelf" "$1/vfs/app_card/PALM/Update"; echo off > "$1/vfs/app_card/PALM/Update/auto"
  echo 1.0 > "$1/VERSION"; cp "$SRC/shelf.sh" "$SRC/pause.sh" "$1/"
  [ -z "$2" ] && cp "$SRC/tlsget.sh" "$1/"
  (cd "$1" && PATH=$T/bin:$PATH PUMPKIN_HOME=$1 PUMPKIN_CAFILE=/nonexistent UPDATE_URL=https://upd.example/dist \
     SHELF_URL=https://store.example/store VELIN_URL=https://velin.example/store $SH ./shelf.sh >/dev/null 2>&1) & HP=$!
  U=$1/vfs/app_card/PALM/Update; S=$1/vfs/app_card/PALM/Shelf; sleep 1
}
upd() {  # upd check|install: the final state (install passes through "available" from its own check first)
  rm -f "$U/state"; echo "$1" > "$U/request"; i=0
  while [ $i -lt 120 ]; do st=$(cat "$U/state" 2>/dev/null)
    case $1:$st in *:|*:downloading*|install:available*) ;; *) break;; esac; sleep 0.25; i=$((i+1)); done
  echo "$st"
}
ask() { rm -f "$S/done" "$S/status"; echo "$1" > "$S/request"; i=0
  while [ $i -lt 80 ] && [ ! -f "$S/done" ]; do sleep 0.25; i=$((i+1)); done; head -1 "$S/status" 2>/dev/null; }
H=$T/drive/pumpkin; start "$H"; PKG=$T/drive/pumpkin-update.tgz

mode tls
ok "tls check" "$(upd check)" "error: certificate not verified, no update"
ok "tls check: one try" "$(calls)" "1"
ok "tls check: no -k" "$(insecure)" "0"
grep -q 'Update server certificate could not be verified; not updating' "$H/shelf.log" || { echo "FAIL tls log"; fails=$((fails+1)); }; n=$((n+1))
mode down
ok "down check" "$(upd check)" "error: no answer from GitHub (Wi-Fi on?)"
mode ok
ok "check" "$(upd check)" "available 9.9"
mode tls
ok "tls install" "$(upd install)" "error: certificate not verified, no update"
ok "tls install: no -k" "$(insecure)" "0"
ok "tls install: nothing kept" "$(ls "$T/drive" | grep -c pumpkin-update)" "0"
mode ok; latest good.tgz 0000000000000000000000000000000000000000000000000000000000000000
ok "bad sha" "$(upd install)" "error: the download didn't match its checksum, try again"
ok "bad sha: nothing kept" "$(ls "$T/drive" | grep -c pumpkin-update)" "0"
latest good.tgz
ok "install" "$(upd install)" "ready 9.9"
ok "install: ok file" "$(cat "$PKG.ok")" "$(sha "$FAKE/srv/good.tgz")"

# the store: the list and an app
printf 'kindle-palmos|x|Tools|1|App.prc|%s|Xapp|desc\n' "$(echo app > "$FAKE/srv/App.prc"; sha "$FAKE/srv/App.prc")" > "$FAKE/srv/index.txt"
mode tls
ok "tls index" "$(ask index)" "error: the server's certificate could not be verified"
ok "tls index: no -k" "$(insecure)" "0"
mode ok
ok "index" "$(ask index)" "ok 1 apps on the shelf"
mode tls
ok "tls app" "$(ask 'get kindle-palmos')" "error: certificate not verified, App.prc not installed"
ok "tls app: no file" "$(ls "$S/dl" 2>/dev/null | wc -l | tr -d ' ')" "0"
mode ok
ok "app" "$(ask 'get kindle-palmos')" "ok kindle-palmos"
kill $HP 2>/dev/null; wait $HP 2>/dev/null

# without tlsget.sh (a package that lacks it): still no -k
start "$T/plain" no-tlsget; mode tls
ok "plain tls" "$(upd check)" "error: certificate not verified, no update"
ok "plain: no -k" "$(insecure)" "0"
kill $HP 2>/dev/null; wait $HP 2>/dev/null

# tlsget.sh: a CA file that fails is followed by the next one and curl's own list, each checked
( PATH=$T/bin:$PATH; echo ca > "$T/ca1"; PUMPKIN_CAFILE="$T/ca1 $T/none"; . "$SRC/tlsget.sh"; mode tls
  vget https://x.example/a "$T/a" -m 5 2>/dev/null; echo "$? $(calls) $(insecure) $(grep -c -- "--cacert $T/ca1" "$FAKE/curl.log")" ) > "$T/out"
ok "vget tries" "$(cat "$T/out")" "60 2 0 1"

# ---- run.sh do_update: a package unpacks whole or not at all
sed -n '/^UPD=/,/^}/p' "$SRC/run.sh" | sed "s#/tmp/#$T/tmp/#g" > "$T/do_update.sh"
real_tar=$(command -v tar)
mkdir -p "$T/badtar"   # a tar that unpacks, then fails (a write error at the end)
printf '#!/bin/sh\ncase "$1" in xzvf) "%s" "$@"; exit 1;; *) exec "%s" "$@";; esac\n' "$real_tar" "$real_tar" > "$T/badtar/tar"
chmod +x "$T/badtar/tar"
update() {  # update PACKAGE [PATH prefix]: run do_update on a drive with an old pumpkin/
  rm -rf "$T/d" "$T/tmp" "$T/ran"; mkdir -p "$T/d/pumpkin/bin" "$T/d/pumpkin/vfs/app_card/PALM/Update" "$T/d/extensions/palmos" "$T/d/extensions/other" "$T/tmp"
  printf 'echo old > "%s/ran"\n' "$T" > "$T/d/pumpkin/run.sh"; echo 1.0 > "$T/d/pumpkin/VERSION"; echo oldbin > "$T/d/pumpkin/bin/tool"
  echo data > "$T/d/pumpkin/vfs/mine"; echo other > "$T/d/extensions/other/x"
  cp "$FAKE/srv/$1" "$T/d/pumpkin-update.tgz"; sha "$T/d/pumpkin-update.tgz" > "$T/d/pumpkin-update.tgz.ok"
  (cd "$T/d/pumpkin" && P=$T/d/pumpkin FIFO=$T/tmp/fifo PATH=${2:+$2:}$PATH; . "$T/do_update.sh"; do_update; echo "returned $?" > "$T/ran") >/dev/null 2>&1
  echo "$(cat "$T/ran") $(cat "$T/d/pumpkin/VERSION") $(cat "$T/d/pumpkin/bin/tool") $(cat "$T/d/pumpkin/vfs/mine") $(cat "$T/d/extensions/other/x")"
}
ok "unpack" "$(update good.tgz)" "new 9.9 newbin data other"
ok "unpack: extension" "$(cat "$T/d/extensions/palmos/menu.json")" "menu"
ok "unpack: only the old copy stays" "$(ls "$T/d" | tr '\n' ' ')" "extensions pumpkin pumpkin-update.old "
head -c 300 "$FAKE/srv/good.tgz" > "$FAKE/srv/cut.tgz"
ok "truncated" "$(update cut.tgz)" "returned 1 1.0 oldbin data other"
ok "truncated: said once" "$(cat "$T/d/pumpkin-update.tgz.failed")" "error: update package damaged, not installed"
# the next session's shelf.sh shows it, though latest.txt still offers 9.9
printf 'version 9.9\nsha256 x\n' > "$T/d/pumpkin/vfs/app_card/PALM/Update/latest"
start "$T/d/pumpkin"; sleep 1
ok "truncated: System shows" "$(cat "$U/state")" "error: update package damaged, not installed"
kill $HP 2>/dev/null; wait $HP 2>/dev/null
ok "truncated: package gone" "$(ls "$T/d" | grep -c pumpkin-update)" "0"
ok "failing tar" "$(update good.tgz "$T/badtar")" "old 1.0 oldbin data other"
ok "failing tar: said once" "$(cat "$T/d/pumpkin-update.tgz.failed")" "error: update could not be unpacked"
ok "failing tar: no temp" "$(ls "$T/d" | grep -c 'pumpkin-update.new')" "0"
grep -q 'update: unpacking failed (tar 1), nothing changed' "$T/d/pumpkin/shelf.log" || { echo "FAIL tar log"; fails=$((fails+1)); }; n=$((n+1))
pkg stray.tgz etc
ok "outside pumpkin/" "$(update stray.tgz)" "returned 1 1.0 oldbin data other"
ok "outside: not written" "$([ -e "$T/d/etc" ] && echo there || echo absent)" "absent"

# ---- rollback.sh: a new version is on trial until Palm OS has run with it
# a package that brings rollback.sh and a changed base app
s=$T/stage-rb; rm -rf "$s"; mkdir -p "$s/pumpkin/bin" "$s/pumpkin/base" "$s/pumpkin/vfs/app_install" "$s/extensions/palmos"
printf 'echo new > "%s/ran"\n' "$T" > "$s/pumpkin/run.sh"; echo 9.9 > "$s/pumpkin/VERSION"; echo newbin > "$s/pumpkin/bin/tool"
cp "$SRC/rollback.sh" "$s/pumpkin/"; echo newapp > "$s/pumpkin/base/System.prc"; echo newapp > "$s/pumpkin/vfs/app_install/System.prc"; echo menu > "$s/extensions/palmos/menu.json"
(cd "$s" && tar czf "$FAKE/srv/rb.tgz" pumpkin extensions)
# install rb.tgz over an old 1.0, then add the old base app to the copy (the test's old drive has none)
rbsetup() { update rb.tgz >/dev/null; mkdir -p "$T/d/pumpkin-update.old/pumpkin/base"; echo oldapp > "$T/d/pumpkin-update.old/pumpkin/base/System.prc"; rm -f "$T/d/pumpkin/vfs/app_install/System.prc"; }
rb() { (cd "$T/d/pumpkin" && . ./rollback.sh && eval "$1"); }
state() { echo "$(cat "$T/d/pumpkin/VERSION") $(cat "$T/d/pumpkin/bin/tool") $(cat "$T/d/pumpkin/vfs/mine") $([ -f "$T/d/pumpkin/update.trial" ] && echo trial || echo settled)"; }
rbsetup
ok "trial starts" "$(cat "$T/d/pumpkin/update.trial")" "9.9 0"
ok "old copy kept" "$(cat "$T/d/pumpkin-update.old/pumpkin/bin/tool") $(cat "$T/d/pumpkin-update.old/pumpkin/VERSION")" "oldbin 1.0"
ok "no data in the copy" "$([ -e "$T/d/pumpkin-update.old/pumpkin/vfs" ] && echo there || echo absent)" "absent"
printf 'x pit stopping\n' > "$T/log.ok"; : > "$T/log.died"
rb 'trial_start; trial_end 0 "'"$T"'/log.died"'
ok "normal end confirms" "$(state)" "9.9 newbin data settled"
ok "confirmed: copy gone" "$([ -e "$T/d/pumpkin-update.old" ] && echo there || echo gone)" "gone"
rbsetup; rb 'trial_start; trial_end 137 "'"$T"'/log.ok"'
ok "killed after stopping confirms" "$(state)" "9.9 newbin data settled"
rbsetup; rb 'trial_start; trial_end 139 "'"$T"'/log.died" && trial_back'
ok "a crash goes back" "$(state)" "1.0 oldbin data settled"
ok "back: old run.sh" "$(cat "$T/d/pumpkin/run.sh")" "$(printf 'echo old > "%s/ran"' "$T")"
ok "back: old app installs again" "$(cat "$T/d/pumpkin/vfs/app_install/System.prc")" "oldapp"
ok "back: said" "$(cat "$T/d/pumpkin-update.tgz.failed")" "error: 9.9 did not start, the version before is back"
rbsetup; ok "hang: first start" "$(rb 'trial_start && echo back || echo run')" "run"
ok "hang: second start" "$(rb 'trial_start && echo back || echo run')" "run"
ok "hang: third goes back" "$(rb 'trial_start && echo back || echo run')" "back"
pkg broken.tgz; printf 'if then\n' > "$T/stage-broken.tgz/pumpkin/run.sh"; (cd "$T/stage-broken.tgz" && tar czf "$FAKE/srv/broken.tgz" pumpkin extensions)
ok "a run.sh that does not parse" "$(update broken.tgz)" "old 1.0 oldbin data other"

# shelf.sh shows the failure run.sh left
mkdir -p "$T/s2"; echo "error: update could not be unpacked" > "$T/pumpkin-update.tgz.failed"
start "$T/s2" ; sleep 1
ok "failed shown" "$(cat "$T/s2/vfs/app_card/PALM/Update/state")" "error: update could not be unpacked"
ok "failed once" "$([ -e "$T/pumpkin-update.tgz.failed" ] && echo there || echo gone)" "gone"
kill $HP 2>/dev/null; wait $HP 2>/dev/null

# ---- audio.sh: the Nextcloud password in curl's config is escaped as accounts.sh does it
A=$(sed -n '/^ncload() {/,/^}/p' "$SRC/audio.sh" | sed "s#/tmp/audio-curl.cfg#$T/audio.cfg#g")
B=$(sed -n '/^authfile() {/p' "$SRC/accounts.sh")
for pw in 'plain' 'a"b' 'back\slash' 'both\"q'; do
  ( NC_USER='me"x'; NC_PASS=$pw; eval "$(printf '%s\n' "$A" | sed -n '/printf .user = /p')"; ) 2>/dev/null
  ( CC=$T/acc.cfg; eval "$B"; authfile 'me"x' "$pw" )
  ok "escape $pw" "$(cat "$T/audio.cfg")" "$(cat "$T/acc.cfg")"
done

[ $fails = 0 ] && echo "update tls: all $n passed" || { echo "update tls: $fails of $n failed"; exit 1; }
