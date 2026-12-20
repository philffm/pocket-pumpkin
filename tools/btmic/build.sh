#!/bin/sh
# Builds btphone and btmusic (static armv7) with the zig compiler from ../../setup.sh.
# usage: build.sh /path/to/btstack   (git clone https://github.com/bluekitchen/btstack;
#        BlueKitchen licence: free for personal, non-commercial use)
set -e
B=${1:?usage: build.sh /path/to/btstack}
cd "$(dirname "$0")"
CC="${ZIGENV:-$HOME/zigenv}/bin/python -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a9 -Os -w -static"
INC="-I. -I$B/src -I$B/src/classic -I$B/platform/posix -I$B/3rd-party/micro-ecc -I$B/3rd-party/rijndael
  -I$B/3rd-party/bluedroid/encoder/include -I$B/3rd-party/bluedroid/decoder/include -I$B/3rd-party/lc3-google/include -I$B/3rd-party/yxml"
CLASSIC="$B/src/classic/sdp_server.c $B/src/classic/sdp_util.c $B/src/classic/btstack_link_key_db_memory.c $B/platform/posix/btstack_run_loop_posix.c"
# btphone: hands-free (the microphone)
$CC -ffunction-sections -Wl,--gc-sections $INC btphone.c "$B"/src/*.c $CLASSIC "$B"/src/classic/hfp.c "$B"/src/classic/hfp_ag.c \
  "$B"/src/classic/hfp_gsm_model.c "$B"/src/classic/rfcomm.c "$B"/src/classic/sdp_client.c "$B"/src/classic/sdp_client_rfcomm.c -lm -o btphone
# btmusic: A2DP (music)
$CC -ffunction-sections -Wl,--gc-sections $INC btmusic.c "$B"/src/*.c $CLASSIC "$B"/src/classic/a2dp.c "$B"/src/classic/a2dp_source.c \
  "$B"/src/classic/hid_host.c "$B"/src/classic/avdtp.c "$B"/src/classic/avdtp_acceptor.c "$B"/src/classic/avdtp_initiator.c "$B"/src/classic/avdtp_util.c \
  "$B"/src/classic/avdtp_source.c "$B"/src/classic/avrcp.c "$B"/src/classic/avrcp_target.c "$B"/src/classic/avrcp_controller.c "$B"/src/classic/sdp_client.c "$B"/src/classic/btstack_sbc_bluedroid.c "$B"/src/classic/btstack_sbc_plc.c \
  "$B"/3rd-party/bluedroid/encoder/srce/*.c "$B"/3rd-party/bluedroid/decoder/srce/*.c -lm -o btmusic
ls -l btphone btmusic
