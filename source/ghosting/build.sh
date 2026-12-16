#!/bin/sh
# Builds everything on Linux: tests, Windows exe, portable zip, installer, web version and Android APK.
# Needs: gcc, gcc-mingw-w64-x86-64, nsis, zip
# Web/Android (optional): clang, lld, wasi-libc, libclang-rt-dev-wasm32, python3, plus the tools listed in android/build_apk.sh
set -e
cd "$(dirname "$0")"
VER=2.0.1
mkdir -p dist
# 1. tests: every room must be beatable, every room code must survive a round trip
gcc -O2 -Wall -DTEST -Isrc src/plat_test.c src/audio.c -o dist/ghosting_test
./dist/ghosting_test tests/solutions.txt
./dist/ghosting_test -codes > /dev/null
# 2. Windows
x86_64-w64-mingw32-windres src/ghosting.rc -O coff -o dist/ghosting.res
x86_64-w64-mingw32-gcc -O2 -Wall -s -mwindows -static -Isrc src/game.c src/audio.c src/plat_win32.c dist/ghosting.res -lwinmm -o dist/ghosting.exe
rm -f dist/ghosting.res dist/Ghosting-$VER-windows.zip
zip -j -q dist/Ghosting-$VER-windows.zip dist/ghosting.exe README.md LICENSE
makensis -V2 installer/ghosting.nsi
# 3. web version (single HTML file) and Android APK
if command -v clang >/dev/null && [ -f /usr/lib/wasm32-wasi/libc.a ]; then
  clang --target=wasm32-wasi --sysroot=/usr -O2 -Wall -mexec-model=reactor -Wl,--strip-all -Isrc \
    -o dist/ghosting.wasm src/game.c src/audio.c src/plat_wasm.c
  python3 web/make_html.py web/shell.html dist/ghosting.wasm dist/ghosting-web.html
  rm -f dist/ghosting.wasm
  if command -v aapt >/dev/null && [ -n "$GHOSTING_KEYPASS" ]; then ./android/build_apk.sh; else echo "skipping APK (needs aapt and GHOSTING_KEYPASS)"; fi
fi
ls -l dist
