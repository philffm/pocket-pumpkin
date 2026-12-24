#!/bin/sh
# Widget styles (pumpkinos-kindle/libkindle/widgets.h): the same facts, put into one line in the style the config names
# ("clock:words", "weather:number" ...). Compiles widgets.h with a tiny main on this machine and reads the lines it writes.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
mkdir -p "$T/vfs/app_card/PALM/Weather" "$T/vfs/app_card/PALM/Claude" "$T/vfs/app_card/PALM/Widgets"
cat > "$T/t.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include WIDGETS
int main(int argc, char **argv) {
  char buf[200];
  wd_make();
  for (int i = 1; i < argc; i++) {
    snprintf(buf, sizeof(buf), WD_DIR "/lines/%s", argv[i]);
    char l[200]; int n = wd_read(buf, l, sizeof(l)); l[strcspn(l, "\n")] = 0;
    printf("%s=%s\n", argv[i], n < 0 ? "(none)" : l);
  }
  return 0;
}
C
cc -Wall -Wno-unused-function -DWIDGETS="\"$here/pumpkinos-kindle/libkindle/widgets.h\"" -o "$T/t" "$T/t.c"
cd "$T"
now=$(date +%s)
echo "1 9 3 -2 2 $now" > vfs/app_card/PALM/Weather/now   # code temp max min rain-hour fetched
printf 's|Claude Code|needs|0|x\ns|Build bot|running|0|x\ns|Research|idle|0|x\nu|week|64|x\n' > vfs/app_card/PALM/Claude/feed.txt
fail=0
check() { # config-line, id, expected-substring-or-empty-marker
  printf '%s\n' "$1" > vfs/app_card/PALM/Widgets/config
  got=$(./t "$2" | sed "s/^$2=//")
  case "$3" in
    '@none') [ "$got" = "(none)" ] || [ -z "$got" ] && echo "ok   $1 -> $2 empty" || { echo "FAIL $1 -> $2 = '$got' (wanted empty)"; fail=1; } ;;
    '~'*) printf '%s\n' "$got" | grep -Eq "${3#\~}" && echo "ok   $1 -> $2 = $got" || { echo "FAIL $1 -> $2 = '$got' (wanted /${3#\~}/)"; fail=1; } ;;
    *) case "$got" in *"$3"*) echo "ok   $1 -> $2 = $got" ;; *) echo "FAIL $1 -> $2 = '$got' (wanted '$3')"; fail=1 ;; esac ;;
  esac
}
check "session 15 clock" clock ":"
check "session 15 clock:words" clock "~(O'CLOCK|A QUARTER (PAST|TO)|HALF PAST) [A-Z]+  [A-Z]{3} [0-9]+ [A-Z]{3}$"   # the time of the day decides which
check "session 15 clock:part" clock "~^(NIGHT|EARLY MORNING|MORNING|NOON|AFTERNOON|EVENING)  [A-Z]{3} [0-9]+ [A-Z]{3}$"
check "session 15 weather" weather "WEATHER 9 C  3 / -2  RAIN 2 H"
check "session 15 weather:number" weather "9 C"
check "session 15 weather:today" weather "TODAY 9 C  HIGH 3  LOW -2"
check "session 15 weather:matters" weather "WEATHER"
check "session 15 claude" claude "AGENTS 1 NEEDS YOU  USED 64 %"
check "session 15 claude:dots" claude "AGENTS *o-"
check "session 15 claude:number" claude "AGENTS 1"
check "session 15 claude:needs" claude "AGENTS 1 NEEDS YOU"
echo "1 -1 3 -2 -1 $now" > vfs/app_card/PALM/Weather/now   # frost, no rain
check "session 15 weather:matters" weather "WEATHER -1 C"
echo "1 9 12 5 -1 $now" > vfs/app_card/PALM/Weather/now   # mild, no rain
check "session 15 weather:matters" weather "@none"
printf 's|Research|idle|0|x\n' > vfs/app_card/PALM/Claude/feed.txt
check "session 15 claude:needs" claude "@none"
check "session 15 claude:number" claude "@none"
# the id with a style is the id for term.h: wd_config strips it
cat > "$T/c.c" <<'C'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
#include WIDGETS
int main(void) { char ids[WD_N + 2][16]; int every, n = wd_config("session", &every, ids, WD_N + 2); for (int i = 0; i < n; i++) printf("%s ", ids[i]); printf("| %d\n", every); return 0; }
C
cc -Wno-unused-function -DWIDGETS="\"$here/pumpkinos-kindle/libkindle/widgets.h\"" -o "$T/c" "$T/c.c"
echo "session 60 clock:words battery weather:number claude:dots" > vfs/app_card/PALM/Widgets/config
[ "$(./c)" = "clock battery weather claude | 60" ] && echo "ok   wd_config strips the style" || { echo "FAIL wd_config: $(./c)"; fail=1; }
[ $fail = 0 ] && echo "all ok" || exit 1
