// Kleiner Webserver fuer die Handy-Seite. Nur mit dem Schluessel aus dem QR-Code nutzbar.
#include "fox.h"
#include "cJSON.h"
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <openssl/rand.h>
extern const unsigned char a_handy[]; extern const unsigned a_handy_n;
static int hoeren = -1, port; static char schluessel[17]; static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
static bool neu_da, gesehen; static char wunsch[PFAD];

static void antwort(int s, int code, const char *typ, const void *d, size_t n) {
  char h[400]; int k = snprintf(h, sizeof h, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n", code, code == 200 ? "OK" : "Fehler", typ, n);
  if (send(s, h, k, MSG_NOSIGNAL) != k) return;
  const char *c = d; while (n) { ssize_t w = send(s, c, n, MSG_NOSIGNAL); if (w <= 0) return; c += w; n -= w; }
}
static void meldung(int s, int code, bool ok, const char *t) {
  cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", ok); cJSON_AddStringToObject(o, "text", t);
  char *j = cJSON_PrintUnformatted(o); cJSON_Delete(o); if (j) antwort(s, code, "application/json; charset=utf-8", j, strlen(j)); free(j);
}
static int hx(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static bool param(const char *q, const char *k, char *o, size_t n) {
  size_t kl = strlen(k); o[0] = 0;
  while (q && *q) { if (!strncmp(q, k, kl) && q[kl] == '=') { q += kl + 1; size_t j = 0;
      for (; *q && *q != '&' && j + 1 < n; q++) { if (*q == '%' && hx(q[1]) >= 0 && hx(q[2]) >= 0) { char c = hx(q[1]) * 16 + hx(q[2]); if (!c) return false; o[j++] = c; q += 2; } else o[j++] = *q == '+' ? ' ' : *q; }
      o[j] = 0; return true; }
    q = strchr(q, '&'); if (q) q++; }
  return false;
}
static bool erlaubter_pfad(const char *p) {  // nur Spiele aus dem App-Ordner
  char w[PFAD + 16]; snprintf(w, sizeof w, "%s/spiele/", basis); return (!strncmp(p, w, strlen(w)) || (snprintf(w, sizeof w, "%s/games/", ps2_wurzel()) > 0 && !strncmp(p, w, strlen(w)))) && !strstr(p, "/../") && bib_endung_ok(p) && datei_da(p);
}
#include <dirent.h>
static void liste_ordner(cJSON *arr, const char *o, const char *anzeige, int y, int tiefe) {
  DIR *d = opendir(o); if (!d) return; bool cue = false, m3u = false; struct dirent *e;
  if (y == PS1) { while ((e = readdir(d))) { const char *x = strrchr(e->d_name, '.'); if (!x || *e->d_name == '.') continue; cue |= !strcasecmp(x, ".cue"); m3u |= tiefe && !strcasecmp(x, ".m3u"); } rewinddir(d); }
  while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; char p[PFAD + 400]; snprintf(p, sizeof p, "%s/%s", o, e->d_name); struct stat st; if (stat(p, &st)) continue;
    if (S_ISDIR(st.st_mode)) { if (y == PS1 && tiefe < 2) liste_ordner(arr, p, anzeige, y, tiefe + 1); continue; }
    const char *x = strrchr(e->d_name, '.'); int k = bib_system(e->d_name); if (k < 0 || (k != y && k != SYS_N) || (m3u && strcasecmp(x, ".m3u")) || (cue && (!strcasecmp(x, ".bin") || !strcasecmp(x, ".img")))) continue;
    cJSON *q = cJSON_CreateObject(); cJSON_AddStringToObject(q, "name", tiefe ? basisname(o) : e->d_name); cJSON_AddStringToObject(q, "ordner", anzeige); cJSON_AddStringToObject(q, "pfad", p); cJSON_AddItemToArray(arr, q); }
  closedir(d);
}
static void liste(cJSON *arr) {
  static const char *const O[][2] = {{"Disketten", "C64, Diskette"}, {"Kassetten", "C64, Kassette"}, {"Module", "C64, Modul"}, {"Programme", "C64, Programm"}, {"Archive", "Archiv"}, {"Demos", "C64, Demo"}, {"PS1/Spiele", "PS1"}, {"PS1/Demos", "PS1, Demo"}};
  for (int i = 0; i < 8; i++) { char o[PFAD + 64]; snprintf(o, sizeof o, "%s/spiele/%s", basis, O[i][0]); liste_ordner(arr, o, O[i][1], i < 6 ? C64 : PS1, 0); }
  char o[PFAD + 64]; snprintf(o, sizeof o, "%s/games", ps2_wurzel()); DIR *d = opendir(o); struct dirent *e; if (!d) return; // PS2
  while ((e = readdir(d))) { if (*e->d_name == '.' || !ps2_format(e->d_name)) continue; char p[PFAD + 400]; snprintf(p, sizeof p, "%s/%s", o, e->d_name); cJSON *q = cJSON_CreateObject(); cJSON_AddStringToObject(q, "name", e->d_name); cJSON_AddStringToObject(q, "ordner", "PS2"); cJSON_AddStringToObject(q, "pfad", p); cJSON_AddItemToArray(arr, q); } closedir(d);
}
static void empfangen(int s, const char *name, bool demo, bool ps2, const char *zu, char *rest, size_t rn, long lang) {
  char z[PFAD], t[PFAD + 48], msg[400];
  if (lang <= 0 || lang > (bib_ist_archiv(name) || ps2_format(name) ? 9L << 30 : bib_ist_bild(name) ? 64L << 20 : bib_system(name) == PS1 ? 1200L << 20 : 64L << 20)) { meldung(s, 413, false, "Die Datei ist leer oder zu groß (C64 bis 64 MB, PS1 bis 1,2 GB, PS2 bis 9 GB)"); return; }
  if (bib_ist_bild(name)) { // Cover: gehoert zu einem vorhandenen Spiel
    if (!erlaubter_pfad(zu)) { meldung(s, 400, false, "Bitte zuerst das Spiel schicken und dann dort auf „Cover“ tippen"); return; }
    snprintf(z, sizeof z, "%.1000s", zu); strcpy(strrchr(z, '.'), !strcasecmp(strrchr(name, '.'), ".png") ? ".png" : ".jpg");
  } else if (ps2 && ps2_format(name) ? !ps2_zielpfad(name, z, sizeof z) : !bib_zielpfad(name, demo, z, sizeof z)) { meldung(s, 415, false, "Dieses Format geht nicht (C64: D64, G64, D71, D81, T64, TAP, CRT, PRG, P00. PS1: CUE mit BIN, CHD, PBP, ISO, IMG, EXE. PS2: ISO, CHD, CSO, ZSO. Gepackt: ZIP, 7z, RAR)"); return; }
  static int nr; pthread_mutex_lock(&m); int meine = ++nr; pthread_mutex_unlock(&m);
  snprintf(t, sizeof t, "%s.%d.teil", z, meine); FILE *f = fopen(t, "wb"); if (!f) { meldung(s, 500, false, "Auf der PS5 konnte nicht gespeichert werden"); return; }
  if (rn > (size_t)lang) rn = lang;
  bool ok = fwrite(rest, 1, rn, f) == rn; long offen = lang - (long)rn; char b[32768];
  while (ok && offen > 0) { ssize_t r = recv(s, b, offen < (long)sizeof b ? (size_t)offen : sizeof b, 0); if (r <= 0) { ok = false; break; } ok = fwrite(b, 1, r, f) == (size_t)r; offen -= r; }
  ok = fclose(f) == 0 && ok; if (ok) ok = rename(t, z) == 0; if (!ok) { unlink(t); meldung(s, 500, false, "Übertragung abgebrochen"); return; }
  msg[0] = 0; if (bib_ist_archiv(z)) { char h[PFAD]; bool gut = archiv_auspacken(z, z, demo, ps2, h, sizeof h, msg, sizeof msg) > 0; unlink(z); if (!gut) { meldung(s, 200, false, msg); return; } snprintf(z, sizeof z, "%s", h); }
  { char bm[200]; int bi = bios_einsortieren(z, bm, sizeof bm); if (bi) { meldung(s, 200, bi > 0, bm); return; } }
  pthread_mutex_lock(&m); neu_da = true; pthread_mutex_unlock(&m);
  ps2_einsortieren(z, sizeof z); if (*msg) {} else if (bib_ist_bild(z)) snprintf(msg, sizeof msg, "Cover gespeichert"); else if (bib_system_pfad(z) == PS2) snprintf(msg, sizeof msg, "%s liegt jetzt bei den PS2-Spielen", basisname(z)); else if (bib_system_pfad(z) == PS1) snprintf(msg, sizeof msg, "%s liegt jetzt bei den PS1-Spielen", basisname(z)); else snprintf(msg, sizeof msg, "%s liegt jetzt im Ordner „%s“", basisname(z), demo ? "Demos" : bib_ordner(z));
  cJSON *o = cJSON_CreateObject(); cJSON_AddBoolToObject(o, "ok", true); cJSON_AddStringToObject(o, "text", msg); cJSON_AddStringToObject(o, "pfad", z);
  char *j = cJSON_PrintUnformatted(o); cJSON_Delete(o); if (j) antwort(s, 200, "application/json; charset=utf-8", j, strlen(j)); free(j);
}
static void *bedienen(void *u) {
  int s = (int)(intptr_t)u; char h[16384]; size_t n = 0; char *ende = NULL;
  struct timeval tv = {20, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  while (n < sizeof h - 1) { ssize_t r = recv(s, h + n, sizeof h - 1 - n, 0); if (r <= 0) goto zu; n += r; h[n] = 0; if ((ende = strstr(h, "\r\n\r\n"))) break; }
  if (!ende) goto zu;
  *ende = 0; char *rest = ende + 4; size_t rn = n - (rest - h);
  char art[8], ziel[4096]; if (sscanf(h, "%7s %4095s", art, ziel) != 2) goto zu;
  long lang = -1; for (char *z = strstr(h, "\r\n"); z; z = strstr(z + 2, "\r\n")) if (!strncasecmp(z + 2, "content-length:", 15)) lang = atol(z + 17);
  char *q = strchr(ziel, '?'); if (q) *q++ = 0;
  char k[32], w[2048]; param(q, "k", k, sizeof k);
  if (strlen(k) != 16 || CRYPTO_memcmp(k, schluessel, 16)) { const char *t = "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><body style='font:18px sans-serif;background:#0c0c0f;color:#eee;padding:2em'>Bitte den QR-Code in Fox Emulator auf dem Fernseher neu scannen."; antwort(s, 403, "text/html; charset=utf-8", t, strlen(t)); goto zu; }
  pthread_mutex_lock(&m); gesehen = true; pthread_mutex_unlock(&m);
  bool post = !strcmp(art, "POST");
  if (!post && !strcmp(ziel, "/")) antwort(s, 200, "text/html; charset=utf-8", a_handy, a_handy_n);
  else if (!post && !strcmp(ziel, "/api/stand")) {
    cJSON *o = cJSON_CreateObject(), *a = cJSON_AddArrayToObject(o, "spiele"); liste(a); a = cJSON_AddArrayToObject(o, "quellen");
    netz_sperren(); for (int i = 0; i < quellen_n; i++) cJSON_AddItemToArray(a, cJSON_CreateString(quellen[i])); netz_freigeben();
    char *j = cJSON_PrintUnformatted(o); cJSON_Delete(o); if (j) antwort(s, 200, "application/json; charset=utf-8", j, strlen(j)); free(j); }
  else if (post && !strcmp(ziel, "/api/datei")) { if (param(q, "name", w, sizeof w)) { char zu[PFAD], dm[8], ps[8]; param(q, "ps2", ps, sizeof ps); param(q, "zu", zu, sizeof zu); param(q, "demo", dm, sizeof dm); empfangen(s, w, *dm == '1', *ps == '1', zu, rest, rn, lang); } else meldung(s, 400, false, "Name fehlt"); }
  else if (post && !strcmp(ziel, "/api/start")) { if (param(q, "pfad", w, sizeof w) && erlaubter_pfad(w)) { pthread_mutex_lock(&m); snprintf(wunsch, sizeof wunsch, "%s", w); pthread_mutex_unlock(&m); meldung(s, 200, true, "Startet auf der PS5"); } else meldung(s, 404, false, "Spiel nicht gefunden"); }
  else if (post && !strcmp(ziel, "/api/quelle")) { char msg[300]; if (param(q, "url", w, sizeof w)) { char y[8]; param(q, "system", y, sizeof y); bool ok = quelle_dazu(w, !strcmp(y, "ps2") ? PS2 : !strcmp(y, "ps1") ? PS1 : C64, msg, sizeof msg); meldung(s, 200, ok, msg); } else meldung(s, 400, false, "Adresse fehlt"); }
  else if (post && !strcmp(ziel, "/api/quelle-weg")) { param(q, "q", w, sizeof w); int t = -1; netz_sperren(); for (int i = 0; i < quellen_n; i++) if (!strcmp(quellen[i], w)) t = i; netz_freigeben(); if (t >= 0) quelle_weg(t); meldung(s, 200, t >= 0, t >= 0 ? "Quelle entfernt" : "Quelle nicht gefunden"); }
  else if (post && !strcmp(ziel, "/api/code")) { char nm[200], c[PFAD], msg[300]; param(q, "name", nm, sizeof nm); // Action-Replay-Code zu einem PS1-Spiel
    if (!param(q, "pfad", w, sizeof w) || !erlaubter_pfad(w) || bib_system_pfad(w) != PS1) meldung(s, 404, false, "Spiel nicht gefunden");
    else if (lang <= 0 || lang > 20000) meldung(s, 413, false, "Der Code fehlt oder ist zu lang");
    else { char *t = malloc(lang + 1); size_t k = rn > (size_t)lang ? (size_t)lang : rn; if (t) { memcpy(t, rest, k); while (k < (size_t)lang) { ssize_t r = recv(s, t + k, lang - k, 0); if (r <= 0) break; k += r; } t[k] = 0; stand_pfad(c, sizeof c, w, "codes"); bool ok = codes_dazu(c, nm, t, msg, sizeof msg); free(t); meldung(s, 200, ok, msg); } } }
  else meldung(s, 404, false, "Nicht gefunden");
zu:
  shutdown(s, SHUT_RDWR); close(s); return NULL;
}
static void *server(void *u) {
  (void)u; int fehler = 0;
  while (fehler < 50) { int s = accept(hoeren, NULL, NULL); if (s < 0) { if (errno != EINTR) { fehler++; usleep(100000); } continue; } fehler = 0;
    pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 << 20); if (pthread_create(&t, &a, bedienen, (void *)(intptr_t)s)) close(s); else pthread_detach(t); pthread_attr_destroy(&a); }
  return NULL;
}
void web_start(void) {
  unsigned char r[8]; if (RAND_bytes(r, 8) != 1) { log_zeile("web: kein Zufall"); return; }
  for (int i = 0; i < 8; i++) sprintf(schluessel + i * 2, "%02x", r[i]);
  hoeren = socket(AF_INET, SOCK_STREAM, 0); if (hoeren < 0) { log_zeile("web: socket %d", errno); return; }
  int eins = 1; setsockopt(hoeren, SOL_SOCKET, SO_REUSEADDR, &eins, sizeof eins);
  for (port = 6464; port < 6474; port++) { struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
#ifdef __FreeBSD__
    a.sin_len = sizeof a;
#endif
    if (!bind(hoeren, (struct sockaddr *)&a, sizeof a) && !listen(hoeren, 8)) break; }
  pthread_t t; if (port == 6474 || pthread_create(&t, NULL, server, NULL)) { log_zeile("web: kein Port frei (%d)", errno); close(hoeren); hoeren = -1; return; }
  pthread_detach(t); log_zeile("web: Port %d", port);
}
static bool adresse(char *o, size_t n) {
  struct ifaddrs *l = NULL; bool ok = false;
  if (!getifaddrs(&l)) { for (struct ifaddrs *i = l; i && !ok; i = i->ifa_next) if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET) {
      uint32_t a = ntohl(((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr);
      if ((a >> 24) == 10 || (a >> 16) == 0xC0A8 || (a >> 20) == 0xAC1) { snprintf(o, n, "%u.%u.%u.%u", a >> 24, a >> 16 & 255, a >> 8 & 255, a & 255); ok = true; } } freeifaddrs(l); }
  if (ok) return true;
  int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return false; struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(53); a.sin_addr.s_addr = htonl(0x08080808);
#ifdef __FreeBSD__
  a.sin_len = sizeof a;
#endif
  socklen_t k = sizeof a; if (!connect(s, (struct sockaddr *)&a, sizeof a) && !getsockname(s, (struct sockaddr *)&a, &k)) ok = a.sin_addr.s_addr && inet_ntop(AF_INET, &a.sin_addr, o, (socklen_t)n); close(s); return ok;
}
bool web_adresse(char *o, size_t n) {
  char ip[64]; if (hoeren < 0 || !adresse(ip, sizeof ip)) return false;
  snprintf(o, n, "http://%s:%d/?k=%s", ip, port, schluessel); return true;
}
bool web_spielwunsch(char *p, size_t n) { pthread_mutex_lock(&m); bool w = wunsch[0]; if (w) { snprintf(p, n, "%s", wunsch); wunsch[0] = 0; } pthread_mutex_unlock(&m); return w; }
bool web_neu(void) { pthread_mutex_lock(&m); bool w = neu_da; neu_da = false; pthread_mutex_unlock(&m); return w; }
bool web_verbunden(void) { pthread_mutex_lock(&m); bool w = gesehen; pthread_mutex_unlock(&m); return w; }
