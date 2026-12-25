#!/bin/sh
# The arithmetic of Calc (apps/Calc/calcmath.h) against the C library on this computer: numbers, expressions, units, dates, bases.
#   sh tools/calc_test.sh
set -e
D=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d)
cc -O1 -Wall -Wno-unused-function -I"$D" -o "$T/t" "$D/tools/calc_test.c" -lm
"$T/t"
rm -rf "$T"
