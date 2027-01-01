#!/usr/bin/env bash
# Packt die PS5-Version und schreibt version.json fuer das Update in der App.  ./release.sh "Was ist neu"
set -euo pipefail
cd "$(dirname "$0")"; ./build.sh ps5 | tail -1; V=$(grep -oP '#define FOX_VERSION "\K[^"]+' src/fox.h); S=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}; A=build/paket; P=$A/FoxEmulatorPS5; rm -rf $A
mkdir -p $P/sce_sys $P/system $P/spiele/{Disketten,Kassetten,Module,Programme,Archive,Demos,PS1/Spiele,PS1/Demos}
$S/bin/prospero-strip build/ps5/foxc64.elf -o $P/eboot.elf; cp homebrew.js ANLEITUNG.txt LICENSE $P/; cp assets/icon0.png $P/sce_sys/; cp -r assets/cover $P/
cp "assets/ps1/Fox Dschungel.exe" $P/spiele/PS1/Spiele/; cp "assets/ps1/Fox Demo.exe" $P/spiele/PS1/Demos/
for d in Disketten Kassetten Module Programme Archive Demos; do echo "Hier kommen die Spiele rein." > $P/spiele/$d/hier-rein.txt; done; echo "Hier kann dein eigenes PS1-BIOS rein (scph....bin). Nötig ist es nicht." > $P/system/hier-rein.txt
rm -f FoxEmulatorPS5.zip; (cd $A && zip -qr -9 ../../FoxEmulatorPS5.zip FoxEmulatorPS5)
python3 - "$V" "${1:-}" <<'P'
import sys,json,hashlib
b=open('FoxEmulatorPS5.zip','rb').read();v=sys.argv[1]
json.dump({"version":v,"url":f"https://github.com/Djlover007/Fox-Emulator-PS5/releases/download/v{v}/FoxEmulatorPS5.zip","sha256":hashlib.sha256(b).hexdigest(),"groesse":len(b),"neu":sys.argv[2]},open('version.json','w'),ensure_ascii=False,indent=1)
P
ls -la FoxEmulatorPS5.zip; cat version.json
