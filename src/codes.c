// Action-Replay- und GameShark-Codes fuer PS1: eigene Codes, fertige Codes aus der Cheat-Sammlung von libretro
#define _GNU_SOURCE
#include "fox.h"
#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
extern const unsigned char a_codes[]; extern const unsigned a_codes_n;
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
Code codes[CODES_MAX]; int codes_n; static char datei[PFAD]; static uint32_t bilder;
#define ZEILEN_MAX 1000
static bool bekannt(unsigned t) { return t == 0x80 || t == 0x30 || t == 0x10 || t == 0x11 || t == 0x20 || t == 0x21 || t == 0x50 || (t >= 0xC0 && t <= 0xC2) || (t >= 0xD0 && t <= 0xD3) || (t >= 0xE0 && t <= 0xE3); }
// Liest "80012345 0063", "80012345+0063" und mehrere davon hintereinander. NULL, wenn etwas nicht passt
static CodeZeile *lesen(const char *s, int *n, const char **warum) {
  CodeZeile *z = malloc(ZEILEN_MAX * sizeof *z); *n = 0; *warum = "Ein Code sieht so aus: 80012345 0063"; if (!z) return NULL;
  #define RAUS(t) do { if (t) *warum = t; free(z); return NULL; } while (0)
  for (;;) { uint32_t w[2];
    for (int k = 0; k < 2; k++) { while (*s && (isspace((unsigned char)*s) || strchr("+:;,$-", *s))) s++; if (!*s) { if (k || !*n) RAUS(NULL); goto fertig; }
      int l = 0; w[k] = 0; for (; isxdigit((unsigned char)*s); s++, l++) { if (l == 8) RAUS(NULL); w[k] = w[k] << 4 | (uint32_t)(isdigit((unsigned char)*s) ? *s - '0' : (*s | 32) - 'a' + 10); }
      if (*s == '?' || *s == 'x' || *s == 'X') RAUS("Setz für die Fragezeichen erst einen Wert ein"); if (l != (k ? 4 : 8) || (*s && !isspace((unsigned char)*s) && !strchr("+:;,$-", *s))) RAUS(NULL); }
    if (!bekannt(w[0] >> 24)) RAUS("Diese Code-Art kennt die App nicht"); if (*n == ZEILEN_MAX) RAUS("Der Code ist zu lang"); z[*n].a = w[0]; z[*n].w = (uint16_t)w[1]; (*n)++; }
fertig:
  for (int i = 0; i < *n; i++) { unsigned t = z[i].a >> 24; if (t == 0x50 || t == 0xC2) { if (i + 1 >= *n) RAUS("Am Ende fehlt eine Zeile"); unsigned f = z[i + 1].a >> 24; if (t == 0x50 ? f != 0x80 && f != 0x30 : f != 0x80) RAUS("Diese Code-Art kennt die App nicht"); i++; } }
  return z;
}
static uint32_t rd(const uint8_t *r, uint32_t a, bool w) { a &= 0x1FFFFF; if (w) a &= ~1u; return w ? (uint32_t)(r[a] | r[a + 1] << 8) : r[a]; }
static void wr(uint8_t *r, uint32_t a, uint32_t v, bool w) { a &= 0x1FFFFF; if (w) a &= ~1u; r[a] = (uint8_t)v; if (w) r[a + 1] = (uint8_t)(v >> 8); }
static void ausfuehren(const Code *c, uint8_t *r) {
  for (int i = 0; i < c->n; i++) { uint32_t a = c->z[i].a & 0xFFFFFF; unsigned t = c->z[i].a >> 24, w = c->z[i].w; bool ja = true;
    switch (t) {
    case 0x80: wr(r, a, w, true); break; case 0x30: wr(r, a, w, false); break;
    case 0x10: wr(r, a, rd(r, a, true) + w, true); break; case 0x11: wr(r, a, rd(r, a, true) - w, true); break;
    case 0x20: wr(r, a, rd(r, a, false) + w, false); break; case 0x21: wr(r, a, rd(r, a, false) - w, false); break;
    case 0x50: { int mal = a >> 8 & 255, schritt = a & 255; CodeZeile z = c->z[++i]; bool b = z.a >> 24 == 0x80; for (int k = 0; k < mal; k++) wr(r, (z.a & 0xFFFFFF) + k * schritt, z.w + k * w, b); break; }
    case 0xC0: if (rd(r, a, true) != w) return; break;
    case 0xC1: if (bilder < w) return; break;
    case 0xC2: { uint32_t z = c->z[++i].a & 0xFFFFFF; for (unsigned k = 0; k < w; k++) wr(r, z + k, rd(r, a + k, false), false); break; }
    default: { bool b = (t & 0xF0) == 0xD0; uint32_t v = rd(r, a, b); if (!b) w &= 255; ja = (t & 3) == 0 ? v == w : (t & 3) == 1 ? v != w : (t & 3) == 2 ? v < w : v > w; } }
    if (!ja && ++i < c->n) { t = c->z[i].a >> 24; if (t == 0x50 || t == 0xC2) i++; } }
}
void codes_frame(void) { uint32_t g; uint8_t *r; if (!codes_n || !(r = kern_speicher(&g)) || g != 2u << 20) return; bilder++; pthread_mutex_lock(&m); for (int i = 0; i < codes_n; i++) if (codes[i].an) ausfuehren(&codes[i], r); pthread_mutex_unlock(&m); }
// Datei je Spiel: "+Name" (an) oder "-Name" (aus), danach die Zeilen
static void sichern(void) {
  size_t g = 1; for (int i = 0; i < codes_n; i++) g += sizeof codes[i].name + 4 + codes[i].n * 15u; char *b = malloc(g); if (!b) return; size_t n = 0;
  for (int i = 0; i < codes_n; i++) { n += sprintf(b + n, "%c%s\n", codes[i].an ? '+' : '-', codes[i].name); for (int k = 0; k < codes[i].n; k++) n += sprintf(b + n, "%08X %04X\n", codes[i].z[k].a, codes[i].z[k].w); }
  datei_schreiben(datei, b, n); free(b);
}
static void leeren(void) { for (int i = 0; i < codes_n; i++) free(codes[i].z); codes_n = 0; }
static void name_setzen(char *z, size_t n, const char *s) { while (*s == ' ' || *s == '+' || *s == '-') s++; snprintf(z, n, "%s", *s ? s : "Eigener Code"); for (char *c = z; *c; c++) if ((unsigned char)*c < 32) *c = ' '; size_t l = strlen(z); while (l && ((unsigned char)z[l - 1] & 0xC0) == 0x80 && l > n - 6) z[--l] = 0; }
static int dazu(const char *name, const char *text, bool an, const char **warum) {
  int n; CodeZeile *z = lesen(text, &n, warum); if (!z) return -1;
  for (int i = 0; i < codes_n; i++) if (codes[i].n == n && !memcmp(codes[i].z, z, n * sizeof *z)) { free(z); codes[i].an = an; return i; }
  if (codes_n == CODES_MAX) { free(z); *warum = "Mehr Codes gehen für ein Spiel nicht"; return -1; }
  Code *c = &codes[codes_n]; name_setzen(c->name, sizeof c->name, name); c->an = an; c->n = n; CodeZeile *k = realloc(z, n * sizeof *z); c->z = k ? k : z; return codes_n++;
}
static void einlesen(const char *p) {
  leeren(); snprintf(datei, sizeof datei, "%s", p); char *d = datei_lesen(p, NULL), *s = d; const char *e;
  while (s && *s) { char art = *s, *nl = strchr(s, '\n'); if (!nl) break; if (art != '+' && art != '-') { s = nl + 1; continue; } *nl = 0; char *t = nl + 1, *w = t; while (*w && *w != '+' && *w != '-') { w = strchr(w, '\n'); if (!w) { w = t + strlen(t); break; } w++; }
    char alt = *w; *w = 0; dazu(s + 1, t, art == '+', &e); *w = alt; s = w; }
  free(d);
}
void codes_laden(const char *p) { pthread_mutex_lock(&m); bilder = 0; einlesen(p); pthread_mutex_unlock(&m); }
bool codes_dazu(const char *p, const char *name, const char *text, char *msg, size_t mn) {
  pthread_mutex_lock(&m); const char *warum = ""; bool gut;
  if (!p || !strcmp(p, datei)) { gut = dazu(name, text, true, &warum) >= 0; if (gut) sichern(); }
  else { int n; CodeZeile *z = lesen(text, &n, &warum); gut = z != NULL; // Spiel laeuft gerade nicht: nur an die Datei anhaengen
    if (z) { size_t g; char *d = datei_lesen(p, &g), *b = malloc((d ? g : 0) + 200 + n * 15u), nm[sizeof codes[0].name]; gut = b != NULL; if (b) { size_t k = d ? g : 0; if (d) memcpy(b, d, k); name_setzen(nm, sizeof nm, name); k += sprintf(b + k, "+%s\n", nm); for (int i = 0; i < n; i++) k += sprintf(b + k, "%08X %04X\n", z[i].a, z[i].w); datei_schreiben(p, b, k); } free(b); free(d); free(z); } }
  pthread_mutex_unlock(&m); snprintf(msg, mn, "%s", gut ? "Code gespeichert und eingeschaltet" : warum); return gut;
}
void codes_schalten(int i) { pthread_mutex_lock(&m); if (i >= 0 && i < codes_n) { codes[i].an = !codes[i].an; sichern(); } pthread_mutex_unlock(&m); }
void codes_weg(int i) { pthread_mutex_lock(&m); if (i >= 0 && i < codes_n) { free(codes[i].z); memmove(&codes[i], &codes[i + 1], (codes_n - i - 1) * sizeof *codes); codes_n--; sichern(); } pthread_mutex_unlock(&m); }
int codes_finden(const char *text) { const char *w; int n, r = -1; CodeZeile *z = lesen(text, &n, &w); if (!z) return -1; for (int i = 0; i < codes_n; i++) if (codes[i].n == n && !memcmp(codes[i].z, z, n * sizeof *z)) r = i; free(z); return r; }

