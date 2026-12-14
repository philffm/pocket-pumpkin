#!/bin/sh
# The ffmpeg that audio.sh downloads as ffmpeg2: decoders for music, volume and tone filters, raw PCM out.
# Static (musl) for the Kindle's armv7, cross-compiled with zig. Needs zig in $ZIGENV (./setup.sh), make, curl.
#   sh tools/audio/build-ffmpeg.sh [workdir]   -> <workdir>/ffmpeg2-armhf.gz
set -e
W=${1:-$HOME/ffm}
ZIG="${ZIGENV:-$HOME/zigenv}/bin/python -m ziglang"
mkdir -p "$W/bin" && cd "$W"
printf '#!/bin/sh\nexec %s cc -target arm-linux-musleabihf -mcpu=cortex_a7 "$@"\n' "$ZIG" > bin/cc
printf '#!/bin/sh\nexec %s ar "$@"\n' "$ZIG" > bin/ar
printf '#!/bin/sh\nexec %s ranlib "$@"\n' "$ZIG" > bin/ranlib
chmod +x bin/*
[ -f ffmpeg.tgz ] || curl -fsSL -o ffmpeg.tgz https://github.com/FFmpeg/FFmpeg/archive/refs/tags/n7.1.tar.gz
rm -rf src && mkdir src && tar xzf ffmpeg.tgz -C src --strip-components=1
cd src
./configure --enable-cross-compile --arch=arm --target-os=linux --cc="$W/bin/cc" --ar="$W/bin/ar" --ranlib="$W/bin/ranlib" \
  --strip=true --enable-static --disable-shared --extra-ldflags="-static -s" --disable-everything --disable-doc --disable-ffplay --disable-ffprobe \
  --disable-network --disable-autodetect --disable-debug --enable-ffmpeg --enable-small \
  --enable-decoder=mp3,mp3float,aac,aac_latm,vorbis,opus,flac,alac,pcm_s16le,pcm_s24le \
  --enable-demuxer=mp3,aac,ogg,flac,mov,wav,matroska --enable-parser=mpegaudio,aac,aac_latm,vorbis,opus,flac \
  --enable-protocol=file,pipe --enable-muxer=wav,pcm_s16le --enable-encoder=pcm_s16le \
  --enable-filter=aresample,volume,aformat,anull,atempo,afade,bass,treble,equalizer,highpass --enable-swresample
make -j"$(nproc)"
gzip -9 -c ffmpeg_g > "$W/ffmpeg2-armhf.gz"
ls -l "$W/ffmpeg2-armhf.gz"
