# Fox Emulator PS5

C64- und PS1-Emulator für die PS5, dazu PS2-Spieleliste mit Start über [PS5SX2](https://github.com/Swordpdf/PS5SX2) (Jailbreak, `websrv`) im Fox-Stil. Design by Mr.Fox

Spieleliste mit Covern und Kategorien, freie Spiele direkt laden, Spiele vom Handy per QR-Code, Spielstände, Cheat-Suche wie beim Action Replay.

Bauen: PS5-SDK aus `ps5-payload-dev/pacbrew-repo` nach `/opt/ps5-payload-sdk`, `libretro/vice-libretro` (Stand 824cf3b) daneben klonen,
`libretro/pcsx_rearmed` (Stand e18c574, mit Submodulen) ebenfalls daneben klonen, `patches/vice.patch` anwenden, dann `./build.sh ps5`. Lizenz: GPL 3.

Herunterladen: die ZIP im Ordner `update/`, Einrichtung in `ANLEITUNG.txt`. Die App holt neue Versionen selbst aus diesem Ordner.

Cheat-Sammlung für PS1: [libretro-database](https://github.com/libretro/libretro-database), Lizenz CC BY-SA 4.0. `assets/ps1-codes.txt` enthält nur die Dateinamen daraus.
