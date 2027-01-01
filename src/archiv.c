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
#define MAX_TEIL (64LL << 20)          // C64-Dateien
#define MAX_CD (1200LL << 20)         // eine CD der PS1
#define MAX_DVD (9LL << 30)            // eine DVD der PS2
#define MAX_GESAMT (18LL << 30)
#define MAX_DATEIEN 1000
typedef struct { char (*p)[PFAD]; int n; int64_t gesamt; int sys; char unter[80]; bool passwort, voll, schreibfehler, ps2; char bild[PFAD]; char kurz[120]; bool demo; } Lauf;
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;

static void merker(const char *name, char *o, size_t n) { char s[200]; size_t j = 0; for (name = basisname(name); *name && j < 190; name++) s[j++] = strchr("\\:*?\"<>|", *name) ? '_' : *name; s[j] = 0; snprintf(o, n, "%s/spiele/Archive/%s.entpackt", basis, s); }
// Merkt sich zu jedem entpackten Archiv, welche Datei gestartet wird
bool archiv_haupt(const char *name, char *o, size_t n) {
  char p[PFAD + 300]; merker(name, p, sizeof p); char *d = datei_lesen(p, NULL); if (!d) return false; d[strcspn(d, "\r\n")] = 0;
  bool ok = datei_da(d); if (ok) snprintf(o, n, "%s", d); free(d); return ok;
}
// Schreibt eine Datei aus dem Archiv direkt auf die Platte, CDs sind zu gross fuer den Speicher
static bool teil_schreiben(struct archive *a, const char *ziel, int64_t max, Lauf *l) {
  char t[PFAD + 8]; snprintf(t, sizeof t, "%s.teil", ziel); FILE *f = fopen(t, "wb"); if (!f) { l->schreibfehler = true; return false; }
  static char b[1 << 18]; int64_t n = 0; la_ssize_t r; bool ok = true; // b: geschuetzt durch das Schloss in archiv_auspacken
  while (ok && (r = archive_read_data(a, b, sizeof b)) != 0) { if (r < 0) { ok = false; break; } n += r; l->gesamt += r; if (n > max || l->gesamt > MAX_GESAMT) { l->voll = true; ok = false; } else if (fwrite(b, 1, r, f) != (size_t)r) { l->schreibfehler = true; ok = false; } }
  if (fclose(f)) { ok = false; l->schreibfehler = true; } ok = ok && n > 0 && rename(t, ziel) == 0; if (!ok) unlink(t); return ok;
}
static bool gleich(const char *p, const char *q) { // gleiche Datei?
  struct stat x, y; if (stat(p, &x) || stat(q, &y) || x.st_size != y.st_size) return false; FILE *f = fopen(p, "rb"), *g = fopen(q, "rb"); bool ok = f && g; static char a[1 << 16], b[1 << 16];
  while (ok) { size_t n = fread(a, 1, sizeof a, f), k = fread(b, 1, sizeof b, g); if (n != k || memcmp(a, b, n)) ok = false; if (n < sizeof a) break; } if (f) fclose(f); if (g) fclose(g); return ok; }
static struct archive *auf(const char *datei) {
  struct archive *a = archive_read_new(); if (!a) return NULL;
  archive_read_support_filter_all(a); archive_read_support_format_zip(a); archive_read_support_format_7zip(a); archive_read_support_format_rar(a); archive_read_support_format_rar5(a);
  if (archive_read_open_filename(a, datei, 65536) == ARCHIVE_OK) return a; log_zeile("archiv: %s", archive_error_string(a) ? archive_error_string(a) : "?"); archive_read_free(a); return NULL;
}
static const char *eintrag(struct archive_entry *e, char *name, size_t n) { // Dateiname ohne Ordner, NULL = ueberspringen
  if (archive_entry_filetype(e) != AE_IFREG) return NULL; const char *roh = archive_entry_pathname_utf8(e); if (!roh) roh = archive_entry_pathname(e); if (!roh) return NULL;
  snprintf(name, n, "%s", roh); for (char *c = name; *c; c++) if (*c == '\\') *c = '/'; const char *b = basisname(name); return !*b || *b == '.' ? NULL : b; }
