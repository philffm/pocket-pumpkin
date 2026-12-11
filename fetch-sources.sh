#!/usr/bin/env bash
# Downloads upstream sources into src/ (not tracked in this repo).
# NOTE: PumpkinOS has files that differ only by case; extract it on a case-sensitive filesystem (Linux), not default macOS.
set -e
mkdir -p src
for r in meepingsnesroms/Mu NiLuJe/FBInk migueletto/PumpkinOS; do
  n=${r#*/}; mkdir -p "src/$n"
  curl -sL "https://codeload.github.com/$r/tar.gz/HEAD" | tar xz -C "src/$n" --strip-components=1
  echo "fetched $n"
done
