// Cheats wie beim Action Replay: Werte im C64-Speicher suchen und festhalten
#include "fox.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern void mem_store(uint16_t adr, uint8_t wert); // aus dem Kern
Cheat cheats[CHEATS_MAX]; int cheats_n;
// Spiele merken sich "3 Leben" verschieden: als 3, als 2 (weitere Leben), als Ziffer auf dem Bildschirm oder dezimal verpackt
enum { GENAU = 1, EINS_WENIGER = 2, ZIFFER = 4, BCD = 8, ALLE = 15 };
static uint8_t art[65536], vorher[65536]; static int schritte; static char datei[PFAD];

void cheat_neu(void) { memset(art, ALLE, sizeof art); art[0] = art[1] = 0; schritte = 0; }
int cheat_schritte(void) { return schritte; }
static int fertig(const uint8_t *m) { int n = 0; memcpy(vorher, m, 65536); schritte++; for (int i = 0; i < 65536; i++) n += art[i] != 0; return n; }
int cheat_suche_wert(int w) {
  uint8_t *m = kern_speicher(); if (!m) return 0;
  for (int i = 0; i < 65536; i++) { if (!art[i]) continue; uint8_t a = 0, v = m[i];
    if (v == w) a |= GENAU; if (w > 0 && v == w - 1) a |= EINS_WENIGER; if (w < 10 && v == 0x30 + w) a |= ZIFFER; if (w > 9 && w < 100 && v == (w / 10 * 16 + w % 10)) a |= BCD; else if (w < 10 && v == w) a |= BCD;
    art[i] &= a; }
  return fertig(m);
}
int cheat_suche_vergleich(int r) {
  uint8_t *m = kern_speicher(); if (!m) return 0;
  if (schritte) for (int i = 0; i < 65536; i++) if (art[i] && !(r < 0 ? m[i] < vorher[i] : r > 0 ? m[i] > vorher[i] : m[i] == vorher[i])) art[i] = 0;
  return fertig(m);
}
int cheat_treffer(uint16_t *a, int max) { int n = 0; for (int i = 0; i < 65536; i++) if (art[i]) { if (n < max) a[n] = (uint16_t)i; n++; } return n; }
bool cheat_dazu(uint16_t adr, uint8_t wert) {
  for (int i = 0; i < cheats_n; i++) if (cheats[i].adr == adr) { cheats[i].wert = wert; cheats[i].an = true; cheat_sichern(); return true; }
  if (cheats_n == CHEATS_MAX) return false; cheats[cheats_n++] = (Cheat){adr, wert, true}; cheat_sichern(); return true;
}
void cheat_weg(int i) { if (i < 0 || i >= cheats_n) return; memmove(&cheats[i], &cheats[i + 1], (cheats_n - i - 1) * sizeof *cheats); cheats_n--; cheat_sichern(); }
void cheat_frame(void) { if (!cheats_n) return; uint8_t *m = kern_speicher(); if (m) for (int i = 0; i < cheats_n; i++) if (cheats[i].an) { uint16_t a = cheats[i].adr; if (a >= 0xD000 && a < 0xE000) mem_store(a, cheats[i].wert); /* Grafik- und Soundchip */ else m[a] = cheats[i].wert; } }
void cheat_sichern(void) { char b[CHEATS_MAX * 20] = ""; for (int i = 0; i < cheats_n; i++) sprintf(b + strlen(b), "%u %u %d\n", cheats[i].adr, cheats[i].wert, cheats[i].an); datei_schreiben(datei, b, strlen(b)); }
void cheat_laden(const char *p) {
  cheats_n = 0; cheat_neu(); snprintf(datei, sizeof datei, "%s", p); char *d = datei_lesen(p, NULL); unsigned a, w; int an, k;
  for (char *s = d; s && cheats_n < CHEATS_MAX && sscanf(s, "%u %u %d%n", &a, &w, &an, &k) == 3; s += k) if (a < 65536 && w < 256) cheats[cheats_n++] = (Cheat){(uint16_t)a, (uint8_t)w, an != 0};
  free(d);
}
