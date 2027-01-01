#include "fox.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>

char basis[PFAD]; int sys;
Spiel *spiele; int spiele_n; static int platz;

void log_zeile(const char *fmt, ...) {
  char p[PFAD + 32]; snprintf(p, sizeof p, "%s/fox-emulator.log", basis);
  static bool neu = true;
  FILE *f = fopen(p, neu ? "w" : "a"); neu = false;
  va_list a; va_start(a, fmt);
  if (f) { vfprintf(f, fmt, a); fputc('\n', f); fclose(f); }
  va_end(a);
  va_start(a, fmt); vfprintf(stderr, fmt, a); fputc('\n', stderr); va_end(a);
}
bool ordner_anlegen(const char *p) {
  char t[PFAD]; snprintf(t, sizeof t, "%s", p);
  for (char *c = t + 1; *c; c++) if (*c == '/') { *c = 0; mkdir(t, 0777); *c = '/'; }
  return mkdir(t, 0777) == 0 || errno == EEXIST;
}
bool datei_da(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISREG(s.st_mode); }
char *datei_lesen(const char *p, size_t *len) {
  FILE *f = fopen(p, "rb"); if (!f) return NULL;
  fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f);
  char *d = n >= 0 ? malloc(n + 1) : NULL;
  if (d) { n = (long)fread(d, 1, n, f); d[n] = 0; if (len) *len = n; }
  fclose(f); return d;
}
bool datei_schreiben(const char *p, const void *d, size_t n) {
  char t[PFAD + 8]; snprintf(t, sizeof t, "%s.teil", p);
  FILE *f = fopen(t, "wb"); if (!f) return false;
  bool ok = fwrite(d, 1, n, f) == n; ok = fclose(f) == 0 && ok;
  if (ok) ok = rename(t, p) == 0;
  if (!ok) unlink(t);
  return ok;
}
const char *basisname(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }

static const struct { const char *e, *art, *ordner; int sys; } FORMATE[] = {
  {"d64","Diskette","Disketten"},{"g64","Diskette","Disketten"},{"d71","Diskette","Disketten"},{"d81","Diskette","Disketten"},
  {"m3u","Diskette","Disketten",SYS_N},{"t64","Kassette","Kassetten"},{"tap","Kassette","Kassetten"},{"crt","Modul","Module"},
  {"prg","Programm","Programme"},{"p00","Programm","Programme"},{"zip","Archiv","Archive",SYS_N},{"7z","Archiv","Archive",SYS_N},{"rar","Archiv","Archive",SYS_N},
  {"cue","CD","Spiele",PS1},{"chd","CD","Spiele",PS1},{"pbp","CD","Spiele",PS1},{"iso","CD","Spiele",PS1},{"bin","CD","Spiele",PS1},{"img","CD","Spiele",PS1},{"exe","Programm","Spiele",PS1},{"cso","DVD","Spiele",PS2},{"zso","DVD","Spiele",PS2},{0}};
