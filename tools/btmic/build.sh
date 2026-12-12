#!/bin/sh
# Builds btphone (static armv7) with the zig compiler from ../../setup.sh.
# usage: build.sh /path/to/btstack   (git clone https://github.com/bluekitchen/btstack;
#        BlueKitchen licence: free for personal, non-commercial use)
set -e
B=${1:?usage: build.sh /path/to/btstack}
cd "$(dirname "$0")"
"${ZIGENV:-$HOME/zigenv}/bin/python" -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a9 -Os -w -static \
  -ffunction-sections -Wl,--gc-sections \
  -I. -I"$B/src" -I"$B/src/classic" -I"$B/platform/posix" -I"$B/3rd-party/micro-ecc" -I"$B/3rd-party/rijndael" \
  -I"$B/3rd-party/bluedroid/encoder/include" -I"$B/3rd-party/bluedroid/decoder/include" \
  -I"$B/3rd-party/lc3-google/include" -I"$B/3rd-party/yxml" \
  btphone.c "$B"/src/*.c "$B"/src/classic/hfp.c "$B"/src/classic/hfp_ag.c "$B"/src/classic/hfp_gsm_model.c \
  "$B"/src/classic/rfcomm.c "$B"/src/classic/sdp_server.c "$B"/src/classic/sdp_util.c "$B"/src/classic/sdp_client.c \
  "$B"/src/classic/sdp_client_rfcomm.c "$B"/src/classic/btstack_link_key_db_memory.c \
  "$B"/platform/posix/btstack_run_loop_posix.c -lm -o btphone
ls -l btphone
