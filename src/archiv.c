// Entpackt ZIP, 7z und RAR und legt die C64-Dateien in die passenden Ordner
#include "fox.h"
#include <archive.h>
#include <archive_entry.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#define MAX_TEIL (64L << 20)
#define MAX_GESAMT (512L << 20)
#define MAX_DATEIEN 1000
typedef struct { char (*p)[PFAD]; int n; long gesamt; bool passwort, voll, schreibfehler; char bild[PFAD]; char kurz[120]; bool demo; } Lauf;
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;

static void merker(const char *name, char *o, size_t n) { char s[200]; size_t j = 0; for (name = basisname(name); *name && j < 190; name++) s[j++] = strchr("\\:*?\"<>|%#", *name) ? '_' : *name; s[j] = 0; snprintf(o, n, "%s/spiele/Archive/%s.entpackt", basis, s); }
// Merkt sich zu jedem entpackten Archiv, welche Datei gestartet wird
bool archiv_haupt(const char *name, char *o, size_t n) {
  char p[PFAD + 300]; merker(name, p, sizeof p); char *d = datei_lesen(p, NULL); if (!d) return false; d[strcspn(d, "\r\n")] = 0;
  bool ok = datei_da(d); if (ok) snprintf(o, n, "%s", d); free(d); return ok;
}
static char *teil_lesen(struct archive *a, size_t *n, Lauf *l) {
  size_t platz = 1 << 18; char *d = malloc(platz); *n = 0;
  while (d) { if (*n == platz) { if (platz >= (size_t)MAX_TEIL) { l->voll = true; break; } char *t = realloc(d, platz * 2); if (!t) break; d = t; platz *= 2; }
    la_ssize_t r = archive_read_data(a, d + *n, platz - *n); if (r == 0) return d; if (r < 0) break; *n += r; l->gesamt += r; if (l->gesamt > MAX_GESAMT) { l->voll = true; break; } }
  free(d); return NULL;
}
static bool gleich(const char *p, const char *d, size_t n) { size_t k; char *v = datei_lesen(p, &k); bool g = v && k == n && !memcmp(v, d, n); free(v); return g; }
static void lauf(const char *datei, Lauf *l, int tiefe) {
  struct archive *a = archive_read_new(); struct archive_entry *e; if (!a) return;
  archive_read_support_filter_all(a); archive_read_support_format_zip(a); archive_read_support_format_7zip(a); archive_read_support_format_rar(a); archive_read_support_format_rar5(a);
  if (archive_read_open_filename(a, datei, 65536) == ARCHIVE_OK) while (!l->voll && l->n < MAX_DATEIEN) {
    int r = archive_read_next_header(a, &e); if (r == ARCHIVE_EOF) break;
    if (r < ARCHIVE_WARN) { const char *f = archive_error_string(a); log_zeile("archiv: %s", f ? f : "?"); if (f && strcasestr(f, "encrypt")) l->passwort = true; break; }
    if (archive_entry_is_encrypted(e) || archive_read_has_encrypted_entries(a) > 0) { l->passwort = true; break; }
    if (archive_entry_filetype(e) != AE_IFREG) continue;
    const char *roh = archive_entry_pathname_utf8(e); if (!roh) roh = archive_entry_pathname(e); if (!roh) continue;
    char name[300]; snprintf(name, sizeof name, "%s", roh); for (char *c = name; *c; c++) if (*c == '\\') *c = '/'; const char *b = basisname(name); if (!*b || *b == '.') continue; // auch __MACOSX
    bool bildchen = bib_ist_bild(b) && !*l->bild; if (!bib_endung_ok(b) && !bildchen) continue;
    size_t n; char *d = teil_lesen(a, &n, l); if (!d) { const char *f = archive_error_string(a); log_zeile("archiv: %s: %s", b, f ? f : "zu gross"); if (f && (strcasestr(f, "encrypt") || strcasestr(f, "passphrase"))) l->passwort = true; continue; }
    char z[PFAD], neu[600];
    if (bildchen) { snprintf(l->bild, sizeof l->bild, "%s/spiele/Archive/.bild%s", basis, strrchr(b, '.')); if (!datei_schreiben(l->bild, d, n)) l->bild[0] = 0; }
    else if (bib_ist_archiv(b)) { if (tiefe < 2) { snprintf(z, sizeof z, "%s/spiele/Archive/.innen%d", basis, tiefe); if (datei_schreiben(z, d, n)) { lauf(z, l, tiefe + 1); unlink(z); } } }
    else if (n && bib_zielpfad(b, l->demo, z, sizeof z)) {
      if (datei_da(z) && !gleich(z, d, n)) { snprintf(neu, sizeof neu, "%s - %s", l->kurz, b); if (!bib_zielpfad(neu, l->demo, z, sizeof z)) { free(d); continue; } } // gleicher Name, anderes Spiel
      if (datei_schreiben(z, d, n)) snprintf(l->p[l->n++], PFAD, "%s", z); else l->schreibfehler = true; }
    free(d); }
  else log_zeile("archiv: %s", archive_error_string(a) ? archive_error_string(a) : "?");
  archive_read_free(a);
}
static int vgl(const void *a, const void *b) { return strcasecmp(a, b); }
static int rang(const char *p) { const char *e = strrchr(p, '.'), *a = bib_art(p); return !strcasecmp(e, ".m3u") ? 0 : *a == 'D' ? 1 : *a == 'M' ? 2 : *a == 'K' ? 3 : 4; }
// Mehrere Seiten eines Spiels (gleicher Name bis auf ein, zwei Zeichen) zu einer Liste verbinden
static void seiten_verbinden(Lauf *l) {
  int erste = -1, k = 0; char liste[9 * 260] = "";
  for (int i = 0; i < l->n; i++) { int r = rang(l->p[i]); if (r == 0) return; if (r != 1) continue;
    if (erste < 0) erste = i; else { const char *x = l->p[erste], *y = l->p[i]; if (strlen(x) != strlen(y)) return; int u = 0; for (; *x; x++, y++) u += *x != *y; if (u > 2) return; }
    if (++k > 8) return; snprintf(liste + strlen(liste), sizeof liste - strlen(liste), "%.250s\n", basisname(l->p[i])); }
  if (k < 2 || l->n >= MAX_DATEIEN) return;
  char z[PFAD], n[200]; snprintf(n, sizeof n, "%.150s.m3u", l->kurz); if (bib_zielpfad(n, l->demo, z, sizeof z) && datei_schreiben(z, liste, strlen(liste))) snprintf(l->p[l->n++], PFAD, "%s", z);
}
int archiv_auspacken(const char *datei, const char *name, bool demo, char *haupt, size_t hn, char *msg, size_t mn) {
  pthread_mutex_lock(&m); Lauf l; memset(&l, 0, sizeof l); l.demo = demo; snprintf(l.kurz, sizeof l.kurz, "%.110s", basisname(name)); char *pu = strrchr(l.kurz, '.'); if (pu) *pu = 0;
  char o[PFAD + 32]; snprintf(o, sizeof o, "%s/spiele/Archive", basis); ordner_anlegen(o);
  l.p = malloc((size_t)PFAD * MAX_DATEIEN); if (l.p) lauf(datei, &l, 0);
  if (l.n) {
    int dateien = l.n; qsort(l.p, l.n, PFAD, vgl); seiten_verbinden(&l); int h = 0; for (int i = 1; i < l.n; i++) if (rang(l.p[i]) < rang(l.p[h])) h = i;
    snprintf(haupt, hn, "%s", l.p[h]); char me[PFAD + 300], c[PFAD], z[PFAD + 8]; merker(name, me, sizeof me); datei_schreiben(me, haupt, strlen(haupt));
    if (*l.bild && !bib_cover(haupt, c, sizeof c)) { snprintf(z, sizeof z, "%s", haupt); strcpy(strrchr(z, '.'), !strcasecmp(strrchr(l.bild, '.'), ".png") ? ".png" : ".jpg"); rename(l.bild, z); }
    if (dateien == 1) snprintf(msg, mn, "Entpackt: %s liegt im Ordner „%s“", basisname(haupt), demo ? "Demos" : bib_ordner(haupt)); else snprintf(msg, mn, "Entpackt: %d Dateien einsortiert%s", dateien, l.voll ? ", der Rest war zu groß" : "");
  } else snprintf(msg, mn, "%s", l.passwort ? "Das Archiv ist mit einem Passwort geschützt" : l.voll ? "Der Inhalt ist zu groß (höchstens 64 MB je Datei)" : l.schreibfehler ? "Speichern ging nicht. Ist noch Platz frei?" : "Im Archiv ist keine lesbare C64-Datei (beschädigt oder mit Passwort?)");
  if (*l.bild) unlink(l.bild); free(l.p); pthread_mutex_unlock(&m); log_zeile("archiv %s: %s", name, msg); return l.n;
}
