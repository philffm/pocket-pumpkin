#!/bin/bash
# The whole path of kaivo.sh against the mock server, for the three stores, and against a place the extension made.
#   bash tools/kaivo-mock/test.sh HELPERDIR [EXTPLACE]
# HELPERDIR: a copy of kaivo.sh, kaivo.lua, syncconf.sh, pause.sh, lib/, kaivo-dec.c (built here with gcc).
# EXTPLACE: optional, the output of the Kaivou repo's koreader/tests/make-place.mjs (snap1, snap2), made by the extension's
# own sync engine with the passphrase "orbit lemon tunnel paper river cloud". Test data only.
set -u
H=$(cd "$1" && pwd); EXT=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
W=$(mktemp -d /tmp/kvtest.XXXX); PORT=8790; PORT2=8791
pass=0; failn=0
ok() { echo "PASS $*"; pass=$((pass + 1)); }
bad() { echo "FAIL $*"; failn=$((failn + 1)); }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
cleanup() { kill $S1 $S2 2>/dev/null; rm -rf "$W"; }
trap cleanup EXIT

gcc -O2 -Wall -Wextra -o "$H/kaivo-dec" "$H/kaivo-dec.c" || exit 1
"$H/kaivo-dec" selftest > "$W/selftest.txt"; rc=$?
cat "$W/selftest.txt"; check "kaivo-dec selftest" "[ $rc = 0 ]"

mkdir -p "$W/storage" "$W/storage2"
python3 "$HERE/make_place.py" "$W/storage/kaivo-sync" > /dev/null
EXPECTED=$(python3 -c "import json;print(' '.join(json.load(open('$W/storage/kaivo-sync.expected.json'))['max6']))")
rm -f "$W/storage/kaivo-sync.expected.json"
python3 "$HERE/serve.py" "$W/storage" $PORT 2> "$W/server.log" & S1=$!
python3 "$HERE/serve.py" "$W/storage" $PORT2 --no-batch 2> "$W/server2.log" & S2=$!
for i in $(seq 50); do curl -s -o /dev/null "http://127.0.0.1:$PORT/stats" && curl -s -o /dev/null "http://127.0.0.1:$PORT2/stats" && break; sleep 0.1; done
stat_of() { curl -s "http://127.0.0.1:$1/stats" | python3 -c "import json,sys;print(json.load(sys.stdin)['$2'])"; }

# one Kindle: an accounts folder, the Palm card folder, documents
kindle() {   # kindle NAME STORE URL USER PASS [extra lines]
  K="$W/k-$1"; rm -rf "$K"; mkdir -p "$K/acc" "$K/card" "$K/docs"; chmod 700 "$K/acc"
  local store=$2 url=$3 user=$4 pw=$5; shift 5
  ( umask 077; { echo "SYNC_NAME='Kaivou'"; echo "SYNC_KIND='kaivou'"; echo "SYNC_URL='$url'"; echo "SYNC_USER='$user'"
    echo "SYNC_PASS='$pw'"; echo "SYNC_USES='readlater'"; echo "ACC_STORE='$store'"; for x in "$@"; do echo "$x"; done; } > "$K/acc/kaivou.conf" )
}
run() { ( cd "$H" && ACC_DIR="$K/acc" RLDIR="$K/card" RLROOT="$K/docs" KV_MAX=${KV_MAX:-6} PAUSESLEEP=1 sh ./kaivo.sh once ); cat "$K/card/status"; }
givepass() { ( umask 077; printf '%s\n' "$1" > "$K/card/pass" ); }
files() { ls "$K/docs/ReadLater" 2>/dev/null | sed 's/^kv-//; s/\.html$//' | sort | tr '\n' ' '; }
want() { echo "$@" | tr ' ' '\n' | sed '/^$/d' | sort | tr '\n' ' '; }

