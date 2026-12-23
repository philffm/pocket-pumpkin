# test of shelf.sh "unstale": database folders Palm OS no longer knows are moved aside, never deleted
#   sh tools/shelf_stale_test.sh
# Runs the helper in a temp folder (no network: nothing but "unstale" is asked, and the update check is off).
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d)
trap 'kill $HP 2>/dev/null; wait $HP 2>/dev/null; rm -rf "$T"' EXIT
fails=0; ok() { if [ "$2" = "$3" ]; then :; else echo "FAIL $1: '$2' != '$3'"; fails=$((fails+1)); fi; }
start() {  # start DIR HOME: shelf.sh in DIR, PUMPKIN_HOME (pumpkin/ on the drive) HOME
  mkdir -p "$1/vfs/app_storage" "$1/vfs/app_card/PALM/Shelf" "$1/vfs/app_card/PALM/Update"
  echo off > "$1/vfs/app_card/PALM/Update/auto"
  cp "$R/pumpkinos-kindle/shelf.sh" "$R/pumpkinos-kindle/pause.sh" "$1/"
  (cd "$1" && PUMPKIN_HOME=$2 SHELF_URL=file:///nonexistent sh ./shelf.sh >/dev/null 2>&1) & HP=$!
  S=$1/vfs/app_card/PALM/Shelf
}
ask() { rm -f "$S/done" "$S/status"; printf '%s\n' "$1" > "$S/request"; i=0
  while [ $i -lt 40 ] && [ ! -f "$S/done" ]; do sleep 0.25; i=$((i+1)); done; head -1 "$S/status" 2>/dev/null; }
db() { mkdir -p "$1/vfs/app_storage/$2"; printf 'ftype=1\ntype=%sappl%s\n' "'" "'" > "$1/vfs/app_storage/$2/header"; echo save > "$1/vfs/app_storage/$2/0000.00"; }

# plain: Palm OS runs from pumpkin/ itself, the folders go to pumpkin/stale
P=$T/pumpkin; start "$P" "$P"
db "$P" Puzzles_50757A7A6C6573; db "$P" Mine_Hunt_4D696E652048756E74; db "$P" Keep_4B656570
ok "move one" "$(ask 'unstale Puzzles_50757A7A6C6573')" "ok unstale 1"
ok "gone" "$([ -e "$P/vfs/app_storage/Puzzles_50757A7A6C6573" ] && echo there || echo gone)" "gone"
ok "kept" "$(cat "$P/stale/Puzzles_50757A7A6C6573/0000.00")" "save"
ok "nothing there" "$(ask 'unstale Puzzles_50757A7A6C6573')" "ok unstale 0"
db "$P" Puzzles_50757A7A6C6573
ok "second, two at once" "$(ask 'unstale Puzzles_50757A7A6C6573 Mine_Hunt_4D696E652048756E74')" "ok unstale 2"
ok "suffix" "$(ls "$P/stale" | tr '\n' ' ')" "Mine_Hunt_4D696E652048756E74 Puzzles_50757A7A6C6573 Puzzles_50757A7A6C6573-1 "
# refused: not a name StoEscapeName makes, a path, a wildcard, hex that doesn't fit the name
mkdir -p "$T/outside"; echo x > "$T/outside/f"
ok "dots" "$(ask 'unstale ../../outside')" "error: 1 old folders could not be moved aside"
ok "slash" "$(ask 'unstale Keep_4B656570/..')" "error: 1 old folders could not be moved aside"
ok "glob" "$(ask 'unstale *')" "error: 1 old folders could not be moved aside"
ok "hex length" "$(ask 'unstale Keep_4B6565')" "error: 1 old folders could not be moved aside"
ok "lowercase hex" "$(ask 'unstale Keep_4b656570')" "error: 1 old folders could not be moved aside"
ok "outside kept" "$(cat "$T/outside/f")" "x"
ok "Keep kept" "$(ls "$P/vfs/app_storage")" "Keep_4B656570"
ln -s "$T/outside" "$P/vfs/app_storage/Link_4C696E6B"
ok "symlink left" "$(ask 'unstale Link_4C696E6B'; [ -L "$P/vfs/app_storage/Link_4C696E6B" ] && echo left)" "ok unstale 0
left"
grep -q "unstale: Puzzles_50757A7A6C6573 moved to" "$P/shelf.log" || { echo "FAIL log"; fails=$((fails+1)); }
kill $HP 2>/dev/null; wait $HP 2>/dev/null

# encrypted: Palm OS runs from a RAM copy, the folder stays in the (sealed) card, not in the clear on the drive
RUN=$T/run; start "$RUN" "$P"
db "$RUN" Puzzles_50757A7A6C6573
ok "vault move" "$(ask 'unstale Puzzles_50757A7A6C6573')" "ok unstale 1"
ok "vault target" "$(cat "$RUN/vfs/app_card/PALM/Shelf/stale/Puzzles_50757A7A6C6573/0000.00")" "save"
ok "not on the drive" "$(ls "$P/stale" | grep -c -- '-2$')" "0"

[ $fails = 0 ] && echo "shelf stale: all passed" || { echo "shelf stale: $fails failed"; exit 1; }