// ---------- Cheat-Sammlung ----------
static char *namen; static const char **zeile; static int zeile_n; int fund[SAMMLUNG_MAX], fund_n;
static void liste_bauen(void) { if (zeile) return; namen = malloc(a_codes_n + 1); zeile = malloc(SAMMLUNG_MAX * sizeof *zeile); if (!namen || !zeile) { free(namen); free(zeile); zeile = NULL; return; } memcpy(namen, a_codes, a_codes_n); namen[a_codes_n] = 0; for (char *s = strtok(namen, "\n"); s && zeile_n < SAMMLUNG_MAX; s = strtok(NULL, "\n")) zeile[zeile_n++] = s; }
const char *sammlung_name(int i) { return zeile && i >= 0 && i < zeile_n ? zeile[i] : ""; }
// Zerlegt den Titel bis zur ersten Klammer in Woerter; II, III und IV zaehlen als 2, 3 und 4
static int woerter(const char *s, char w[16][24]) {
  int n = 0, l = 0; for (;; s++) { bool buch = isalnum((unsigned char)*s) || (unsigned char)*s > 127; if (*s == '\'') continue; if (buch) { if (l < 23 && n < 16) w[n][l++] = (char)tolower((unsigned char)*s); continue; }
    if (l) { w[n][l] = 0; l = 0; static const char *const R[] = {"ii", "iii", "iv"}; for (int i = 0; i < 3; i++) if (!strcmp(w[n], R[i])) { w[n][0] = (char)('2' + i); w[n][1] = 0; } if (strcmp(w[n], "the") && strcmp(w[n], "of") && strcmp(w[n], "and")) n++; if (n == 16) return n; }
    if (!*s || ((*s == '(' || *s == '[') && n)) return n; }
}
typedef struct { int i, p; } Wertung; static int nach_punkten(const void *a, const void *b) { const Wertung *x = a, *y = b; return x->p != y->p ? y->p - x->p : x->i - y->i; }
void sammlung_suchen(const char *spiel, bool alle) {
  liste_bauen(); fund_n = 0; if (!zeile) return; if (alle) { for (int i = 0; i < zeile_n; i++) fund[fund_n++] = i; return; }
  static Wertung w[SAMMLUNG_MAX]; int n = 0; char a[16][24], b[16][24]; int an = woerter(spiel, a); if (!an) return; bool us = strcasestr(spiel, "usa") || strcasestr(spiel, "(u)"), jp = strcasestr(spiel, "japan") != NULL;
  for (int i = 0; i < zeile_n; i++) { int bn = woerter(zeile[i], b), g = 0; for (int x = 0; x < an; x++) for (int y = 0; y < bn; y++) if (!strcmp(a[x], b[y])) { g++; break; }
    int p = an + bn ? 200 * g / (an + bn) : 0; if (p < 55) continue; const char *k = zeile[i]; if (us ? strstr(k, "USA") != NULL : jp ? strstr(k, "Japan") != NULL : strstr(k, "Europe") || strstr(k, "Germany")) p += 5; w[n++] = (Wertung){i, p}; }
  qsort(w, n, sizeof *w, nach_punkten); for (int i = 0; i < n && i < 60; i++) fund[fund_n++] = w[i].i;
}
Angebotscode *acodes; int acodes_n; static int stand, lauf; static char fehler[300];
static bool unendlich(const char *s) { static const char *const W[] = {"infinite", "unlimited", "inf ", "inf.", "invinci", "invulner", "never", "always", "max ", "immortal", "no damage", "god mode"}; for (unsigned i = 0; i < sizeof W / sizeof *W; i++) if (strcasestr(s, W[i])) return true; return false; }
static int nach_art(const void *a, const void *b) { const Angebotscode *x = a, *y = b; return x->gut != y->gut ? y->gut - x->gut : x->nr - y->nr; }
typedef struct { int i, lauf; } Auftrag;
static char *wert(char *z) { char *a = strchr(z, '"'), *e = strrchr(z, '"'); if (!a || e <= a) return NULL; *e = 0; return a + 1; }
static void *holen(void *u) {
  Auftrag *o = u; char f[300] = ""; char *d = netz_codes(sammlung_name(o->i), f, sizeof f); Angebotscode *l = NULL; int n = 0, platz = 0; char *desc = NULL;
  for (char *s = d; s && *s;) { char *nl = strchr(s, '\n'); if (nl) *nl = 0; char *g = strchr(s, '=');
    if (g && !strncmp(s, "cheat", 5)) { bool de = false, co = false; for (char *c = s; c + 5 <= g; c++) { de |= !strncmp(c, "_desc", 5); co |= !strncmp(c, "_code", 5); }
      if (de) desc = wert(g); else if (co) { char *c = wert(g); const char *w; int k; CodeZeile *z = c ? lesen(c, &k, &w) : NULL;
        if (z) { free(z); if (n == platz) { platz = platz ? platz * 2 : 128; void *t = realloc(l, platz * sizeof *l); if (!t) break; l = t; } Angebotscode *a = &l[n]; a->text = c; a->nr = n++; snprintf(a->name, sizeof a->name, "%s", desc && *desc ? desc : "Ohne Namen"); for (char *q = a->name; *q; q++) if (*q < 32 || *q > 126) *q = ' '; a->gut = unendlich(a->name); } desc = NULL; } }
    if (!nl) break; s = nl + 1; }
  if (n) qsort(l, n, sizeof *l, nach_art); for (int i = 0; i < n; i++) l[i].text = strdup(l[i].text); free(d);
  pthread_mutex_lock(&m); bool gilt = o->lauf == lauf; if (gilt) { acodes = l; acodes_n = n; stand = n ? 2 : 3; snprintf(fehler, sizeof fehler, "%s", *f ? f : "Für dieses Spiel gibt es hier keine passenden Codes"); } pthread_mutex_unlock(&m);
  if (!gilt) { for (int i = 0; i < n; i++) free(l[i].text); free(l); } free(o); return NULL;
}
void sammlung_zu(void) { pthread_mutex_lock(&m); lauf++; for (int i = 0; i < acodes_n; i++) free(acodes[i].text); free(acodes); acodes = NULL; acodes_n = 0; stand = 0; pthread_mutex_unlock(&m); }
void sammlung_holen(int i) {
  sammlung_zu(); Auftrag *o = malloc(sizeof *o); if (!o) return; pthread_mutex_lock(&m); o->i = i; o->lauf = lauf; stand = 1; pthread_mutex_unlock(&m);
  pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 << 20); if (pthread_create(&t, &a, holen, o)) { free(o); pthread_mutex_lock(&m); stand = 3; snprintf(fehler, sizeof fehler, "Download konnte nicht starten"); pthread_mutex_unlock(&m); } else pthread_detach(t); pthread_attr_destroy(&a);
}
int sammlung_stand(char *f, size_t n) { pthread_mutex_lock(&m); int s = stand; snprintf(f, n, "%s", fehler); pthread_mutex_unlock(&m); return s; }