for store in cloud webdav s3; do
  case $store in
    cloud) kindle $store cloud "http://127.0.0.1:$PORT" "" "test-token"; getstat=cloud_file;;
    webdav) kindle $store webdav "http://127.0.0.1:$PORT/dav" "reader" "dav pass/ü"; getstat=dav_get;;
    s3) kindle $store s3 "http://127.0.0.1:$PORT/s3" "AKTEST" "s3/secret+key" "ACC_BUCKET='lib'" "ACC_REGION='test-1'"; getstat=s3_get;;
  esac
  st=$(run); check "$store: no key, no pass -> needpass ($st)" "[ '$st' = needpass ]"
  givepass "ocean pilot garden moment silver"
  st=$(run); check "$store: wrong passphrase refused ($st)" "[ '$st' = 'error: the passphrase does not open the library' ]"
  check "$store: pass file deleted after a wrong passphrase" "[ ! -e '$K/card/pass' ]"
  check "$store: no key file after a wrong passphrase" "[ ! -e '$K/acc/kaivo.key' ]"
  givepass "Ocean-Pilot GARDEN, moment silver-window"
  st=$(run); check "$store: right passphrase in another spelling ($st)" "[ '$st' = 'ok 6 new' ]"
  check "$store: pass file deleted" "[ ! -e '$K/card/pass' ]"
  check "$store: key file mode 600" "[ \"\$(stat -c %a '$K/acc/kaivo.key')\" = 600 ]"
  check "$store: the newest 6 unread, unarchived articles [$(files)]" "[ '$(files)' = '$(want $EXPECTED)' ]"
  f="$K/docs/ReadLater/kv-m-new.html"
  check "$store: no script, handler, style, iframe, data image or javascript link" "! grep -qiE '<script|onclick|<style|<iframe|data:image|javascript:|style=' '$f'"
  check "$store: image description, summary, good link, escaped title, UTF-8 kept" "grep -q '\[A tide chart\]' '$f' && grep -q 'Tides follow the moon' '$f' && grep -q 'href=\"https://tides.example/more\"' '$f' && grep -q 'Tides &lt;of&gt; the North Sea' '$f' && grep -q 'Grüße aus dem Hafen 🌊' '$f'"
  check "$store: summary-only article says so" "grep -q 'Only the summary was saved' '$K/docs/ReadLater/kv-m-summary.html'"
  check "$store: swapped record refused (log)" "grep -q 'name does not match its record' '$H/kaivo.log'"
  before=$(stat_of $PORT $getstat); bb=$(stat_of $PORT cloud_files)
  st=$(run); after=$(stat_of $PORT $getstat); ba=$(stat_of $PORT cloud_files)
  # fetched again: meta.json, and the damaged and the swapped file (never taken, so tried at every sync, as the plugin does)
  check "$store: second sync: nothing new ($st), only meta.json and the 2 refused files again ($((after - before)) gets, $((ba - bb)) batches)" "[ '$st' = 'ok 0 new' ] && [ $((after - before + ba - bb)) -le 3 ]"
  rm "$K/docs/ReadLater/kv-m-old5.html"; echo '<html>mine</html>' > "$K/docs/ReadLater/kv-m-null-read.html"
  st=$(run); check "$store: a deleted file comes back, an existing one is left alone ($st)" "[ '$st' = 'ok 1 new' ] && grep -q mine '$K/docs/ReadLater/kv-m-null-read.html' && [ -f '$K/docs/ReadLater/kv-m-old5.html' ]"
  st=$(KV_MAX=8 run); check "$store: a larger limit brings the next ones ($st) [$(files)]" "[ '$st' = 'ok 2 new' ]"
  check "$store: nothing secret in the log" "! grep -qiE 'ocean|pilot|test-token|dav pass|secret\+key' '$H/kaivo.log' '$K/acc/kaivo.state'"
  mv "$H/kaivo.log" "$W/kaivo-$store.log"
done

# byPhil Cloud without batch requests (an older server): one by one
kindle nobatch cloud "http://127.0.0.1:$PORT2" "" "test-token"
givepass "ocean pilot garden moment silver window"
st=$(run); check "cloud without batches: ($st)" "[ '$st' = 'ok 6 new' ] && [ \$(stat_of $PORT2 cloud_file) -ge 10 ]"
# the session ran out
kindle expired cloud "http://127.0.0.1:$PORT" "" "old-token"
st=$(run); check "cloud: a token the server refuses ($st)" "case '$st' in *'sign in again'*) true;; *) false;; esac"
# plain http to anywhere but this machine: the token is not sent
kindle insecure cloud "http://api.example.com" "" "test-token"
st=$(run); check "cloud: http to another host refused ($st)" "[ '$st' = 'error: byPhil Cloud needs https' ]"
# no Kaivou account
K="$W/k-none"; mkdir -p "$K/acc" "$K/card" "$K/docs"; givepass "x"
st=$(run); check "no account -> setup, pass deleted ($st)" "[ '$st' = setup ] && [ ! -e '$K/card/pass' ]"

