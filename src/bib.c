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

char basis[PFAD];
Spiel *spiele; int spiele_n; static int platz;

void log_zeile(const char *fmt, ...) {
  char p[PFAD + 32]; snprintf(p, sizeof p, "%s/fox-c64.log", basis);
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

static const struct { const char *e, *art, *ordner; } FORMATE[] = {
  {"d64","Diskette","Disketten"},{"g64","Diskette","Disketten"},{"d71","Diskette","Disketten"},{"d81","Diskette","Disketten"},
  {"m3u","Diskette","Disketten"},{"t64","Kassette","Kassetten"},{"tap","Kassette","Kassetten"},{"crt","Modul","Module"},
  {"prg","Programm","Programme"},{"p00","Programm","Programme"},{"zip","Archiv","Archive"},{"7z","Archiv","Archive"},{"rar","Archiv","Archive"},{0}};
static int format(const char *name) {
  const char *e = strrchr(name, '.'); if (!e) return -1;
  for (int i = 0; FORMATE[i].e; i++) if (!strcasecmp(e + 1, FORMATE[i].e)) return i;
  return -1;
}
bool bib_endung_ok(const char *n) { return format(n) >= 0; }
bool bib_ist_archiv(const char *n) { int f = format(n); return f >= 0 && !strcmp(FORMATE[f].art, "Archiv"); }
const char *bib_art(const char *n) { int f = format(n); return f < 0 ? "" : FORMATE[f].art; }
bool bib_ist_bild(const char *n) { const char *e = strrchr(n, '.'); return e && (!strcasecmp(e, ".png") || !strcasecmp(e, ".jpg") || !strcasecmp(e, ".jpeg")); }
bool bib_klingt_nach_demo(const char *n) { char k[300]; size_t i = 0; for (; n[i] && i < 299; i++) k[i] = n[i] >= 'A' && n[i] <= 'Z' ? n[i] + 32 : n[i]; k[i] = 0; return strstr(k, "demo") || strstr(k, "intro") || strstr(k, "xmas") || strstr(k, "christmas") || strstr(k, "newyear"); }
const char *bib_ordner(const char *n) { int f = format(n); return f < 0 ? "Archive" : FORMATE[f].ordner; }

bool bib_zielpfad(const char *name, bool demo, char *out, size_t n) {
  char s[200]; size_t j = 0; name = basisname(name);
  while (*name == '.' || *name == ' ') name++;
  size_t lang = strlen(name);
  if (lang > 180) name += lang - 180;   // Endung behalten
  while (((unsigned char)*name & 0xC0) == 0x80) name++;
  for (; *name && j < sizeof s - 1; name++) {
    unsigned char c = *name;
    s[j++] = (c < 32 || strchr("\\/:*?\"<>|%#", c)) ? '_' : (char)c;
  }
  s[j] = 0;
  if (!bib_endung_ok(s)) return false;
  char o[PFAD + 64]; snprintf(o, sizeof o, "%s/spiele/%s", basis, demo && !bib_ist_archiv(s) ? "Demos" : bib_ordner(s));
  ordner_anlegen(o);
  return snprintf(out, n, "%s/%s", o, s) < (int)n;
}

bool bib_fertig(const char *name, bool demo, char *o, size_t n) { char s[PFAD]; if (bib_ist_archiv(name)) return bib_zielpfad(name, demo, s, sizeof s) && archiv_haupt(s, o, n); return bib_zielpfad(name, demo, o, n) && datei_da(o); }

static void dazu(const char *pfad, const char *datei, long groesse) {
  char h[PFAD]; if (bib_ist_archiv(datei) && archiv_haupt(datei, h, sizeof h)) return; // schon entpackt, Inhalt steht in der Liste
  if (spiele_n == platz) {
    int neu = platz ? platz * 2 : 128; Spiel *t = realloc(spiele, neu * sizeof *t);
    if (!t) return; spiele = t; platz = neu;
  }
  Spiel *s = &spiele[spiele_n++];
  snprintf(s->pfad, sizeof s->pfad, "%s", pfad);
  snprintf(s->name, sizeof s->name, "%s", datei);
  char *p = strrchr(s->name, '.'); if (p) *p = 0;
  for (p = s->name; *p; p++) if (*p == '_') *p = ' ';
  snprintf(s->art, sizeof s->art, "%s", FORMATE[format(datei)].art);
  s->groesse = groesse;
  const char *e = strrchr(datei, '.') + 1; size_t i = 0; for (; e[i] && i < 7; i++) s->endung[i] = e[i] >= 'a' && e[i] <= 'z' ? e[i] - 32 : e[i]; s->endung[i] = 0;
  s->demo = strcasestr(pfad, "/demos/") != NULL;
}
static void suchen(const char *ordner, int tiefe) {
  DIR *d = opendir(ordner); if (!d) return;
  for (struct dirent *e; (e = readdir(d)) && spiele_n < 20000;) {
    if (e->d_name[0] == '.') continue;
    char p[PFAD]; if (snprintf(p, sizeof p, "%s/%s", ordner, e->d_name) >= (int)sizeof p) continue;
    struct stat st; if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (tiefe < 4) suchen(p, tiefe + 1); }
    else if (S_ISREG(st.st_mode) && bib_endung_ok(e->d_name)) dazu(p, e->d_name, (long)st.st_size);
  }
  closedir(d);
}
bool bib_cover(const char *sp, char *o, size_t n) {
  static const char *const E[] = {".png", ".jpg", ".jpeg", ".PNG", ".JPG"}; char b[PFAD]; snprintf(b, sizeof b, "%s", sp); char *p = strrchr(b, '.'); if (!p || p < strrchr(b, '/')) return false; *p = 0;
  for (int i = 0; i < 5; i++) { snprintf(o, n, "%s%s", b, E[i]); if (datei_da(o)) return true; }
  snprintf(o, n, "%s/cover/%s.png", basis, basisname(b)); return datei_da(o);
}
static int vgl(const void *a, const void *b) {
  const Spiel *x = a, *y = b; int r = strcasecmp(x->name, y->name); return r ? r : strcmp(x->pfad, y->pfad);
}
void bib_einlesen(void) {
  char p[PFAD + 32]; spiele_n = 0;
  snprintf(p, sizeof p, "%s/spiele", basis); suchen(p, 0);
  suchen("/data/c64", 0);
  for (int i = 0; i < 8; i++) { snprintf(p, sizeof p, "/mnt/usb%d/c64", i); suchen(p, 0); }
  for (int i = 0; i < 2; i++) { snprintf(p, sizeof p, "/mnt/ext%d/c64", i); suchen(p, 0); }
  if (spiele_n) qsort(spiele, spiele_n, sizeof *spiele, vgl);
}
