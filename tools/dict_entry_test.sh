#!/bin/sh
# Dict's openEntry (apps/Dict/dict.c) on the host, under AddressSanitizer: its toShow and openEntry are cut out of
# dict.c as they are and built with small stand-ins for the Palm calls. Crafted pack entries: a normal one (laid out as
# before), '=' sense lines that repeat a stale pronunciation, a run of "Y" lines, a huge "M" count. None may write
# past etext; the long ones end with "...". Needs a C compiler with -fsanitize=address (CC, default cc).
# Run: sh tools/dict_entry_test.sh
S=$(cd "$(dirname "$0")/../apps/Dict" && pwd)/dict.c
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
awk '/^static UInt16 toShow\(/{f=1} f{print} f&&/^}/{exit}' "$S" > "$T/toshow.inc"
awk '/^#define ERESERVE/{print} /^static void openEntry\(/{f=1} f{print} f&&/^}/{exit}' "$S" > "$T/open.inc"
cat > "$T/h.c" <<'EOF'
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char Boolean; typedef unsigned short UInt16; typedef unsigned int UInt32; typedef unsigned char UInt8;
typedef short Int16; typedef short Coord; typedef int Int32;
#define true 1
#define false 0
#define DF_MAXKEY 64
#define KT_MARGIN 10
#define MAXREC 20000
#define vfsOriginBeginning 0
#define V_ENTRY 1
#define StrChr strchr
#define StrLen strlen
#define StrCopy strcpy
#define StrPrintF sprintf
#define StrCompare strcmp
#define StrNCopy strncpy
#define MemMove memmove
#define MemPtrNew malloc
#define MemPtrFree free
static const struct { UInt16 cp; char c; } ipa[] = { { 0x259, '@' } };
static const UInt16 w1252[32];
static Boolean utf8 = 1;
static UInt16 dfNext(const unsigned char *s, UInt16 n, unsigned long *cp) { (void)n; *cp = *s; return 1; }
static const char *entry; static size_t entryLen;
static Boolean open_ = 1, eKept; static UInt32 nIdx = 1, eAt; static int fEnt, curPack = -1; static UInt8 pendingNum, view, popup;
static UInt16 nlines, epage; static Int16 eWiki;
static char *etext, eHead[72], ePron[48], eWord[72];
static struct { char id[8]; } packs[1];
static UInt32 recAt(UInt32 i, char *pre) { (void)i; (void)pre; return 0; }
static UInt32 recEnd(UInt32 i) { (void)i; return (UInt32)entryLen; }
static void VFSFileSeek(int f, int o, UInt32 at) { (void)f; (void)o; (void)at; }
static void VFSFileRead(int f, UInt32 n, char *b, UInt32 *got) { (void)f; memcpy(b, entry, n); *got = n; }
static void keyAt(UInt32 i, char *k) { (void)i; strcpy(k, "key"); }
static const char *nextLine(const char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
static const char *pc[4000]; static int npc;
static void addPiece(const char *s, UInt8 f, Coord x, Coord g) { (void)f; (void)x; (void)g; if (npc < 4000) pc[npc++] = s; nlines++; }
static void paginate(void) {}
static Boolean inWords(const char *w) { (void)w; return 0; }
static Int16 wikiArticle(const char *w) { (void)w; return -1; }
static void historyPush(const char *a, const char *b) { (void)a; (void)b; }
#include "toshow.inc"
#include "open.inc"
int main(int argc, char **argv) {
  int kind = atoi(argv[1]), k, i;
  char *b = malloc(30000), *o = b;
  (void)argc;
  o += sprintf(o, "key") + 1; o += sprintf(o, "word\n");
  if (kind == 0) o += sprintf(o, "=hello\tpr\tworld\nTa translation\nEan example\nNa note\nYsyn, two\n=second\t-\tmore\nM7\n");
  if (kind == 1) { o += sprintf(o, "=\t\n=\tabcdefghijabcdefghijabcdefghijabcdefghijabcdefg\n"); for (k = 0; o - b < 19000; k++) o += sprintf(o, "=\t\n"); }
  if (kind == 2) while (o - b < 19000) o += sprintf(o, "Y\n");
  if (kind == 3) { *o++ = 'M'; memset(o, '9', 5000); o += 5000; *o++ = '\n'; }
  *o = 0; entry = b; entryLen = (size_t)(o - b);
  openEntry(0, 0);
  if (kind == 0) for (i = 0; i < npc; i++) printf("%s|", pc[i]);
  else printf("%d %s", npc > 0, npc ? pc[npc - 1] : "");
  printf("\n");
  return 0;
}
EOF
if ! ${CC:-cc} -g -fsanitize=address -w -I"$T" -o "$T/h" "$T/h.c" 2> "$T/cc.log"; then cat "$T/cc.log"; echo "FAIL build"; exit 1; fi
run() { "$T/h" "$1" 2> "$T/asan$1.log"; }
chk "a normal entry: laid out as before" "$(run 0)" "1. hello world|a translation|an example|Note: a note|Synonyms: syn, two|2. second more|7 more senses are not kept in this pack.|"
chk "a normal entry: nothing written past etext" "$(grep -c AddressSanitizer "$T/asan0.log")" 0
chk "'=' lines that repeat a pronunciation: cut with ..." "$(run 1)" "1 ..."
chk "'=' lines: nothing written past etext" "$(grep -c AddressSanitizer "$T/asan1.log")" 0
chk "a run of Y lines: cut with ..." "$(run 2)" "1 ..."
chk "Y lines: nothing written past etext" "$(grep -c AddressSanitizer "$T/asan2.log")" 0
chk "a huge M count: its first 12 digits" "$(run 3)" "1 999999999999 more senses are not kept in this pack."
chk "M count: nothing written past etext" "$(grep -c AddressSanitizer "$T/asan3.log")" 0
echo "$((n - fail))/$n ok"
[ $fail = 0 ]