# a library of a real size: 600 more records and 3 articles of 0.7 to 2 MB; /tmp and the memory must stay small
mkdir -p "$W/storage3"; python3 "$HERE/make_place.py" "$W/storage3/kaivo-sync" --bulk 300 --big 3 > /dev/null; rm -f "$W/storage3/kaivo-sync.expected.json"
python3 "$HERE/serve.py" "$W/storage3" 8792 2> "$W/server4.log" & S3=$!
for i in $(seq 50); do curl -s -o /dev/null "http://127.0.0.1:8792/stats" && break; sleep 0.1; done
for store in cloud webdav; do
  [ $store = cloud ] && kindle scale-$store cloud "http://127.0.0.1:8792" "" "test-token"
  [ $store = webdav ] && kindle scale-$store webdav "http://127.0.0.1:8792/dav" "reader" "dav pass/ü"
  givepass "ocean pilot garden moment silver window"
  ( peak=0; rss=0; while [ ! -e "$W/stop" ]; do
      t=$(du -sk /tmp/kaivo.* 2>/dev/null | awk '{s+=$1} END {print s+0}'); [ "$t" -gt $peak ] && peak=$t
      r=$(ps -C lua -o rss= 2>/dev/null | sort -n | tail -1); r=${r:-0}; [ "$r" -gt $rss ] && rss=$r
      echo "$peak $rss" > "$W/peak"; sleep 0.05; done ) & MON=$!
  t0=$(date +%s.%N); st=$(KV_MAX=40 run); t1=$(date +%s.%N); touch "$W/stop"; wait $MON; rm -f "$W/stop"
  read peak rss < "$W/peak"
  n=$(ls "$K/docs/ReadLater" | wc -l); big=$(du -k "$K/docs/ReadLater/kv-big-2.html" | cut -f1)
  echo "   scale over $store: $(ls "$W/storage3/kaivo-sync/r" | wc -l) records, $(du -sk "$W/storage3/kaivo-sync/r" | cut -f1) KB; $(echo "$t1 - $t0" | bc) s on the VM; peak /tmp $peak KB; peak lua RSS $rss KB"
  # /tmp holds at most one piece (1 MB) or one large file with its JSON: below 3 times the largest file and 1 MB
  largest=$(ls -s "$W/storage3/kaivo-sync/r" | awk 'NR > 1 && $1 > m {m = $1} END {print m + 0}'); lim=$((largest * 3 + 1024))
  check "scale over $store: ($st), 40 files, the big ones without their image ($big KB), /tmp below $lim KB (largest file $largest KB), lua below 40 MB" "[ '$st' = 'ok 40 new' ] && [ $n = 40 ] && [ $big -lt 8 ] && [ $peak -lt $lim ] && [ $rss -lt 40960 ] && grep -q 'Big picture 2' '$K/docs/ReadLater/kv-big-2.html'"
  st=$(KV_MAX=40 run); check "scale over $store: second sync ($st)" "[ '$st' = 'ok 0 new' ]"
  mv "$H/kaivo.log" "$W/kaivo-scale-$store.log"
done
kill $S3

# a place made by the extension's own sync engine (koreader/tests/make-place.mjs), in the old folder name aish-sync
if [ -n "$EXT" ] && [ -d "$EXT/snap1" ]; then
  python3 - "$EXT/snap2" "$H/kaivo-dec" "$W" <<'PY'
