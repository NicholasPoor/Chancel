# The part of Chancel that reads MOV files

Chancel's `movies.wasm` and `movies.js` are built from FFmpeg 9.0.3 (unchanged) and `reader.c`. All of it is under the GNU Lesser General Public License, version 2.1 or later (`COPYING.LGPLv2.1`).
In Chancel's public repository, FFmpeg's complete source is beside this file as `FFmpeg-n9.0.3.tar.gz`.

To build them yourself: unpack FFmpeg, install [emscripten](https://emscripten.org) 7.0.5 and run `./build.sh <folder of FFmpeg>`. The result is `movies.js` and `movies.wasm`.
To use your own build, replace the two files in `src/app` inside Chancel's `app.asar`.
