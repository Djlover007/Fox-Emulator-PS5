// Spiele-Katalog, eigene Quellen und Downloads
#include "fox.h"
#include "cJSON.h"
#include <curl/curl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <openssl/evp.h>

#define KATALOG_URL "https://raw.githubusercontent.com/Djlover007/Fox-Emulator-PS5/main/assets/katalog.json"
#define MAX_DATEI (9LL << 30)
extern const unsigned char a_katalog[], a_ca[]; extern const unsigned a_katalog_n, a_ca_n;

Angebot *angebote; int angebote_n; static int platz;
char quellen[QUELLEN_MAX][400]; int quellen_n;
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER, sm = PTHREAD_MUTEX_INITIALIZER;
static bool laedt, nochmal;
static int st; static float st_anteil; static char st_text[300], st_pfad[PFAD];

void netz_sperren(void) { pthread_mutex_lock(&m); }
void netz_freigeben(void) { pthread_mutex_unlock(&m); }
static void status(int s, float a, const char *t, const char *p) {
  pthread_mutex_lock(&sm); st = s; st_anteil = a; if (t) snprintf(st_text, sizeof st_text, "%s", t);
  if (p) snprintf(st_pfad, sizeof st_pfad, "%s", p); pthread_mutex_unlock(&sm);
}
int netz_status(float *a, char *t, size_t n, char *p, size_t pn) {
  pthread_mutex_lock(&sm); int s = st; if (a) *a = st_anteil; if (t) snprintf(t, n, "%s", st_text);
  if (p) snprintf(p, pn, "%s", st_pfad); pthread_mutex_unlock(&sm); return s;
}
void netz_status_weg(void) { pthread_mutex_lock(&sm); if (st != 1) st = 0; pthread_mutex_unlock(&sm); }
bool netz_laedt(void) { netz_sperren(); bool l = laedt; netz_freigeben(); return l; }

typedef struct { char *d; size_t n, platz, max; } Puffer;
static size_t rein(char *d, size_t g, size_t c, void *u) {
  Puffer *p = u; size_t n = g * c;
  if (p->n + n > p->max) return 0;
  if (p->n + n + 1 > p->platz) { size_t neu = (p->n + n + 1) * 2; char *t = realloc(p->d, neu); if (!t) return 0; p->d = t; p->platz = neu; }
  memcpy(p->d + p->n, d, n); p->n += n; p->d[p->n] = 0; return n;
}
static int fortschritt(void *u, curl_off_t ges, curl_off_t jetzt, curl_off_t a, curl_off_t b) {
  (void)u; (void)a; (void)b; if (ges > 0) status(1, (float)jetzt / (float)ges, NULL, NULL); return 0;
}
static void einstellen(CURL *c, const char *url) {
  struct curl_blob ca = {(void *)a_ca, a_ca_n, CURL_BLOB_NOCOPY};
  curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, &ca);
  curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "http,https"); curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "http,https");
  curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L); curl_easy_setopt(c, CURLOPT_MAXREDIRS, 8L);
  curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L); curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 15L);
  curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 50L); curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 30L);
  curl_easy_setopt(c, CURLOPT_USERAGENT, "Fox-Emulator-PS5/" FOX_VERSION); curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L);
#ifdef FOX_TEST
  if (getenv("FOX_CA")) { curl_easy_setopt(c, CURLOPT_CAINFO_BLOB, NULL); curl_easy_setopt(c, CURLOPT_CAINFO, getenv("FOX_CA")); }
#endif
}
static void fehlertext(CURLcode r, long code, char *fehler, size_t fn) {
  if (code == 404) snprintf(fehler, fn, "Nicht gefunden (404)");
  else if (code == 403 || code == 429) snprintf(fehler, fn, "Die Seite lässt gerade keine Abfragen zu (%ld)", code);
  else if (r == CURLE_COULDNT_RESOLVE_HOST) snprintf(fehler, fn, "Adresse nicht erreichbar. Internet oder DNS-Sperre prüfen");
  else snprintf(fehler, fn, "%s", r ? curl_easy_strerror(r) : "Leere Antwort");
}
static bool holen(const char *url, Puffer *p, size_t max, char *fehler, size_t fn) {
  memset(p, 0, sizeof *p); p->max = max;
  CURL *c = curl_easy_init(); if (!c) { snprintf(fehler, fn, "Netzwerk nicht verfügbar"); return false; }
  einstellen(c, url); curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, rein); curl_easy_setopt(c, CURLOPT_WRITEDATA, p);
  CURLcode r = curl_easy_perform(c); long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code); curl_easy_cleanup(c);
  if (r == CURLE_OK && p->n) return true;
  fehlertext(r, code, fehler, fn);
  log_zeile("netz: %s: %s (%ld)", url, curl_easy_strerror(r), code);
  free(p->d); p->d = NULL; return false;
}
static const char *js(const cJSON *o, const char *k) { const cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k); return cJSON_IsString(v) ? v->valuestring : ""; }

