// PS2: Die Spiele laufen in der eigenen App PS5SX2 (PCSX2 fuer die PS5). Fox Emulator verwaltet sie und startet sie dort.
#include "fox.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#define TITEL "PPSA99203"
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
static bool ordner_da(const char *p) { struct stat s; return stat(p, &s) == 0 && S_ISDIR(s.st_mode); }
const char *ps2_wurzel(void) { // gemeinsamer Ordner mit PS5SX2
#ifdef FOX_TEST
  static char t[PFAD + 16]; snprintf(t, sizeof t, "%s/PCSX2", basis); return t;
#else
  return "/data/PCSX2";
#endif
}
bool ps2_installiert(void) {
  char p[PFAD + 32]; snprintf(p, sizeof p, "%s/logs", ps2_wurzel()); if (ordner_da(p)) return true;
#ifndef FOX_TEST
  static const char *const O[] = {"/data/homebrew/" TITEL, "/user/app/" TITEL}; for (int i = 0; i < 2; i++) if (ordner_da(O[i])) return true;
#endif
  return false;
}
static bool endet(const char *n, const char *e) { size_t a = strlen(n), b = strlen(e); return a > b && !strcasecmp(n + a - b, e); }
bool ps2_format(const char *n) { return endet(n, ".iso") || endet(n, ".chd") || endet(n, ".cso") || endet(n, ".zso"); }
bool ps2_pfad(const char *p) { // liegt die Datei in einem Ordner, in dem PS5SX2 sucht?
  if (!ps2_format(p)) return false; if (strcasestr(p, "/PCSX2/games/") || strcasestr(p, "/PS5SX2/games/")) return true;
  if (strncmp(p, "/mnt/", 5)) return false; const char *s = strchr(p + 5, '/'); return s && !strncasecmp(s, "/games/", 7); }
