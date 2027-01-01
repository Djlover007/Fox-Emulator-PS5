#!/usr/bin/env bash
# Baut Fox C64:  ./build.sh ps5 | test     (VICE-Kern liegt in $VICE)
set -euo pipefail
cd "$(dirname "$0")"; ZIEL=${1:-ps5}; VICE=${VICE:-../vice-libretro}; O=build/$ZIEL; mkdir -p "$O"
if [ "$ZIEL" = ps5 ]; then
  S=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}; HB=$S/target/user/homebrew
  CC=$S/bin/prospero-clang; CXX=$S/bin/prospero-clang++; AR=$S/bin/prospero-ar; CA=$HB/etc/ca-bundle.crt
  CF="$($S/bin/prospero-sdl2-config --cflags) -DCURL_STATICLIB"; LF="$($S/bin/prospero-sdl2-config --static-libs) -lcurl -lpsl -lssl -lcrypto -larchive -llzma -lbz2 -lzstd -lz -lm -lpthread"
else
  CC=gcc; CXX=g++; AR=ar; CA=/etc/ssl/certs/ca-certificates.crt
  CF="$(pkg-config --cflags sdl2 libcurl libarchive) $([ "$ZIEL" != test ] || echo -DFOX_TEST) ${FOX_SAN:-}"; LF="$(pkg-config --libs sdl2 libcurl libarchive) -lcrypto -lm -lpthread ${FOX_SAN:-}"
fi
K=$VICE/libkern-$ZIEL.a
if [ ! -f "$K" ]; then
  make -C "$VICE" -j"$(nproc)" platform=unix EMUTYPE=x64sc OBJDIR=build-$ZIEL CC="$CC" CXX="$CXX" > "$O/kern.log" 2>&1 || { tail -30 "$O/kern.log"; exit 1; }
  rm -f "$K"; find "$VICE/build-$ZIEL" -name '*.o' -print0 | xargs -0 "$AR" rcs "$K"
fi
P1=build/ps1kern-$([ "$ZIEL" = ps5 ] && echo ps5 || echo test).o; [ -f "$P1" ] || ./ps1kern.sh $([ "$ZIEL" = ps5 ] && echo ps5 || echo test)
if [ "$ZIEL" = ps5 ]; then # Helfer fuer die Kachel auf dem Startbildschirm, steckt im Programm
  $CC -O2 -Wall -Wno-misleading-indentation -DKACHEL_ID="\"$(grep -oP '#define KACHEL_ID "\K[^"]+' src/fox.h)\"" -o "$O/kachel.elf" src/kachel_ps5.c -lSceIpmi -lSceAppInstUtil; $S/bin/prospero-strip "$O/kachel.elf"
else echo test > "$O/kachel.elf"; fi
python3 gen.py "$O" "$CA"
for f in src/main.c src/bib.c src/kern.c src/netz.c src/web.c src/cheat.c src/codes.c src/ps2.c src/kachel.c src/archiv.c src/update.c vendor/cJSON.c vendor/qrcodegen.c; do
  $CC -O2 -g0 -Wall -Wextra -Wno-misleading-indentation -Wno-format-truncation -Wno-unused-parameter -std=gnu11 $CF -Isrc -Ivendor -I"$VICE/libretro-common/include" -c "$f" -o "$O/$(basename "$f" .c).o"
done
[ "$ZIEL" != ps5 ] || $CC -O2 -c src/ps5.c -o "$O/ps5.o"
$CC -c "$O/daten.s" -o "$O/daten.o"
$CXX -o "$O/foxc64.elf" "$O"/*.o "$P1" "$K" $LF
ls -la "$O/foxc64.elf"