import base64, gzip, hashlib, hmac, json, os, subprocess, sys
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
d, dec, w = sys.argv[1:]
m = json.load(open(d + "/meta.json"))
subprocess.run([dec, "key", m["salt"], str(m["iterations"]), w + "/ext.key", m["check"]], input=b"orbit lemon tunnel paper river cloud\n", check=True)
mk = hashlib.pbkdf2_hmac("sha256", b"orbit lemon tunnel paper river cloud", base64.b64decode(m["salt"]), m["iterations"])
prk = hmac.new(b"\0" * 32, mk, "sha256").digest(); enc = hmac.new(prk, b"aish-sync-enc-v1\1", "sha256").digest()
n = 0
for f in sorted(os.listdir(d + "/r")):
    b = open(d + "/r/" + f, "rb").read()
    mine = subprocess.run([dec, "open", w + "/ext.key", d + "/r/" + f], capture_output=True, check=True).stdout
    assert mine == AESGCM(enc).decrypt(b[1:13], b[13:], None), f
    key = json.loads(gzip.decompress(mine))["key"]
    assert subprocess.run([dec, "name", w + "/ext.key", key], capture_output=True, check=True).stdout.decode().strip() == f, key
    n += 1
print("extension place: %d records byte-identical to OpenSSL, names match" % n)
PY
  check "extension place: kaivo-dec agrees with OpenSSL on every record" "[ $? = 0 ]"
  cp -r "$EXT/snap1" "$W/storage2/aish-sync"
  kill $S2; python3 "$HERE/serve.py" "$W/storage2" $PORT2 2> "$W/server3.log" & S2=$!
  for i in $(seq 50); do curl -s -o /dev/null "http://127.0.0.1:$PORT2/stats" && break; sleep 0.1; done
  for store in cloud webdav; do
    [ $store = cloud ] && kindle ext-$store cloud "http://127.0.0.1:$PORT2" "" "test-token"
    [ $store = webdav ] && kindle ext-$store webdav "http://127.0.0.1:$PORT2/dav" "reader" "dav pass/ü"
    rm -rf "$W/storage2/aish-sync"; cp -r "$EXT/snap1" "$W/storage2/aish-sync"
    givepass "Orbit-Lemon-Tunnel-Paper-River-Cloud"
    st=$(run); check "extension place over $store (aish-sync, snap1): ($st) [$(files)]" "[ '$st' = 'ok 3 new' ] && [ '$(files)' = 'k-a1 k-a2 k-a3 ' ]"
    check "extension place: article text and summary" "grep -q 'During slow-wave sleep' '$K/docs/ReadLater/kv-k-a1.html' && grep -q 'Sleep consolidates memory' '$K/docs/ReadLater/kv-k-a1.html' && grep -q '\[A tiny chart\]' '$K/docs/ReadLater/kv-k-a1.html'"
    rm -rf "$W/storage2/aish-sync"; cp -r "$EXT/snap2" "$W/storage2/aish-sync"
    g0=$(stat_of $PORT2 ${store/webdav/dav}_get 2>/dev/null || echo 0); [ $store = cloud ] && g0=$(( $(stat_of $PORT2 cloud_file) + $(stat_of $PORT2 cloud_files) ))
    st=$(run)
    g1=$(stat_of $PORT2 ${store/webdav/dav}_get 2>/dev/null || echo 0); [ $store = cloud ] && g1=$(( $(stat_of $PORT2 cloud_file) + $(stat_of $PORT2 cloud_files) ))
    changed=0; for f in "$EXT/snap2/r/"*; do cmp -s "$f" "$EXT/snap1/r/$(basename "$f")" || changed=$((changed + 1)); done
    # meta.json twice (kaivo-sync/ is looked in first: 404), then webdav: one GET per changed file; cloud: one batch request
    if [ $store = webdav ]; then want_req=$((changed + 2)); else want_req=3; fi
    check "extension place, after the browser changed it (snap2): ($st), $((g1 - g0)) requests, $changed files changed" "[ '$st' = 'ok 0 new' ] && [ $((g1 - g0)) = $want_req ]"
    mv "$H/kaivo.log" "$W/kaivo-ext-$store.log"
  done
fi
grep -q 'sigv4 mismatch' "$W/server.log" && bad "S3 signature mismatches in the server log" || ok "every S3 request was signed correctly ($(stat_of $PORT sigv4_portless 2>/dev/null || echo 0) signed without the port: old curl)"
echo "== $pass passed, $failn failed"
[ $failn = 0 ]
