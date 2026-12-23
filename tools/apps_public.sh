#!/bin/sh
# apps_public.sh: the list of public app databases for "Apps on the drive" (APPS_PUBLIC in pumpkinos-kindle/vault/vault.sh,
# docs/ENCRYPTION.md). Prints the folder name PumpkinOS gives each app database (StoEscapeName: the name from the first
# 32 bytes of the .prc, see vault_prc_esc) for every .prc of type 'appl' that anybody can get: the base package
# (vfs/app_install and bundled/ in dist/pumpkin-kindle-armhf.tar.gz) and Shelf's store/apps. Sorted, one line.
#   sh tools/apps_public.sh            print the list
#   sh tools/apps_public.sh FILE...    only these .prc files
# After a new app in store/apps or the package: paste the line into APPS_PUBLIC (tools/vault_apps_test.sh checks it).
R=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
if [ $# = 0 ]; then
  mkdir -p "$W/pkg"
  tar xzf "$R/dist/pumpkin-kindle-armhf.tar.gz" -C "$W/pkg" pumpkin/vfs/app_install pumpkin/bundled 2>/dev/null
  set -- "$W"/pkg/pumpkin/vfs/app_install/*.prc "$W"/pkg/pumpkin/bundled/*.prc "$R"/store/apps/*.prc
fi
. "$R/pumpkinos-kindle/vault/vault.sh" 2>/dev/null   # (only for vault_prc_esc; it sets a few variables, starts nothing)
for f in "$@"; do
  [ -f "$f" ] || continue
  [ "$(dd if="$f" bs=1 skip=60 count=4 2>/dev/null)" = appl ] || continue
  vault_prc_esc "$f"
done | sort -u | tr '\n' ' ' | sed 's/ $//'
echo