static int system_erkennen(const char *datei) { // C64 oder PS1, nach dem Inhalt
  struct archive *a = auf(datei); struct archive_entry *e; int y = -1; char n[300]; if (!a) return -1;
  while (archive_read_next_header(a, &e) >= ARCHIVE_WARN) { const char *b = eintrag(e, n, sizeof n); int k = b ? bib_system(b) : -1; if (k == C64) { y = C64; break; } if (k == PS1 || k == PS2) y = k; }
  archive_read_free(a); return y; }
static bool ps2_lesen_neu(const char *t) { char i[PFAD + 8]; snprintf(i, sizeof i, "%s.iso", t); if (rename(t, i)) return false; bool j = ps2_lesen(i, NULL, 0); rename(i, t); return j; } // die Pruefung schaut auf die Endung
static void lauf(const char *datei, Lauf *l, int tiefe) {
  int y = system_erkennen(datei); if (y >= 0) l->sys = y; struct archive_entry *e; struct archive *a = auf(datei); if (!a) return;
  while (!l->voll && !l->schreibfehler && l->n < MAX_DATEIEN) {
    int r = archive_read_next_header(a, &e); if (r == ARCHIVE_EOF) break;
    if (r < ARCHIVE_WARN) { const char *f = archive_error_string(a); log_zeile("archiv: %s", f ? f : "?"); if (f && strcasestr(f, "encrypt")) l->passwort = true; break; }
    if (archive_entry_is_encrypted(e) || archive_read_has_encrypted_entries(a) > 0) { l->passwort = true; break; }
    char name[300], z[PFAD], t[PFAD], neu[600]; const char *b = eintrag(e, name, sizeof name); if (!b) continue;
    int k = bib_system(b); bool bildchen = bib_ist_bild(b) && !*l->bild, innen = bib_ist_archiv(b); if (!bildchen && !innen && k != l->sys && k != SYS_N && !(ps2_format(b) && l->sys != C64)) continue;
    if (bildchen) { snprintf(l->bild, sizeof l->bild, "%s/spiele/Archive/.bild%s", basis, strrchr(b, '.')); if (!teil_schreiben(a, l->bild, MAX_TEIL, l)) l->bild[0] = 0; continue; }
    if (innen) { if (tiefe < 2) { snprintf(z, sizeof z, "%s/spiele/Archive/.innen%d", basis, tiefe); if (teil_schreiben(a, z, MAX_DVD, l)) { lauf(z, l, tiefe + 1); unlink(z); } } continue; }
    snprintf(t, sizeof t, "%s/spiele/%s.neu", basis, l->sys != C64 ? "PS1/" : "Archive/"); // gleiche Platte, damit das Umbenennen schnell geht
    if (!teil_schreiben(a, t, ps2_format(b) ? MAX_DVD : l->sys == PS1 ? MAX_CD : MAX_TEIL, l)) { const char *f = archive_error_string(a); log_zeile("archiv: %s: %s", b, f ? f : "zu gross oder leer"); if (f && (strcasestr(f, "encrypt") || strcasestr(f, "passphrase"))) l->passwort = true; continue; }
    bool dvd = k == PS2 || l->ps2 || (strcasestr(b, ".iso") && ps2_lesen_neu(t)); if (dvd) l->sys = PS2;
    if (dvd && ps2_format(b) ? !ps2_zielpfad(b, z, sizeof z) : !bib_zielpfad_in(b, l->demo, l->sys == PS1 ? l->unter : NULL, z, sizeof z)) { unlink(t); continue; }
    if (l->sys == C64 && datei_da(z) && !gleich(z, t)) { snprintf(neu, sizeof neu, "%s - %s", l->kurz, b); if (!bib_zielpfad(neu, l->demo, z, sizeof z)) { unlink(t); continue; } } // gleicher Name, anderes Spiel
    if (!rename(t, z)) snprintf(l->p[l->n++], PFAD, "%s", z); else { unlink(t); l->schreibfehler = true; } }
  archive_read_free(a);
}
static int vgl(const void *a, const void *b) { return strcasecmp(a, b); }
static int rang(const char *p) { const char *e = strrchr(p, '.'), *a = bib_art(p); if (!strcasecmp(e, ".m3u")) return 0; if (bib_system(p) == PS1) return !strcasecmp(e, ".cue") || !strcasecmp(e, ".chd") || !strcasecmp(e, ".pbp") ? 1 : !strcasecmp(e, ".iso") ? 2 : !strcasecmp(e, ".exe") ? 4 : 3; return *a == 'D' ? 1 : *a == 'M' ? 2 : *a == 'K' ? 3 : 4; }
// Mehrere Seiten eines Spiels (gleicher Name bis auf ein, zwei Zeichen) zu einer Liste verbinden
static void seiten_verbinden(Lauf *l) {
  int erste = -1, k = 0; char liste[9 * 260] = "";
  for (int i = 0; i < l->n; i++) { int r = rang(l->p[i]); if (r == 0) return; if (r != 1) continue;
    if (erste < 0) erste = i; else { const char *x = l->p[erste], *y = l->p[i]; if (strlen(x) != strlen(y)) return; int u = 0; for (; *x; x++, y++) u += *x != *y; if (u > 2) return; }
    if (++k > 8) return; snprintf(liste + strlen(liste), sizeof liste - strlen(liste), "%.250s\n", basisname(l->p[i])); }
  if (l->sys == PS2 || k < 2 || l->n >= MAX_DATEIEN) return;
  char z[PFAD], n[200]; snprintf(n, sizeof n, "%.150s.m3u", l->kurz); if (bib_zielpfad_in(n, l->demo, l->sys == PS1 ? l->unter : NULL, z, sizeof z) && datei_schreiben(z, liste, strlen(liste))) snprintf(l->p[l->n++], PFAD, "%s", z);
}
int archiv_auspacken(const char *datei, const char *name, bool demo, bool ps2, char *haupt, size_t hn, char *msg, size_t mn) {
  pthread_mutex_lock(&m); Lauf l; memset(&l, 0, sizeof l); l.demo = demo; l.ps2 = ps2; snprintf(l.kurz, sizeof l.kurz, "%.110s", basisname(name)); char *pu = strrchr(l.kurz, '.'); if (pu) *pu = 0;
  snprintf(l.unter, sizeof l.unter, "%.60s", l.kurz); for (char *c = l.unter; *c; c++) if (strchr("\\/:*?\"<>|", *c)) *c = '_'; for (size_t k = strlen(l.unter); k && ((l.unter[k - 1] & 0xC0) == 0x80 || l.unter[k - 1] == ' ' || l.unter[k - 1] == '.'); k--) l.unter[k - 1] = 0;
  char o[PFAD + 32]; snprintf(o, sizeof o, "%s/spiele/Archive", basis); ordner_anlegen(o); snprintf(o, sizeof o, "%s/spiele/PS1", basis); ordner_anlegen(o); l.sys = -2;
  l.p = malloc((size_t)PFAD * MAX_DATEIEN); if (l.p) lauf(datei, &l, 0);
  if (l.n) {
    int dateien = l.n; qsort(l.p, l.n, PFAD, vgl); seiten_verbinden(&l); int h = 0; for (int i = 1; i < l.n; i++) if (rang(l.p[i]) < rang(l.p[h])) h = i;
    snprintf(haupt, hn, "%s", l.p[h]); char me[PFAD + 300], c[PFAD], z[PFAD + 8]; merker(name, me, sizeof me); datei_schreiben(me, haupt, strlen(haupt));
    if (*l.bild && !bib_cover(haupt, c, sizeof c)) { snprintf(z, sizeof z, "%s", haupt); strcpy(strrchr(z, '.'), !strcasecmp(strrchr(l.bild, '.'), ".png") ? ".png" : ".jpg"); rename(l.bild, z); }
    if (l.sys == PS2) snprintf(msg, mn, "Entpackt: %s liegt bei den PS2-Spielen", basisname(haupt)); else if (l.sys == PS1) snprintf(msg, mn, "Entpackt: %s liegt bei den PS1-Spielen", l.unter); else if (dateien == 1) snprintf(msg, mn, "Entpackt: %s liegt im Ordner „%s“", basisname(haupt), demo ? "Demos" : bib_ordner(haupt)); else snprintf(msg, mn, "Entpackt: %d Dateien einsortiert%s", dateien, l.voll ? ", der Rest war zu groß" : "");
  } else snprintf(msg, mn, "%s", l.passwort ? "Das Archiv ist mit einem Passwort geschützt" : l.voll ? "Der Inhalt ist zu groß" : l.schreibfehler ? "Speichern ging nicht. Ist noch Platz frei?" : "Im Archiv ist kein lesbares C64-, PS1- oder PS2-Spiel (beschädigt oder mit Passwort?)");
  if (*l.bild) unlink(l.bild); free(l.p); pthread_mutex_unlock(&m); log_zeile("archiv %s: %s", name, msg); return l.n;
}
