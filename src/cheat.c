// Cheats wie beim Action Replay: Werte im C64-Speicher suchen und festhalten
#include "fox.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern void mem_store(uint16_t adr, uint8_t wert); // aus dem Kern
Cheat cheats[CHEATS_MAX]; int cheats_n;
// Spiele merken sich "3 Leben" verschieden: als 3, als 2 (weitere Leben), als Ziffer auf dem Bildschirm oder dezimal verpackt
enum { GENAU = 1, EINS_WENIGER = 2, ZIFFER = 4, BCD = 8, WORT = 16 }; // WORT: 16 Bit, fuer Geld und Punkte auf der PS1
#define MAXRAM (2u << 20)
static uint8_t art[MAXRAM], vorher[MAXRAM]; static uint32_t groesse; static int schritte; static char datei[PFAD];

void cheat_neu(void) { uint8_t *m = kern_speicher(&groesse); if (!m || groesse > MAXRAM) groesse = 0; memset(art, GENAU | EINS_WENIGER | ZIFFER | BCD, groesse); if (groesse > 65536) for (uint32_t i = 0; i < groesse; i += 2) art[i] |= WORT; else art[0] = art[1] = 0; schritte = 0; }
int cheat_schritte(void) { return schritte; }
static uint16_t wort_lesen(const uint8_t *m, uint32_t i) { return (uint16_t)(m[i] | m[i + 1] << 8); }
static int fertig(const uint8_t *m) { int n = 0; memcpy(vorher, m, groesse); schritte++; for (uint32_t i = 0; i < groesse; i++) n += art[i] != 0; return n; }
int cheat_suche_wert(int w) {
  if (!schritte) cheat_neu(); uint32_t g; uint8_t *m = kern_speicher(&g); if (!m || g != groesse) return 0;
  for (uint32_t i = 0; i < groesse; i++) { if (!art[i]) continue; uint8_t a = 0; int v = m[i];
    if (v == w) a |= GENAU; if (w > 0 && v == w - 1) a |= EINS_WENIGER; if (w < 10 && v == 0x30 + w) a |= ZIFFER; if (w > 9 && w < 100 && v == (w / 10 * 16 + w % 10)) a |= BCD; else if (w < 10 && v == w) a |= BCD;
    if ((art[i] & WORT) && wort_lesen(m, i) == w) a |= WORT;
    art[i] &= a; }
  return fertig(m);
}
int cheat_suche_vergleich(int r) {
  if (!schritte) cheat_neu(); uint32_t g; uint8_t *m = kern_speicher(&g); if (!m || g != groesse) return 0;
  #define PASST(neu, alt) (r < 0 ? (neu) < (alt) : r > 0 ? (neu) > (alt) : (neu) == (alt))
  if (schritte) for (uint32_t i = 0; i < groesse; i++) if (art[i]) { uint8_t a = PASST(m[i], vorher[i]) ? 15 : 0; if ((art[i] & WORT) && PASST(wort_lesen(m, i), wort_lesen(vorher, i))) a |= WORT; art[i] &= a; }
  return fertig(m);
}
int cheat_treffer(uint32_t *a, int max) { int n = 0; for (uint32_t i = 0; i < groesse; i++) if (art[i]) { if (n < max) a[n] = i; n++; } return n; }
uint16_t cheat_lesen(uint32_t i, bool *wort) { uint32_t g; uint8_t *m = kern_speicher(&g); *wort = false; if (!m || i >= g) return 0; if (i < groesse && (art[i] & WORT) && i + 1 < g && (!(art[i] & 15) || wort_lesen(m, i) > 255)) { *wort = true; return wort_lesen(m, i); } return m[i]; }
bool cheat_dazu(uint32_t adr, uint16_t wert, bool wort) {
  for (int i = 0; i < cheats_n; i++) if (cheats[i].adr == adr) { cheats[i] = (Cheat){adr, wert, true, wort}; cheat_sichern(); return true; }
  if (cheats_n == CHEATS_MAX) return false; cheats[cheats_n++] = (Cheat){adr, wert, true, wort}; cheat_sichern(); return true;
}
void cheat_weg(int i) { if (i < 0 || i >= cheats_n) return; memmove(&cheats[i], &cheats[i + 1], (cheats_n - i - 1) * sizeof *cheats); cheats_n--; cheat_sichern(); }
void cheat_frame(void) {
  if (!cheats_n) return; uint32_t g; uint8_t *m = kern_speicher(&g); if (!m) return;
  for (int i = 0; i < cheats_n; i++) { Cheat *c = &cheats[i]; if (!c->an || c->adr + c->wort >= g) continue;
    if (g == 65536 && c->adr >= 0xD000 && c->adr < 0xE000) mem_store((uint16_t)c->adr, (uint8_t)c->wert); /* Grafik- und Soundchip des C64 */
    else { m[c->adr] = (uint8_t)c->wert; if (c->wort) m[c->adr + 1] = (uint8_t)(c->wert >> 8); } }
}
void cheat_sichern(void) { char b[CHEATS_MAX * 32] = ""; for (int i = 0; i < cheats_n; i++) sprintf(b + strlen(b), "%u %u %d\n", cheats[i].adr, cheats[i].wert, cheats[i].an + 2 * cheats[i].wort); datei_schreiben(datei, b, strlen(b)); }
void cheat_laden(const char *p) {
  cheats_n = 0; cheat_neu(); snprintf(datei, sizeof datei, "%s", p); char *d = datei_lesen(p, NULL); unsigned a, w; int an, k;
  for (char *s = d; s && cheats_n < CHEATS_MAX && sscanf(s, "%u %u %d%n", &a, &w, &an, &k) == 3; s += k) if (a < MAXRAM && w < 65536) cheats[cheats_n++] = (Cheat){a, (uint16_t)w, an & 1, (an & 2) != 0};
  free(d);
}