typedef struct { Angebot *a; int n, platz; } Liste;
static Angebot *neu(Liste *l) {
  if (l->n == l->platz) { int p = l->platz ? l->platz * 2 : 64; Angebot *t = realloc(l->a, p * sizeof *t); if (!t) return NULL; l->a = t; l->platz = p; }
  Angebot *a = &l->a[l->n++]; memset(a, 0, sizeof *a); return a;
}
#define T(ziel, q) snprintf(ziel, sizeof ziel, "%s", q)
static void pfad_kodieren(const char *s, char *o, size_t n) {
  size_t j = 0; for (; *s && j + 4 < n; s++) { unsigned char c = *s;
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("-._~/", c)) o[j++] = c;
    else j += snprintf(o + j, n - j, "%%%02X", c); } o[j] = 0;
}
static bool http(const char *u) { return !strncasecmp(u, "http://", 7) || !strncasecmp(u, "https://", 8); }
static int sys_datei(const char *n) { int y = bib_system(n); return y == PS1 || y == PS2 ? y : C64; }
static int katalog(Liste *l, const char *json, const char *quelle) {
  cJSON *w = cJSON_Parse(json); const cJSON *arr = cJSON_IsArray(w) ? w : cJSON_GetObjectItem(w, "spiele"), *e; int k = 0;
  cJSON_ArrayForEach(e, arr) {
    const char *url = js(e, "url"), *datei = js(e, "datei"); if (!*datei) datei = basisname(url);
    if (!http(url) || !bib_endung_ok(datei) || l->n > 3000) continue;
    Angebot *a = neu(l); if (!a) break;
    T(a->url, url); T(a->datei, datei); T(a->name, *js(e, "name") ? js(e, "name") : datei); T(a->autor, js(e, "autor"));
    T(a->lizenz, js(e, "lizenz")); T(a->info, js(e, "info")); T(a->genre, js(e, "genre")); a->tipp = cJSON_IsTrue(cJSON_GetObjectItem(e, "tipp")); a->sys = !strcasecmp(js(e, "system"), "ps2") && (ps2_format(datei) || bib_ist_archiv(datei)) ? PS2 : !strcasecmp(js(e, "system"), "ps1") ? PS1 : sys_datei(datei); T(a->sha, js(e, "sha256")); T(a->quelle, quelle); if (http(js(e, "bild"))) T(a->bild, js(e, "bild")); a->demo = *js(e, "art") ? !strcasecmp(js(e, "art"), "demo") : bib_klingt_nach_demo(datei);
    const cJSON *g = cJSON_GetObjectItem(e, "groesse"); a->groesse = cJSON_IsNumber(g) ? (int64_t)g->valuedouble : 0; k++;
  }
  cJSON_Delete(w); return k;
}
static void ohne_endung(char *s) { char *p = strrchr(s, '.'); if (p) *p = 0; for (p = s; *p; p++) if (*p == '_') *p = ' '; }