static int format(const char *name) {
  const char *e = strrchr(name, '.'); if (!e) return -1;
  for (int i = 0; FORMATE[i].e; i++) if (!strcasecmp(e + 1, FORMATE[i].e)) return i;
  return -1;
}
bool bib_endung_ok(const char *n) { return format(n) >= 0; }
int bib_system(const char *n) { int f = format(n); return f < 0 ? -1 : FORMATE[f].sys; }
int bib_system_pfad(const char *p) { if (ps2_pfad(p)) return PS2; int y = bib_system(p); return y != SYS_N ? y : strstr(p, "/spiele/PS1/") || strcasestr(p, "/ps1/") || strcasestr(p, "/psx/") ? PS1 : C64; }
bool bib_ist_archiv(const char *n) { int f = format(n); return f >= 0 && !strcmp(FORMATE[f].art, "Archiv"); }
const char *bib_art(const char *n) { int f = format(n); return f < 0 ? "" : FORMATE[f].art; }
bool bib_ist_bild(const char *n) { const char *e = strrchr(n, '.'); return e && (!strcasecmp(e, ".png") || !strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg")); }
bool bib_klingt_nach_demo(const char *n) { char k[300]; size_t i = 0; for (; n[i] && i < 299; i++) k[i] = n[i] >= 'A' && n[i] <= 'Z' ? n[i] + 32 : n[i]; k[i] = 0; return strstr(k, "demo") || strstr(k, "intro") || strstr(k, "xmas") || strstr(k, "christmas") || strstr(k, "newyear"); }
const char *bib_ordner(const char *n) { int f = format(n); return f < 0 ? "Archive" : FORMATE[f].ordner; }

bool bib_zielpfad(const char *name, bool demo, char *out, size_t n) { return bib_zielpfad_in(name, demo, "", out, n); }
bool bib_zielpfad_in(const char *name, bool demo, const char *unter, char *out, size_t n) {
  char s[200]; size_t j = 0; name = basisname(name);
  while (*name == '.' || *name == ' ') name++;
  size_t lang = strlen(name);
  if (lang > 180) name += lang - 180;   // Endung behalten
  while (((unsigned char)*name & 0xC0) == 0x80) name++;
  for (; *name && j < sizeof s - 1; name++) {
    unsigned char c = *name;
    s[j++] = (c < 32 || strchr("\\/:*?\"<>|", c)) ? '_' : (char)c;
  }
  s[j] = 0;
  if (!bib_endung_ok(s)) return false;
  char o[PFAD + 200]; int y = bib_system(s); if (y == SYS_N && !bib_ist_archiv(s)) y = !unter ? C64 : *unter ? PS1 : sys; // M3U
  if (y == PS2) return ps2_zielpfad(s, out, n); if (!unter) unter = "";
  if (y == PS1) snprintf(o, sizeof o, "%s/spiele/PS1/%s%s%s", basis, demo ? "Demos" : "Spiele", *unter ? "/" : "", unter);
  else snprintf(o, sizeof o, "%s/spiele/%s", basis, demo && !bib_ist_archiv(s) ? "Demos" : bib_ordner(s));
  ordner_anlegen(o);
  return snprintf(out, n, "%s/%s", o, s) < (int)n;
}

bool bib_fertig(const char *name, bool demo, char *o, size_t n) { char s[PFAD]; if (bib_ist_archiv(name)) return bib_zielpfad(name, demo, s, sizeof s) && archiv_haupt(s, o, n); return bib_zielpfad(name, demo, o, n) && datei_da(o); }

static void dazu(const char *pfad, const char *datei, const char *anzeige, int64_t groesse) {
  char h[PFAD]; if (bib_ist_archiv(datei) && archiv_haupt(datei, h, sizeof h)) return; // schon entpackt, Inhalt steht in der Liste
  if (spiele_n == platz) {
    int neu = platz ? platz * 2 : 128; Spiel *t = realloc(spiele, neu * sizeof *t);
    if (!t) return; spiele = t; platz = neu;
  }
  Spiel *s = &spiele[spiele_n++];
  snprintf(s->pfad, sizeof s->pfad, "%s", pfad);
  snprintf(s->name, sizeof s->name, "%s", anzeige ? anzeige : datei);
  char *p = anzeige ? NULL : strrchr(s->name, '.'); if (p) *p = 0;
  for (p = s->name; *p; p++) if (*p == '_') *p = ' ';
  snprintf(s->art, sizeof s->art, "%s", sys == PS2 ? "DVD" : sys == PS1 && !bib_ist_archiv(datei) && strcasecmp(strrchr(datei, '.'), ".exe") ? "CD" : FORMATE[format(datei)].art);
  s->groesse = groesse;
  const char *e = strrchr(datei, '.') + 1; size_t i = 0; for (; e[i] && i < 7; i++) s->endung[i] = e[i] >= 'a' && e[i] <= 'z' ? e[i] - 32 : e[i]; s->endung[i] = 0;
  s->demo = strcasestr(pfad, "/demos/") != NULL;
}
// PS2: dieselben Ordner, in denen PS5SX2 sucht. Auf USB nur, was sicher ein PS2-Spiel ist
static void suchen_ps2(const char *ordner, int tiefe, bool streng) {
  DIR *d = opendir(ordner); struct dirent *e; if (!d) return;
  while ((e = readdir(d)) && spiele_n < 20000) { char p[PFAD]; struct stat st; if (*e->d_name == '.' || snprintf(p, sizeof p, "%s/%s", ordner, e->d_name) >= (int)sizeof p || stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (!tiefe) suchen_ps2(p, 1, streng); continue; } const char *x = strrchr(e->d_name, '.');
    if (!S_ISREG(st.st_mode) || !ps2_format(e->d_name) || (streng && ((!strcasecmp(x, ".iso") && !ps2_lesen(p, NULL, 0)) || (!strcasecmp(x, ".chd") && !tiefe && st.st_size < 750 << 20)))) continue;
    dazu(p, e->d_name, NULL, st.st_size); }
  closedir(d);
}
static bool endet(const char *n, const char *e) { const char *p = strrchr(n, '.'); return p && !strcasecmp(p + 1, e); }
static void suchen(const char *ordner, int tiefe) {
  DIR *d = opendir(ordner); if (!d) return;
  struct dirent *e; bool m3u = false, cue = false; int spielbar = 0; int64_t summe = 0;
  if (sys == PS1) { // Zu einer CUE gehoeren BIN-Dateien, zu einer M3U die einzelnen CDs: nur der Einstieg steht in der Liste
    while ((e = readdir(d))) { if (*e->d_name == '.') continue; m3u |= endet(e->d_name, "m3u"); cue |= endet(e->d_name, "cue"); } rewinddir(d);
    while ((e = readdir(d))) { int y = bib_system(e->d_name); if (*e->d_name == '.' || y < 0 || y == C64) continue; char p[PFAD]; struct stat st; if (snprintf(p, sizeof p, "%s/%s", ordner, e->d_name) < (int)sizeof p && !stat(p, &st)) summe += st.st_size; if (m3u ? endet(e->d_name, "m3u") : !(cue && (endet(e->d_name, "bin") || endet(e->d_name, "img")))) spielbar++; } rewinddir(d); }
  bool wurzel = tiefe == 0 || !strcmp(basisname(ordner), "Spiele") || !strcmp(basisname(ordner), "Demos");
  while ((e = readdir(d)) && spiele_n < 20000) {
    if (e->d_name[0] == '.') continue;
    char p[PFAD]; if (snprintf(p, sizeof p, "%s/%s", ordner, e->d_name) >= (int)sizeof p) continue;
    struct stat st; if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (tiefe < 4 && !(sys == C64 && !strcmp(e->d_name, "PS1") && !tiefe)) suchen(p, tiefe + 1); continue; }
    int y = bib_system(e->d_name); if (!S_ISREG(st.st_mode) || (y != sys && y != SYS_N)) continue;
    if (sys == C64) { dazu(p, e->d_name, NULL, st.st_size); continue; }
    bool teil = endet(e->d_name, "bin") || endet(e->d_name, "img"); if (!wurzel && m3u && !endet(e->d_name, "m3u")) continue; if (cue && teil) continue;
    dazu(p, e->d_name, !wurzel && spielbar == 1 ? basisname(ordner) : NULL, !wurzel && spielbar == 1 ? summe : st.st_size);
  }
  closedir(d);
}
bool bib_cover(const char *sp, char *o, size_t n) {
  if (ps2_pfad(sp)) return ps2_cover(sp, o, n);
  static const char *const E[] = {".png", ".jpg", ".jpeg", ".PNG", ".JPG"}; char b[PFAD]; snprintf(b, sizeof b, "%s", sp); char *p = strrchr(b, '.'); if (!p || p < strrchr(b, '/')) return false; *p = 0;
  for (int i = 0; i < 5; i++) { snprintf(o, n, "%s%s", b, E[i]); if (datei_da(o)) return true; }
  snprintf(o, n, "%s/cover/%s.png", basis, basisname(b)); if (datei_da(o)) return true;
  p = strrchr(b, '/'); if (!p) return false; *p = 0; snprintf(o, n, "%s/cover/%s.png", basis, basisname(b)); return datei_da(o); // PS1-Spiel im eigenen Ordner
}
static int vgl(const void *a, const void *b) {
  const Spiel *x = a, *y = b; int r = strcasecmp(x->name, y->name); return r ? r : strcmp(x->pfad, y->pfad);
}
void bib_einlesen(void) {
  char p[PFAD + 32]; spiele_n = 0; static const char *const X[SYS_N][2] = {{"c64", "C64"}, {"ps1", "psx"}};
  if (sys == PS2) { static const char *const U[] = {"PCSX2/games", "PS5SX2/games", "games"}; snprintf(p, sizeof p, "%s/games", ps2_wurzel()); suchen_ps2(p, 0, false); for (int i = 0; i < 10; i++) for (int k = 0; k < 3; k++) { snprintf(p, sizeof p, i < 8 ? "/mnt/usb%d/%s" : "/mnt/ext%d/%s", i < 8 ? i : i - 8, U[k]); suchen_ps2(p, 0, k == 2); } if (spiele_n) qsort(spiele, spiele_n, sizeof *spiele, vgl); return; }
  snprintf(p, sizeof p, sys == PS1 ? "%s/spiele/PS1" : "%s/spiele", basis); suchen(p, 0);
  for (int k = 0; k < (sys == PS1 ? 2 : 1); k++) {
    snprintf(p, sizeof p, "/data/%s", X[sys][k]); suchen(p, 0);
    for (int i = 0; i < 8; i++) { snprintf(p, sizeof p, "/mnt/usb%d/%s", i, X[sys][k]); suchen(p, 0); }
    for (int i = 0; i < 2; i++) { snprintf(p, sizeof p, "/mnt/ext%d/%s", i, X[sys][k]); suchen(p, 0); }
  }
  if (spiele_n) qsort(spiele, spiele_n, sizeof *spiele, vgl);
}
