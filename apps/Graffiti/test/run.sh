#!/bin/sh
# Feeds every stroke in ../glyphs.h through PumpkinOS's own recognizer (libpumpkin/grail.c) and checks the character.
# usage: sh run.sh /path/to/PumpkinOS/src      (needs a C compiler; nothing is installed or written outside this folder)
set -e
SRC=${1:?usage: sh run.sh /path/to/PumpkinOS/src}
here=$(cd "$(dirname "$0")" && pwd)
out=$(mktemp -d)
{
  printf '#include <stdint.h>\n#include <math.h>\n#include <string.h>\n#include <stdio.h>\n'
  printf 'typedef struct {int x,y;} PointType;\n#define sys_sqrt sqrt\n#define sys_fabs fabs\n#define sys_strcmp strcmp\n'
  printf '#define debug(...) ((void)0)\nvoid grail_draw_stroke(int a,int b,int c,int d,int e){}\n'
  grep -v -E '^#include (<PalmOS.h>|"sys.h"|"debug.h")' "$SRC/libpumpkin/grail.c"
} > "$out/grail_host.c"
cp "$here/test_grail.c" "$out/test_grail.c"
cp "$here/../glyphs.h" "$out/glyphs.h"
sed -i.bak 's|#include "../glyphs.h"|#include "glyphs.h"|' "$out/test_grail.c"
cc -O1 -I"$SRC/libpumpkin" -o "$out/test_grail" "$out/test_grail.c" -lm
"$out/test_grail"
