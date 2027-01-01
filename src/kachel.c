// Kachel auf dem Startbildschirm: Sie oeffnet die Fox-Startseite ueber websrv, und die startet die App
#include "fox.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
extern const unsigned char a_start[], a_icon[], a_helfer[]; extern const unsigned a_start_n, a_icon_n, a_helfer_n;
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static int stand; static char meldung[300];
static void setzen(int s, const char *t) { pthread_mutex_lock(&m); stand = s; snprintf(meldung, sizeof meldung, "%s", t); pthread_mutex_unlock(&m); log_zeile("kachel: %s", t); }
int kachel_stand(char *t, size_t n) { pthread_mutex_lock(&m); int s = stand; snprintf(t, n, "%s", meldung); pthread_mutex_unlock(&m); return s; }
bool kachel_da(void) {
#ifdef FOX_TEST
  return false;
#else
  return datei_da("/user/app/" KACHEL_ID "/sce_sys/param.json");
#endif
}
// Anfrage an websrv. Antwort landet in r, -1 = keine Verbindung, sonst der HTTP-Status
int websrv_fragen(const char *weg, char *r, size_t n, int sek) {
  int port = 8080, s = socket(AF_INET, SOCK_STREAM, 0), code = -1;
#ifdef FOX_TEST
  if (getenv("FOX_WEBSRV")) port = atoi(getenv("FOX_WEBSRV"));
#endif
  struct sockaddr_in a; memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons((uint16_t)port); a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
#ifdef __FreeBSD__
  a.sin_len = sizeof a;
#endif
  *r = 0; if (s < 0) return -1; struct timeval tv = {sek, 0}; setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
  char q[3 * PFAD * 3 + 200]; int l = snprintf(q, sizeof q, "GET %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n\r\n", weg); size_t k = 0;
  if (l < (int)sizeof q && !connect(s, (struct sockaddr *)&a, sizeof a) && send(s, q, l, MSG_NOSIGNAL) == l) { ssize_t g; code = 0; while (k + 1 < n && (g = recv(s, r + k, n - 1 - k, 0)) > 0) { k += g; r[k] = 0; } if (k > 12 && !strncmp(r, "HTTP/1.", 7)) code = atoi(r + 9); }
  close(s); return code;
}
static void kodieren(const char *s, char *o, size_t n) { size_t j = 0; for (; *s && j + 4 < n; s++) { unsigned char c = *s; if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("/._-", c)) o[j++] = c; else j += sprintf(o + j, "%%%02X", c); } o[j] = 0; }
void kachel_start(void) { // Startseite neben der App aktuell halten
  char p[PFAD + 32]; snprintf(p, sizeof p, "%s/start.html", basis); size_t n = 0; char *d = datei_lesen(p, &n); if (!d || n != a_start_n || memcmp(d, a_start, n)) datei_schreiben(p, a_start, a_start_n); free(d); }
static void *lauf(void *u) {
  (void)u; char o[PFAD + 32], p[PFAD + 64], k[3 * PFAD], t[3 * PFAD + 400], w[3 * PFAD * 2 + 200]; static char r[4096]; snprintf(o, sizeof o, "%s/kachel", basis); bool ok = ordner_anlegen(o); kachel_start();
  kodieren(basis, k, sizeof k); int l = snprintf(t, sizeof t, "{\n  \"titleId\": \"" KACHEL_ID "\",\n  \"deeplinkUri\": \"http://127.0.0.1:8080/fs%s/start.html\",\n  \"localizedParameters\": {\n    \"defaultLanguage\": \"en-US\",\n    \"en-US\": { \"titleName\": \"" APP_NAME "\" }\n  }\n}\n", k);
  snprintf(p, sizeof p, "%s/param.json", o); ok = ok && datei_schreiben(p, t, l); snprintf(p, sizeof p, "%s/icon0.png", o); ok = ok && datei_schreiben(p, a_icon, a_icon_n); snprintf(p, sizeof p, "%s/FoxKachel.elf", o); ok = ok && datei_schreiben(p, a_helfer, a_helfer_n);
  if (!ok) { setzen(3, "Die Dateien ließen sich nicht schreiben"); return NULL; }
  if (strchr(basis, ' ')) { setzen(3, "Der Ordner der App darf kein Leerzeichen im Namen haben"); return NULL; }
  kodieren(o, k, sizeof k); snprintf(w, sizeof w, "/elfldr?pipe=1&elf=%s/FoxKachel.elf&cwd=%s&args=%s", k, k, k); int code = websrv_fragen(w, r, sizeof r, 30); char *e = strstr(r, "FOXKACHEL "); char wo[20] = ""; unsigned z = 0;
  if (e && sscanf(e, "FOXKACHEL %19s %x", wo, &z) == 2) { if (!strcmp(wo, "fertig")) setzen(2, "Die Kachel liegt jetzt auf dem Startbildschirm"); else { snprintf(t, sizeof t, "Die PS5 hat abgelehnt (%s, %x)", wo, z); setzen(3, t); } }
  else if (code < 0) setzen(3, "websrv antwortet nicht"); else { snprintf(t, sizeof t, "Der Helfer hat nicht geantwortet (%d)", code); setzen(3, t); }
  return NULL;
}
void kachel_anlegen(void) {
  char t[8]; if (kachel_stand(t, sizeof t) == 1) return; setzen(1, "Kachel wird angelegt …"); pthread_t f; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 1 << 20);
  if (pthread_create(&f, &a, lauf, NULL)) setzen(3, "Das ging gerade nicht"); else pthread_detach(f); pthread_attr_destroy(&a);
}
