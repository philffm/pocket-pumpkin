#!/usr/bin/env bash
# Downloads upstream sources into src/ (not tracked in this repo).
# NOTE: PumpkinOS has files that differ only by case; extract it on a case-sensitive filesystem (Linux), not default macOS.
set -e
mkdir -p src
# PumpkinOS at the commit the patch was made against
for r in meepingsnesroms/Mu:HEAD NiLuJe/FBInk:HEAD migueletto/PumpkinOS:8e21469; do
  rev=${r#*:}; r=${r%:*}; n=${r#*/}; mkdir -p "src/$n"
  curl -fsL "https://codeload.github.com/$r/tar.gz/$rev" | tar xz -C "src/$n" --strip-components=1
  echo "fetched $n"
done
