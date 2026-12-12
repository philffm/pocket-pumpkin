# Helpers fetched on demand

`audio.sh` downloads these on first use into `pumpkin/audio/` and checks them against `SHA256SUMS`.

## ffmpeg-armhf.gz

FFmpeg 7.1 (tag n7.1, https://github.com/FFmpeg/FFmpeg), LGPL-2.1-or-later, built static for the Kindle
(arm-kindlehf toolchain) with only what playing music needs: decoders mp3, aac, vorbis, opus, flac, alac, pcm;
demuxers mp3, aac, ogg, flac, mov/m4a, wav, matroska; filters volume, aresample, atempo, afade; output raw PCM.
No GPL or non-free parts. Configure line:

```
./configure --enable-cross-compile --arch=arm --cpu=cortex-a7 --target-os=linux --cross-prefix=arm-kindlehf-linux-gnueabihf-
 --enable-static --disable-shared --extra-ldflags=-static --disable-everything --disable-doc --disable-ffplay --disable-ffprobe
 --disable-network --disable-autodetect --disable-debug --enable-ffmpeg --enable-small
 --enable-decoder=mp3,mp3float,aac,aac_latm,vorbis,opus,flac,alac,pcm_s16le,pcm_s24le
 --enable-demuxer=mp3,aac,ogg,flac,mov,wav,matroska --enable-parser=mpegaudio,aac,aac_latm,vorbis,opus,flac
 --enable-protocol=file,pipe --enable-muxer=wav,pcm_s16le --enable-encoder=pcm_s16le
 --enable-filter=aresample,volume,aformat,anull,atempo,afade --enable-swresample
```

The source is the unchanged FFmpeg n7.1 tree at the address above.