// EXE und BIN sind meist Windows-Programme oder Teile einer CD, deshalb nur die eindeutigen PS1-Formate anbieten
// EXE nur, wenn die Quelle ausdruecklich fuer PS1 eingetragen ist
static bool anbieten(const char *n, int sy) { const char *e = strrchr(n, '.'); return bib_endung_ok(n) && (sy == PS1 || strcasecmp(e, ".exe")) && strcasecmp(e, ".bin") && strcasecmp(e, ".img"); }
// github:besitzer/projekt - Spieldateien im Projekt und in der neuesten Veroeffentlichung
static bool github(Liste *l, const char *repo, int sy, char *f, size_t fn) {
  char u[600], liz[80] = "Lizenz nicht angegeben", zweig[120] = "HEAD"; Puffer p; int vorher = l->n;
  snprintf(u, sizeof u, "https://api.github.com/repos/%s", repo); if (!holen(u, &p, 4 << 20, f, fn)) return false;
  cJSON *w = cJSON_Parse(p.d); free(p.d);
  const char *sp = js(cJSON_GetObjectItem(w, "license"), "spdx_id"); if (*sp && strcmp(sp, "NOASSERTION")) T(liz, sp);
  if (*js(w, "default_branch")) T(zweig, js(w, "default_branch")); cJSON_Delete(w);
  char autor[100]; T(autor, repo); autor[strcspn(autor, "/")] = 0;
  snprintf(u, sizeof u, "https://api.github.com/repos/%s/releases/latest", repo);
  char egal[200];
  if (holen(u, &p, 8 << 20, egal, sizeof egal)) {
    w = cJSON_Parse(p.d); free(p.d); const cJSON *e; cJSON_ArrayForEach(e, cJSON_GetObjectItem(w, "assets")) {
      const char *n = js(e, "name"), *du = js(e, "browser_download_url"); if (!anbieten(n, sy) || !http(du)) continue;
      Angebot *a = neu(l); if (!a) break; T(a->name, n); ohne_endung(a->name); T(a->datei, n); T(a->url, du); T(a->autor, autor); T(a->lizenz, liz);
      a->sys = sys_datei(n); a->demo = bib_klingt_nach_demo(n); snprintf(a->quelle, sizeof a->quelle, "GitHub: %.100s", repo); const cJSON *g = cJSON_GetObjectItem(e, "size"); a->groesse = g ? (long)g->valuedouble : 0; }
    cJSON_Delete(w);
  }
  snprintf(u, sizeof u, "https://api.github.com/repos/%s/git/trees/%s?recursive=1", repo, zweig);
  if (holen(u, &p, 32 << 20, f, fn)) {
    w = cJSON_Parse(p.d); free(p.d); const cJSON *e; cJSON_ArrayForEach(e, cJSON_GetObjectItem(w, "tree")) {
      const char *n = js(e, "path"); char k[500]; if (strcmp(js(e, "type"), "blob") || !anbieten(n, sy) || l->n - vorher > 500) continue;
      Angebot *a = neu(l); if (!a) break; T(a->name, basisname(n)); ohne_endung(a->name); T(a->datei, basisname(n)); pfad_kodieren(n, k, sizeof k);
      snprintf(a->url, sizeof a->url, "https://raw.githubusercontent.com/%s/%s/%s", repo, zweig, k); T(a->autor, autor); T(a->lizenz, liz); T(a->info, n);
      a->sys = sys_datei(n); a->demo = bib_klingt_nach_demo(n); snprintf(a->quelle, sizeof a->quelle, "GitHub: %.100s", repo); const cJSON *g = cJSON_GetObjectItem(e, "size"); a->groesse = g ? (long)g->valuedouble : 0; }
    cJSON_Delete(w);
  }
  if (l->n == vorher) { snprintf(f, fn, "Keine C64-, PS1- oder PS2-Spiele in diesem GitHub-Projekt"); return false; }
  return true;
}
// archive:kennung - nur Eintraege, die als frei lizenziert (Creative Commons / gemeinfrei) eingestellt sind
static bool archiv(Liste *l, const char *id, int sy, char *f, size_t fn) {
  char u[600], k[500]; Puffer p; int vorher = l->n;
  snprintf(u, sizeof u, "https://archive.org/metadata/%s", id); if (!holen(u, &p, 16 << 20, f, fn)) return false;
  cJSON *w = cJSON_Parse(p.d); free(p.d); const cJSON *md = cJSON_GetObjectItem(w, "metadata"), *e;
  const char *lz = js(md, "licenseurl");
  if (!strstr(lz, "creativecommons.org/")) { snprintf(f, fn, "Bei Archive.org ohne freie Lizenz eingestellt"); cJSON_Delete(w); return false; }
  char liz[80]; const char *t = strstr(lz, "/licenses/");
  if (t) { char b[40]; snprintf(b, sizeof b, "%s", t + 10); b[strcspn(b, "/")] = 0; for (char *c = b; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; snprintf(liz, sizeof liz, "CC %s", b); }
  else snprintf(liz, sizeof liz, "Gemeinfrei (CC0)");
  cJSON_ArrayForEach(e, cJSON_GetObjectItem(w, "files")) {
    const char *n = js(e, "name"); if (!anbieten(n, sy) || strstr(n, "_jp2.zip")) continue;
    Angebot *a = neu(l); if (!a) break; T(a->name, js(md, "title")); if (!*a->name) T(a->name, n); T(a->autor, js(md, "creator")); T(a->lizenz, liz); T(a->info, n);
    snprintf(a->datei, sizeof a->datei, "%.100s - %.100s", id, basisname(n)); pfad_kodieren(n, k, sizeof k);
    snprintf(a->url, sizeof a->url, "https://archive.org/download/%s/%s", id, k); a->sys = sys_datei(n); snprintf(a->quelle, sizeof a->quelle, "Archive.org: %.100s", id); snprintf(a->bild, sizeof a->bild, "https://archive.org/services/img/%s", id); a->demo = bib_klingt_nach_demo(a->name);
    a->groesse = atol(js(e, "size")); }
  cJSON_Delete(w);
  if (l->n == vorher) { snprintf(f, fn, "Keine C64-, PS1- oder PS2-Spiele in diesem Eintrag"); return false; }
  return true;
}
static bool quelle_lesen2(Liste *l, const char *q, int sy, char *f, size_t fn) {
  if (!strncmp(q, "github:", 7)) return github(l, q + 7, sy, f, fn);
  if (!strncmp(q, "archive:", 8)) return archiv(l, q + 8, sy, f, fn);
  Puffer p; if (!holen(q, &p, 8 << 20, f, fn)) return false;
  char h[120]; snprintf(h, sizeof h, "%s", strstr(q, "://") + 3); h[strcspn(h, "/")] = 0;
  int k = katalog(l, p.d, h); free(p.d);
  if (!k) { snprintf(f, fn, "Dort liegt keine lesbare Spieleliste"); return false; }
  return true;
}
// "ps1 " oder "ps2 " vor der Quelle: gepackte Spiele (PS2: auch ISO und CHD) von dort gehoeren in diesen Store
static const char *ohne_ps1(const char *q) { return strncmp(q, "ps1 ", 4) && strncmp(q, "ps2 ", 4) ? q : q + 4; }
static bool quelle_lesen(Liste *l, const char *q, char *f, size_t fn) {
  const char *k = ohne_ps1(q); int sy = k == q ? C64 : q[2] == '2' ? PS2 : PS1, von = l->n; bool ok = quelle_lesen2(l, k, sy, f, fn);
  if (sy != C64) for (int i = von; i < l->n; i++) if (bib_ist_archiv(l->a[i].datei) || (sy == PS2 && ps2_format(l->a[i].datei))) l->a[i].sys = sy;
  return ok;
}
static bool ziel(const Angebot *a, char *o, size_t n) { return a->sys == PS2 && ps2_format(a->datei) ? ps2_zielpfad(a->datei, o, n) : bib_zielpfad(a->datei, a->demo, o, n); }
bool netz_fertig(const Angebot *a, char *o, size_t n) { if (bib_ist_archiv(a->datei)) return bib_fertig(a->datei, a->demo, o, n); if (ziel(a, o, n) && datei_da(o)) return true; return ps2_format(a->datei) && ps2_zielpfad(a->datei, o, n) && datei_da(o); }
static void da_pruefen(Angebot *a) { char z[PFAD]; a->da = netz_fertig(a, z, sizeof z); }
static void *laden_thread(void *u) {
  (void)u;
  for (;;) {
    Liste l = {0}; Puffer p; char f[300]; int k = 0; static char q[QUELLEN_MAX][400]; int qn;
    if (holen(KATALOG_URL, &p, 4 << 20, f, sizeof f)) { k = katalog(&l, p.d, "Fox-Auswahl"); free(p.d); }
    if (!k) katalog(&l, (const char *)a_katalog, "Fox-Auswahl");
    netz_sperren(); qn = quellen_n; memcpy(q, quellen, sizeof q); netz_freigeben();
    for (int i = 0; i < qn; i++) if (!quelle_lesen(&l, q[i], f, sizeof f)) log_zeile("quelle %s: %s", q[i], f);
    for (int i = 0; i < l.n; i++) da_pruefen(&l.a[i]);
    netz_sperren(); free(angebote); angebote = l.a; angebote_n = l.n; platz = l.platz;
    bool wieder = nochmal; nochmal = false; if (!wieder) laedt = false; netz_freigeben();
    if (!wieder) return NULL;
  }
}
static bool faden(void *(*fn)(void *), void *arg) {
  pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 << 20);
  bool ok = pthread_create(&t, &a, fn, arg) == 0; pthread_attr_destroy(&a); if (ok) pthread_detach(t); return ok;
}
void netz_neu_laden(void) {
  netz_sperren(); bool los = !laedt; if (laedt) nochmal = true; laedt = true; netz_freigeben();
  if (los && !faden(laden_thread, NULL)) { netz_sperren(); laedt = false; netz_freigeben(); }
}
typedef struct { FILE *f; EVP_MD_CTX *h; int64_t n; char kopf[16]; } Strom;
char *netz_text(const char *url, char *f, size_t fn) { Puffer p; return holen(url, &p, 1 << 20, f, fn) ? p.d : NULL; }
static size_t rein_datei(char *d, size_t g, size_t c, void *u) { Strom *s = u; size_t n = g * c; if (s->n < 16) memcpy(s->kopf + s->n, d, n < (size_t)(16 - s->n) ? n : (size_t)(16 - s->n)); s->n += n; if (s->n > MAX_DATEI) return 0; EVP_DigestUpdate(s->h, d, n); return fwrite(d, 1, n, s->f); }
// Laedt direkt auf die Platte. Prueft Pruefsumme und dass keine Fehlerseite kam
static bool holen_datei2(const char *url, const char *ziel, const char *sha, char *fehler, size_t fn, bool zeigen) {
  char t[PFAD + 8]; snprintf(t, sizeof t, "%s.lade", ziel); Strom s = {fopen(t, "wb"), EVP_MD_CTX_new(), 0, ""}; CURL *c = curl_easy_init(); bool ok = false;
  if (!s.f) snprintf(fehler, fn, "Speichern ging nicht. Ist noch Platz frei?");
  else if (c && s.h) {
    EVP_DigestInit_ex(s.h, EVP_sha256(), NULL); einstellen(c, url); curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, rein_datei); curl_easy_setopt(c, CURLOPT_WRITEDATA, &s); if (zeigen) { curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L); curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, fortschritt); }
    CURLcode r = curl_easy_perform(c); long code = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code); bool voll = ferror(s.f); if (fclose(s.f)) voll = true; s.f = NULL; unsigned char h[EVP_MAX_MD_SIZE]; unsigned n = 0; char x[65] = ""; EVP_DigestFinal_ex(s.h, h, &n); for (unsigned i = 0; i < n && i < 32; i++) sprintf(x + i * 2, "%02x", h[i]);
    if (voll || r == CURLE_WRITE_ERROR) snprintf(fehler, fn, "Speichern ging nicht. Ist noch Platz frei?"); else if (r != CURLE_OK || !s.n) fehlertext(r, code, fehler, fn);
    else if (strlen(sha) == 64 && strcasecmp(x, sha)) snprintf(fehler, fn, "Prüfsumme stimmt nicht, Datei verworfen");
    else if (!strncasecmp(s.kopf, "<!doctype", 9) || !strncasecmp(s.kopf, "<html", 5)) snprintf(fehler, fn, "Die Seite hat keine Spieldatei geliefert");
    else ok = rename(t, ziel) == 0;
    if (!ok) log_zeile("netz: %s: %s", url, fehler);
  } else snprintf(fehler, fn, "Netzwerk nicht verfügbar");
  if (s.f) fclose(s.f); EVP_MD_CTX_free(s.h); if (c) curl_easy_cleanup(c); if (!ok) unlink(t); return ok;
}
static bool holen_datei(const char *url, const char *ziel, const char *sha, char *f, size_t fn) { return holen_datei2(url, ziel, sha, f, fn, true); }
bool netz_datei(const char *url, const char *ziel, const char *sha, char *f, size_t fn) { return holen_datei2(url, ziel, sha, f, fn, false); }
// Eine CUE nennt die BIN-Dateien der CD, die liegen daneben
static bool cue_teile(const char *url, const char *cue, char *f, size_t fn) {
  char *d = datei_lesen(cue, NULL); if (!d) return false; bool ok = true;
  for (char *z = strtok(d, "\r\n"); z && ok; z = strtok(NULL, "\r\n")) { while (*z == ' ' || *z == '\t') z++; if (strncasecmp(z, "FILE ", 5)) continue; char *a = strchr(z, '"'), *e = a ? strchr(a + 1, '"') : NULL; if (!e) continue; *e = 0; a++; const char *b = basisname(a); if (*b == '.' || (bib_system(b) != PS1)) continue;
    char u[1400], k[500], p[PFAD]; snprintf(u, sizeof u, "%s", url); char *s = strrchr(u, '/'); if (!s) { ok = false; break; } pfad_kodieren(b, k, sizeof k); snprintf(s + 1, sizeof u - (s + 1 - u), "%s", k);
    snprintf(p, sizeof p, "%s", cue); s = strrchr(p, '/'); snprintf(s + 1, sizeof p - (s + 1 - p), "%s", b); if (!datei_da(p)) ok = holen_datei(u, p, "", f, fn); }
  free(d); return ok;
}
// Cover liegen mitgeliefert unter cover/<Spielname>.png, geholte unter cover/geholt/
static bool cover_ok(const Puffer *p) { return p->n > 100 && (!memcmp(p->d, "\x89PNG", 4) || !memcmp(p->d, "\xFF\xD8\xFF", 3)); }
static void cover_pfad(const Angebot *a, char *o, size_t n) { unsigned long long h = 1469598103934665603ULL; for (const char *c = a->bild; *c; c++) h = (h ^ (unsigned char)*c) * 1099511628211ULL; snprintf(o, n, "%s/cover/geholt/%016llx.img", basis, h); }
static pthread_mutex_t cm = PTHREAD_MUTEX_INITIALIZER; static bool c_laeuft; static char c_kein[64][80]; static int c_kein_n; // Bilder, die es nicht gibt, nicht immer wieder versuchen
static const char *c_ende(const char *u) { size_t n = strlen(u); return n > 79 ? u + n - 79 : u; }
static bool c_fehlt(const char *u) { for (int i = 0; i < 64; i++) if (!strcmp(c_kein[i], c_ende(u))) return true; return false; }
static void *cover_thread(void *u) {
  Angebot *a = u; char z[PFAD], f[300]; Puffer p; bool ok = false; cover_pfad(a, z, sizeof z);
  if (holen(a->bild, &p, 8 << 20, f, sizeof f)) { ok = cover_ok(&p) && datei_schreiben(z, p.d, p.n); free(p.d); }
  pthread_mutex_lock(&cm); c_laeuft = false; if (!ok) snprintf(c_kein[c_kein_n++ % 64], 80, "%s", c_ende(a->bild)); pthread_mutex_unlock(&cm); free(a); return NULL;
}
bool netz_cover(const Angebot *a, char *o, size_t n) {
  char z[PFAD]; if ((netz_fertig(a, z, sizeof z) || ziel(a, z, sizeof z)) && bib_cover(z, o, n)) return true;
  if (!*a->bild) return false; cover_pfad(a, o, n); if (datei_da(o)) return true;
  pthread_mutex_lock(&cm); bool los = !c_laeuft && !c_fehlt(a->bild); if (los) c_laeuft = true; pthread_mutex_unlock(&cm);
  if (los) { Angebot *k = malloc(sizeof *k); if (k) *k = *a; if (!k || !faden(cover_thread, k)) { free(k); pthread_mutex_lock(&cm); c_laeuft = false; pthread_mutex_unlock(&cm); } }
  return false;
}
static void cover_daneben(const Angebot *a, const char *spiel) { // geholtes Cover zum Spiel legen
  char c[PFAD], z[PFAD + 8]; if (!*a->bild || bib_cover(spiel, c, sizeof c)) return; cover_pfad(a, c, sizeof c); size_t n; char *d = datei_lesen(c, &n);
  if (!d) { Puffer p; char f[300]; if (!holen(a->bild, &p, 8 << 20, f, sizeof f)) return; if (!cover_ok(&p)) { free(p.d); return; } d = p.d; n = p.n; }
  snprintf(z, sizeof z, "%s", spiel); strcpy(strrchr(z, '.'), *d == '\x89' ? ".png" : ".jpg"); datei_schreiben(z, d, n); free(d);
}
static void *dl_thread(void *u) {
  Angebot *a = u; char f[300], z[PFAD], t[300] = ""; bool ok = false;
  if (!ziel(a, z, sizeof z)) status(3, 0, "Dieses Format kennt Fox Emulator nicht", NULL);
  else if (!holen_datei(a->url, z, a->sha, f, sizeof f)) status(3, 0, f, NULL);
  else {
    const char *e = strrchr(z, '.');
    if (bib_ist_archiv(z)) { char h[PFAD]; status(1, 1, "Wird entpackt", NULL); ok = archiv_auspacken(z, z, a->demo, a->sys == PS2, h, sizeof h, t, sizeof t) > 0; unlink(z); if (ok) snprintf(z, sizeof z, "%s", h); }
    else if (!strcasecmp(e, ".cue")) { ok = cue_teile(a->url, z, f, sizeof f); if (!ok) { unlink(z); snprintf(t, sizeof t, "%s", f); } }
    else ok = true;
    if (ok && ps2_einsortieren(z, sizeof z)) snprintf(t, sizeof t, "%s liegt jetzt bei deinen PS2-Spielen", a->name);
    if (ok && !*t) { if (a->sys == PS1) snprintf(t, sizeof t, "%s liegt jetzt bei deinen PS1-Spielen", a->name); else snprintf(t, sizeof t, "%s liegt jetzt im Ordner „%s“", a->name, a->demo ? "Demos" : bib_ordner(a->datei)); }
    if (ok) { cover_daneben(a, z); netz_sperren(); for (int i = 0; i < angebote_n; i++) if (!strcmp(angebote[i].url, a->url)) angebote[i].da = true; netz_freigeben(); status(2, 1, t, z); }
    else status(3, 0, t, NULL);
  }
  free(a); return NULL;
}
void netz_herunterladen(int i) {
  if (netz_status(NULL, NULL, 0, NULL, 0) == 1) return;
  Angebot *a = malloc(sizeof *a); if (!a) return;
  netz_sperren(); bool ok = i >= 0 && i < angebote_n; if (ok) *a = angebote[i]; netz_freigeben();
  if (!ok) { free(a); return; }
  status(1, 0, a->name, ""); if (!faden(dl_thread, a)) { free(a); status(3, 0, "Download konnte nicht starten", NULL); }
}
static void quellen_sichern(void) {  // mit gehaltenem Schloss
  char p[PFAD + 32], *b = malloc(QUELLEN_MAX * 401 + 1); if (!b) return; size_t n = 0;
  for (int i = 0; i < quellen_n; i++) n += sprintf(b + n, "%s\n", quellen[i]);
  snprintf(p, sizeof p, "%s/quellen.txt", basis); datei_schreiben(p, b, n); free(b);
}
static bool kennung_ok(const char *s, bool schraeg) {
  int k = 0; if (!*s || *s == '.') return false;
  for (const char *c = s; *c; c++) { if (*c == '/') { k++; continue; }
    if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || strchr("-_.", *c))) return false; }
  return k == (schraeg ? 1 : 0) && !strstr(s, "..");
}
// Macht aus einer eingefuegten Adresse eine Quelle
static bool erkennen(const char *e, char *q, size_t n, char *msg, size_t mn) {
  char s[400]; while (*e == ' ' || *e == '\t') e++; T(s, e); for (size_t k = strlen(s); k && strchr(" \r\n\t", s[k - 1]);) s[--k] = 0;
  const char *g = strstr(s, "github.com/"), *a = strstr(s, "archive.org/");
  if (g && !strstr(s, "raw.github") && !strstr(s, ".json")) {
    char r[400]; T(r, g + 11); char *c = strchr(r, '/'); if (c) { c += 1; c[strcspn(c, "/?#")] = 0; size_t k = strlen(c); if (k > 4 && !strcmp(c + k - 4, ".git")) c[k - 4] = 0; }
    if (!kennung_ok(r, true)) { snprintf(msg, mn, "Bitte die Adresse eines GitHub-Projekts einfügen"); return false; }
    return snprintf(q, n, "github:%s", r) < (int)n;
  }
  if (a) {
    char r[400]; T(r, a + 12); char *c = strchr(r, '/');
    if (!c || (strncmp(r, "details/", 8) && strncmp(r, "download/", 9) && strncmp(r, "metadata/", 9))) { snprintf(msg, mn, "Bitte die Seite eines einzelnen Spiels einfügen (archive.org/details/…)"); return false; }
    c++; c[strcspn(c, "/?#")] = 0; if (!kennung_ok(c, false)) { snprintf(msg, mn, "Diese Archive.org-Adresse verstehe ich nicht"); return false; }
    return snprintf(q, n, "archive:%s", c) < (int)n;
  }
  if (!strncmp(s, "github:", 7) && kennung_ok(s + 7, true)) { snprintf(q, n, "%s", s); return true; }
  if (!strncmp(s, "archive:", 8) && kennung_ok(s + 8, false)) { snprintf(q, n, "%s", s); return true; }
  if (http(s) && !strpbrk(s, " \"<>\n")) { snprintf(q, n, "%s", s); return true; }
  snprintf(msg, mn, "Bitte eine vollständige Adresse einfügen, die mit https:// beginnt"); return false;
}
char *netz_codes(const char *name, char *f, size_t fn) {
  char k[700], u[1000]; pfad_kodieren(name, k, sizeof k); snprintf(u, sizeof u, "https://raw.githubusercontent.com/libretro/libretro-database/ebd053693daaf0b355afad39ef9a0d4d0c892f2f/cht/Sony%%20-%%20PlayStation/%s.cht", k);
  Puffer p; return holen(u, &p, 8 << 20, f, fn) ? p.d : NULL;
}
bool quelle_dazu(const char *ein, int system, char *msg, size_t n) {
  char q[400]; if (system != C64) strcpy(q, system == PS2 ? "ps2 " : "ps1 "); if (!erkennen(ein, system != C64 ? q + 4 : q, sizeof q - 4, msg, n)) return false;
  Liste l = {0}; bool ok = quelle_lesen(&l, q, msg, n); int k = l.n; free(l.a); if (!ok) return false;
  netz_sperren();
  for (int i = 0; i < quellen_n; i++) if (!strcmp(ohne_ps1(quellen[i]), ohne_ps1(q))) { bool gleich = !strcmp(quellen[i], q); if (!gleich) { T(quellen[i], q); quellen_sichern(); } netz_freigeben(); snprintf(msg, n, gleich ? "Diese Quelle ist schon eingetragen" : "Die Quelle gehört jetzt zu %s", system == PS2 ? "PS2" : system == PS1 ? "PS1" : "C64"); if (!gleich) netz_neu_laden(); return !gleich; }
  ok = quellen_n < QUELLEN_MAX; if (ok) { T(quellen[quellen_n], q); quellen_n++; quellen_sichern(); } netz_freigeben();
  if (!ok) { snprintf(msg, n, "Mehr als %d Quellen gehen nicht", QUELLEN_MAX); return false; }
  snprintf(msg, n, k == 1 ? "Quelle eingetragen: 1 Datei" : "Quelle eingetragen: %d Dateien", k); netz_neu_laden(); return true;
}
void quelle_weg(int i) {
  netz_sperren(); if (i >= 0 && i < quellen_n) { memmove(quellen[i], quellen[i + 1], (quellen_n - i - 1) * sizeof *quellen); quellen_n--; quellen_sichern(); } netz_freigeben();
  netz_neu_laden();
}
void netz_start(void) {
  curl_global_init(CURL_GLOBAL_DEFAULT); { char c[PFAD + 32]; snprintf(c, sizeof c, "%s/cover/geholt", basis); ordner_anlegen(c); }
  char p[PFAD + 32]; snprintf(p, sizeof p, "%s/quellen.txt", basis); char *d = datei_lesen(p, NULL), msg[100];
  if (d) { for (char *s = strtok(d, "\r\n"); s && quellen_n < QUELLEN_MAX; s = strtok(NULL, "\r\n")) { bool p = ohne_ps1(s) != s; if (p) snprintf(quellen[quellen_n], 5, "%.4s", s); if (erkennen(ohne_ps1(s), quellen[quellen_n] + 4 * p, 396, msg, sizeof msg)) quellen_n++; } free(d); }
  netz_neu_laden();
}
