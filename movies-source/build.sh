#!/bin/bash
# Builds src/app/movies.js and movies.wasm: the part of FFmpeg that reads MOV files, for src/app/movie-worker.js. Only needed when
# FFmpeg or reader.c changes; the result is kept in the repository.   build.sh <folder of FFmpeg's source> (with emcc on the PATH)
# FFmpeg 9.0.3: https://codeload.github.com/FFmpeg/FFmpeg/tar.gz/refs/tags/n9.0.3
# SHA-256 of that file: c29fc47a22563cefcb860cdd38c9defbf839d6ea81604229dda95415caca996f
# LGPL 2.1 or later: no --enable-gpl, no --enable-nonfree, no outside encoders.
set -e
H=$(cd "$(dirname "$0")" && pwd); S=$(cd "$1" && pwd); B=${2:-$S/../movies-build}; mkdir -p "$B"; cd "$B"
VIDEO=h264,hevc,prores,prores_raw,qtrle,mjpeg,mjpegb,jpeg2000,png,dnxhd,cfhd,hap,aic,apv,dvvideo,rawvideo,v210,v308,v408,v410,r210,r10k,mpeg4,mpeg1video,mpeg2video,h263,svq1,svq3,cinepak,rpza,smc,eightbps,indeo3,indeo5,msmpeg4v3,vp8,vp9
AUDIO=aac,alac,mp3,mp2,ac3,eac3,opus,flac,vorbis,qdm2,qdmc,mace3,mace6,adpcm_ima_qt,adpcm_ima_wav,adpcm_ms,pcm_alaw,pcm_mulaw,pcm_s8,pcm_u8,pcm_s16le,pcm_s16be,pcm_s24le,pcm_s24be,pcm_s32le,pcm_s32be,pcm_f32le,pcm_f32be,pcm_f64le,pcm_f64be
if [ ! -e ffbuild/config.mak ]; then
  "$S/configure" --cc=emcc --cxx=em++ --ar=emar --ranlib=emranlib --nm=emnm --enable-cross-compile --target-os=none --arch=wasm32 \
    --disable-everything --disable-autodetect --disable-programs --disable-doc --disable-network --disable-pthreads --disable-debug --disable-avdevice --disable-avfilter --disable-runtime-cpudetect \
    --enable-zlib --enable-demuxer=mov,matroska --enable-decoder=$VIDEO,$AUDIO --enable-encoder=aac --enable-muxer=mp4,matroska \
    --enable-parser=h264,hevc,mjpeg,mpeg4video,mpegvideo,mpegaudio,aac,ac3,vp9,opus \
    --extra-cflags="-O3 -msimd128 -sUSE_ZLIB=1" --extra-ldflags="-sUSE_ZLIB=1"
fi
make -j"$(nproc)" > make.log 2>&1 || { tail -30 make.log; exit 1; }
emcc -O3 -msimd128 -I"$S" -I. "$H/reader.c" -Wall -Wno-deprecated-declarations libavformat/libavformat.a libavcodec/libavcodec.a libswscale/libswscale.a libswresample/libswresample.a libavutil/libavutil.a -sUSE_ZLIB=1 \
  -sMODULARIZE=1 -sEXPORT_NAME=Movies -sENVIRONMENT=worker -sDYNAMIC_EXECUTION=0 -sFILESYSTEM=0 -sALLOW_MEMORY_GROWTH=1 -sMAXIMUM_MEMORY=4GB -sINITIAL_MEMORY=64MB -sSTACK_SIZE=2MB \
  -sEXPORTED_RUNTIME_METHODS=HEAPU8,UTF8ToString -sEXPORTED_FUNCTIONS=_malloc,_free -o movies.js
if [ -d "$H/../../src/app" ]; then cp movies.js movies.wasm "$H/../../src/app/"; fi; ls -la "$B/movies.js" "$B/movies.wasm"
