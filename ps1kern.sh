#!/usr/bin/env bash
# Baut den PS1-Kern (PCSX-ReARMed) als eine Objektdatei, in der nur ps1_retro_* sichtbar ist.
# So koennen C64- und PS1-Kern im selben Programm stecken.   ./ps1kern.sh ps5|test
set -euo pipefail
cd "$(dirname "$0")"; Z=$1; Q=$(realpath "${PCSX:-../pcsx_rearmed}"); B=$Q/../pcsx-$Z; AUS=$(realpath -m "build/ps1kern-$Z.o"); mkdir -p build
[ -d "$B" ] || cp -r "$Q" "$B"; cd "$B"
if [ "$Z" = ps5 ]; then S=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}/bin; CC=$S/prospero-clang; AR=$S/prospero-ar; LINK=ld.lld; OC=llvm-objcopy; else CC=gcc; AR=ar; LINK=ld; OC=objcopy; fi
make -f Makefile.libretro -j"$(nproc)" platform=unix STATIC_LINKING=1 DYNAREC=0 HAVE_PHYSICAL_CDROM=0 USE_LIBRETRO_VFS=0 \
  USE_ASYNC_CDROM=0 USE_ASYNC_GPU=0 USE_ASYNC_SPU=0 GIT_VERSION=fox CC="$CC" AR="$AR" LD="$LINK" > /tmp/pcsx-$Z.log 2>&1 || { grep -E 'error' /tmp/pcsx-$Z.log | head; exit 1; }
$LINK -r -o "$AUS.roh" --whole-archive pcsx_rearmed_libretro.so
F=$(for f in init deinit api_version get_system_info get_system_av_info set_environment set_video_refresh set_audio_sample set_audio_sample_batch set_input_poll set_input_state set_controller_port_device reset run serialize_size serialize unserialize load_game unload_game get_memory_data get_memory_size; do echo retro_$f; done)
K=(); R=(); for f in $F; do K+=(--keep-global-symbol=$f); done; for f in $F; do R+=(--redefine-sym $f=ps1_$f); done
$OC "${K[@]}" "$AUS.roh" "$AUS"; $OC "${R[@]}" "$AUS"; rm "$AUS.roh"; ls -la "$AUS"