bool ps2_zielpfad(const char *name, char *o, size_t n) {
  char s[200], d[PFAD + 16]; size_t j = 0; name = basisname(name); while (*name == '.' || *name == ' ') name++; size_t l = strlen(name); if (l > 180) name += l - 180; while (((unsigned char)*name & 0xC0) == 0x80) name++;
  for (; *name && j < sizeof s - 1; name++) { unsigned char c = *name; s[j++] = c < 32 || strchr("\\/:*?\"<>|", c) ? '_' : (char)c; } s[j] = 0; if (!ps2_format(s)) return false;
  snprintf(d, sizeof d, "%s/games", ps2_wurzel()); return ordner_anlegen(d) && snprintf(o, n, "%s/%s", d, s) < (int)n;
}
// Liest SYSTEM.CNF aus einer ISO-Datei. BOOT2 heisst PS2, BOOT heisst PS1. Dahinter steht die Nummer des Spiels
bool ps2_lesen(const char *p, char *nummer, size_t n) {
  if (nummer) *nummer = 0; if (!endet(p, ".iso")) return false; FILE *f = fopen(p, "rb"); if (!f) return false; enum { S = 2048 }; unsigned char b[2048]; bool ja = false;
  if (!fseeko(f, 16 * (off_t)S, SEEK_SET) && fread(b, 1, S, f) == S && !memcmp(b + 1, "CD001", 5)) {
    uint32_t ort = b[158] | b[159] << 8 | b[160] << 16 | (uint32_t)b[161] << 24, lang = b[166] | b[167] << 8 | b[168] << 16 | (uint32_t)b[169] << 24; if (lang > 1 << 16) lang = 1 << 16;
    for (uint32_t k = 0; k * S < lang; k++) { if (fseeko(f, (off_t)(ort + (uint64_t)k) * (off_t)S, SEEK_SET) || fread(b, 1, S, f) != S) break;
      for (unsigned i = 0; i + 33 < S && b[i];) { unsigned r = b[i], nl = b[i + 32]; if (i + r > S || r < 33 + nl) break;
        if (nl >= 10 && !strncasecmp((char *)b + i + 33, "SYSTEM.CNF", 10)) { uint32_t o = b[i + 2] | b[i + 3] << 8 | b[i + 4] << 16 | (uint32_t)b[i + 5] << 24; char c[2049]; size_t g;
          if (fseeko(f, (off_t)o * (off_t)S, SEEK_SET)) goto zu; g = fread(c, 1, S, f); c[g] = 0; char *q = strcasestr(c, "BOOT2"); ja = q != NULL;
          if (q && nummer) { q[strcspn(q, "\r\n")] = 0; char *a = strrchr(q, '\\'); if (!a) a = strrchr(q, ':'); if (a) { size_t j = 0; for (a++; *a && *a != ';' && j + 1 < n; a++) { if (*a == '.') continue; char z = *a == '_' ? '-' : *a; nummer[j++] = z >= 'a' && z <= 'z' ? z - 32 : z; } nummer[j] = 0; if (strspn(nummer, "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-") != j) *nummer = 0; } }
          goto zu; }
        i += r; } } }
zu: fclose(f); return ja;
}
// Eine ISO, die sich als PS2-Spiel herausstellt, kommt zu PS5SX2
bool ps2_einsortieren(char *p, size_t n) { char z[PFAD]; if (ps2_pfad(p)) return true; if (!ps2_lesen(p, NULL, 0) || !ps2_zielpfad(p, z, sizeof z) || rename(p, z)) return false; snprintf(p, n, "%s", z); return true; }
// Cover: neben dem Spiel oder das, was PS5SX2 schon hat
bool ps2_cover(const char *sp, char *o, size_t n) {
  static char von[PFAD], erg[PFAD + 300]; static bool da; static time_t zeit; if (!strcmp(von, sp) && time(NULL) - zeit < 5) { if (da) snprintf(o, n, "%s", erg); return da; }
  snprintf(von, sizeof von, "%s", sp); zeit = time(NULL); da = false; char nr[32], b[PFAD]; snprintf(b, sizeof b, "%s", sp); char *k = strrchr(b, '.'); if (!k) return false; *k = 0; ps2_lesen(sp, nr, sizeof nr); const char *stamm = basisname(b), *w = ps2_wurzel(); static const char *const E[] = {".jpg", ".png", ".jpeg"};
  if (!*nr) { const char *s = stamm; for (; *s; s++) if (!strncasecmp(s, "SL", 2) || !strncasecmp(s, "SC", 2)) { int q = 0; if (sscanf(s + 4, "-%5d", &q) == 1 && q > 9999) { snprintf(nr, sizeof nr, "%.10s", s); for (char *c = nr; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32; break; } } }
  for (int i = 0; i < 3 && !da; i++) { snprintf(erg, sizeof erg, "%s%s", b, E[i]); da = datei_da(erg); if (!da) { snprintf(erg, sizeof erg, "%s/covers/%.200s%s", w, stamm, E[i]); da = datei_da(erg); } if (!da && *nr) { snprintf(erg, sizeof erg, "%s/covers/%s%s", w, nr, E[i]); da = datei_da(erg); } }
  if (!da && *nr) { snprintf(erg, sizeof erg, "%s/cache/covers/%s.jpg", w, nr); da = datei_da(erg); }
  if (da) snprintf(o, n, "%s", erg); return da;
}
// PS5SX2 liest beim Start logs/disc-launch.txt und startet das Spiel darin. Geoeffnet wird die App ueber websrv, das dabei Fox Emulator beendet.
bool ps2_starten(const char *spiel, char *msg, size_t n) {
  if (!ps2_installiert()) { snprintf(msg, n, "PS5SX2 ist noch nicht installiert"); return false; }
  char o[PFAD + 32], z[PFAD + 64]; snprintf(o, sizeof o, "%s/logs", ps2_wurzel()); ordner_anlegen(o); snprintf(z, sizeof z, "%s/disc-launch.txt", o); snprintf(o, sizeof o, "%s\n", spiel);
  if (!datei_schreiben(z, o, strlen(o))) { snprintf(msg, n, "Die Startdatei für PS5SX2 ließ sich nicht schreiben"); return false; }
  int port = 8080;
#ifdef FOX_TEST
  if (getenv("FOX_WEBSRV")) port = atoi(getenv("FOX_WEBSRV"));
#endif
  int s = socket(AF_INET, SOCK_STREAM, 0); struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef __FreeBSD__
  a.sin_len = sizeof a;
#endif
  struct timeval tv = {8, 0}; bool ok = false; char r[64] = "";
  if (s >= 0) { setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); static const char Q[] = "GET /launch?titleId=" TITEL " HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n";
    if (!connect(s, (struct sockaddr *)&a, sizeof a) && send(s, Q, sizeof Q - 1, MSG_NOSIGNAL) == (ssize_t)sizeof Q - 1) { ssize_t g = recv(s, r, sizeof r - 1, 0); r[g > 0 ? g : 0] = 0; ok = strstr(r, " 200") != NULL; } close(s); }
  log_zeile("ps2: %s, websrv: %.12s", spiel, *r ? r : "keine Antwort");
  snprintf(msg, n, ok ? "PS5SX2 startet …" : "Öffne PS5SX2 jetzt selbst, dein Spiel startet dort von allein"); return ok;
}
