#!/bin/bash
# Builds store/bin/baresip2-armhf.gz, the SIP program behind the Phone app: a static armv7 (musl) binary.
# Run on Linux with cmake, autoconf, automake, libtool, curl and zig ("pip install ziglang" in ~/zigenv):
#   tools/phone/build-baresip.sh [work folder, default ~/voip]      -> <work folder>/baresip2-armhf.gz
set -eu
W=${1:-$HOME/voip}
ZIG="${ZIGENV:-$HOME/zigenv}/bin/python -m ziglang"
P=$W/out
J=$(nproc)
mkdir -p "$W/dl" "$W/src" "$W/bin" "$P/lib" "$P/include"

get() {  # get NAME URL: download and unpack once into src/NAME
  [ -s "$W/dl/$1.tar.gz" ] || curl -fsSL -o "$W/dl/$1.tar.gz" "$2"
  [ -d "$W/src/$1" ] || { mkdir "$W/src/$1"; tar xzf "$W/dl/$1.tar.gz" -C "$W/src/$1" --strip-components=1; }
}
get baresip https://github.com/baresip/baresip/archive/refs/tags/v4.14.0.tar.gz
get re      https://github.com/baresip/re/archive/refs/tags/v4.14.0.tar.gz
get openssl https://github.com/openssl/openssl/releases/download/openssl-3.0.15/openssl-3.0.15.tar.gz
get alsa    https://github.com/alsa-project/alsa-lib/archive/refs/tags/v1.2.14.tar.gz
get spandsp https://github.com/freeswitch/spandsp/archive/51c5f417b1a9b9375a1b9c53ad7b78180de37611.tar.gz

tool() { printf '#!/bin/sh\nexec %s %s "$@"\n' "$ZIG" "$1" > "$W/bin/$2"; chmod +x "$W/bin/$2"; }
tool "cc -target arm-linux-musleabihf -mcpu=cortex_a7 -fno-sanitize=undefined" cc
tool "c++ -target arm-linux-musleabihf -mcpu=cortex_a7 -fno-sanitize=undefined" c++   # libre only tests atomics with it
tool ar ar
tool ranlib ranlib
export CC=$W/bin/cc AR=$W/bin/ar RANLIB=$W/bin/ranlib

if [ ! -f "$P/lib/libssl.a" ]; then
  echo "== openssl"; cd "$W/src/openssl"
  ./Configure linux-armv4 no-shared no-tests no-asm --prefix="$P" --libdir=lib --openssldir=/etc/ssl > "$W/openssl.log" 2>&1
  make -j"$J" build_libs >> "$W/openssl.log" 2>&1
  make install_dev >> "$W/openssl.log" 2>&1
fi

if [ ! -f "$P/lib/libasound.a" ]; then
  echo "== alsa-lib"; cd "$W/src/alsa"
  { [ -x configure ] || autoreconf -fi; } > "$W/alsa.log" 2>&1
  ./configure --host=arm-linux-musleabihf --disable-shared --enable-static --without-libdl --disable-python \
    --with-configdir=/usr/share/alsa >> "$W/alsa.log" 2>&1
  make -j"$J" -C include >> "$W/alsa.log" 2>&1
  make -j"$J" -C src >> "$W/alsa.log" 2>&1
  cp src/.libs/libasound.a "$P/lib/"
  mkdir -p "$P/include/alsa"; cp -rL include/*.h "$P/include/alsa/"; cp -rL include/sound "$P/include/alsa/" 2>/dev/null || true
fi

# baresip's G.722 module only needs spandsp's G.722 codec, so that is all that is built of spandsp
if [ ! -f "$P/lib/libspandsp.a" ]; then
  echo "== spandsp (G.722 only)"; S=$W/src/spandsp/src; B=$W/spandsp-g722; mkdir -p "$B" "$P/include/spandsp/private"
  # musl has the float maths spandsp's floating_fudge.h would otherwise define itself
  { printf '#define HAVE_STDBOOL_H 1\n#define HAVE_MATH_H 1\n'
    grep -ohE 'HAVE_[A-Z0-9_]+F\b' "$S/floating_fudge.h" | sort -u | sed 's/.*/#define & 1/'; } > "$B/config.h"
  cat > "$P/include/spandsp.h" <<'EOF'
/* the part of spandsp.h that G.722 needs */
#include <stdlib.h>
#include <inttypes.h>
#include <string.h>
#include <stdbool.h>
#include <spandsp/telephony.h>
#include <spandsp/alloc.h>
#include <spandsp/g722.h>
#include <spandsp/private/g722.h>
EOF
  for h in telephony alloc fast_convert saturated vector_int g722; do cp "$S/spandsp/$h.h" "$P/include/spandsp/"; done
  cp "$S/spandsp/private/g722.h" "$P/include/spandsp/private/"
  for f in g722 alloc vector_int; do
    $CC -O2 -DHAVE_CONFIG_H -I"$B" -I"$S" -I"$P/include" -c "$S/$f.c" -o "$B/$f.o"
  done
  $AR rcs "$P/lib/libspandsp.a" "$B"/g722.o "$B"/alloc.o "$B"/vector_int.o
fi

cat > "$W/toolchain.cmake" <<EOF
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER $W/bin/cc)
set(CMAKE_CXX_COMPILER $W/bin/c++)
set(CMAKE_AR $W/bin/ar)
set(CMAKE_RANLIB $W/bin/ranlib)
set(CMAKE_FIND_ROOT_PATH $P $W/src)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
EOF
COMMON="-DCMAKE_TOOLCHAIN_FILE=$W/toolchain.cmake -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR=$P -DOPENSSL_USE_STATIC_LIBS=TRUE"

echo "== libre"; cd "$W/src/re"
cmake -B build $COMMON > "$W/re.log" 2>&1
cmake --build build -j"$J" --target re >> "$W/re.log" 2>&1

echo "== baresip"; cd "$W/src/baresip"
cmake -B build $COMMON -DSTATIC=ON "-DCMAKE_EXE_LINKER_FLAGS=-static -s" \
  -DRE_LIBRARY="$W/src/re/build/libre.a" -DRE_INCLUDE_DIR="$W/src/re/include" -Dre_DIR="$W/src/re/cmake" \
  -DSPANDSP_INCLUDE_DIR="$P/include" -DSPANDSP_LIBRARY="$P/lib/libspandsp.a" \
  -DALSA_INCLUDE_DIR="$P/include" -DALSA_LIBRARY="$P/lib/libasound.a" \
  "-DMODULES=account;alsa;aufile;auconv;auresamp;ausine;contact;ctrl_tcp;g711;g722;ice;l16;menu;stdio;stun;turn;srtp" \
  > "$W/baresip.log" 2>&1
cmake --build build -j"$J" --target baresip_exe >> "$W/baresip.log" 2>&1 || cmake --build build -j"$J" >> "$W/baresip.log" 2>&1

B=$(find build -maxdepth 2 -type f -name baresip -perm -u+x | head -1)
cp "$B" "$W/baresip2"
gzip -9nc "$W/baresip2" > "$W/baresip2-armhf.gz"
ls -l "$W/baresip2" "$W/baresip2-armhf.gz"
