// Holt neue Versionen der App von GitHub und installiert sie. Spiele und Spielstaende bleiben unangetastet.
#include "fox.h"
#include "cJSON.h"
#include <archive.h>
#include <archive_entry.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define VERSION_URL "https://raw.githubusercontent.com/Djlover007/Fox-Emulator-PS5/main/update/version.json"
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static int stand; static char text[300]; static bool laeuft;
static void setze(int s, const char *t) { pthread_mutex_lock(&m); stand = s; snprintf(text, sizeof text, "%s", t); pthread_mutex_unlock(&m); log_zeile("update: %s", t); }
int update_stand(char *t, size_t n) { pthread_mutex_lock(&m); int s = stand; if (t) snprintf(t, n, "%s", text); pthread_mutex_unlock(&m); return s; }
static int vergleich(const char *a, const char *b) { // 2.10 ist neuer als 2.9
  int x[3] = {0}, y[3] = {0}; if (*a == 'v') a++; if (sscanf(a, "%d.%d.%d", x, x + 1, x + 2) < 1) return -1; sscanf(b, "%d.%d.%d", y, y + 1, y + 2);
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1; return 0; }
// Nur diese Dateien darf ein Update ersetzen
static bool erlaubt(const char *p) { if (strstr(p, "..") || *p == '/') return false; static const char *const G[] = {"eboot.elf", "homebrew.js", "ANLEITUNG.txt", "LICENSE"}; for (int i = 0; i < 4; i++) if (!strcmp(p, G[i])) return true;
  const char *r = !strncmp(p, "cover/", 6) ? p + 6 : !strncmp(p, "sce_sys/", 8) ? p + 8 : NULL; return r && *r && !strchr(r, '/') && !strchr(r, '\\'); }
static bool auspacken(const char *zip, char (*liste)[200], int *n) {
  struct archive *a = archive_read_new(); struct archive_entry *e; bool ok = a != NULL; *n = 0; if (!a) return false; archive_read_support_format_zip(a);
  ok = archive_read_open_filename(a, zip, 65536) == ARCHIVE_OK; int r;
  while (ok && (r = archive_read_next_header(a, &e)) != ARCHIVE_EOF) { if (r < ARCHIVE_WARN) { ok = false; break; } if (archive_entry_filetype(e) != AE_IFREG) continue;
    const char *p = archive_entry_pathname_utf8(e); if (!p) p = archive_entry_pathname(e); p = p ? strchr(p, '/') : NULL; if (!p || !erlaubt(++p) || strlen(p) > 190 || *n >= 400) continue;
    char z[PFAD + 300]; snprintf(z, sizeof z, "%s/.update/%s", basis, p); char *s = strrchr(z, '/'); *s = 0; ordner_anlegen(z); *s = '/'; FILE *f = fopen(z, "wb"); if (!f) { ok = false; break; }
    char b[32768]; la_ssize_t k; while ((k = archive_read_data(a, b, sizeof b)) > 0) if (fwrite(b, 1, k, f) != (size_t)k) { k = -1; break; } if (fclose(f) || k < 0) { ok = false; break; }
    snprintf(liste[(*n)++], 200, "%s", p); }
  archive_read_free(a); return ok && *n > 0;
}
static bool elf_ok(const char *p) { struct stat s; char k[4] = ""; FILE *f = fopen(p, "rb"); if (!f) return false; bool ok = fread(k, 1, 4, f) == 4 && !memcmp(k, "\x7f" "ELF", 4); fclose(f); return ok && !stat(p, &s) && s.st_size > 1 << 20; }
static bool einbauen(const char *zip, char *fehler, size_t fn) {
  static char liste[400][200]; int n; char a[PFAD + 300], b[PFAD + 300]; bool ok = auspacken(zip, liste, &n); snprintf(a, sizeof a, "%s/.update/eboot.elf", basis);
  if (ok && !elf_ok(a)) ok = false; if (!ok) snprintf(fehler, fn, "Das Update ist beschädigt und wurde nicht eingebaut");
  // Programm zuletzt, damit bei Abbruch die alte Version startfaehig bleibt. Die alte bleibt als eboot.alt liegen.
  for (int i = 0; ok && i < n; i++) { if (!strcmp(liste[i], "eboot.elf")) continue; snprintf(a, sizeof a, "%s/.update/%s", basis, liste[i]); snprintf(b, sizeof b, "%s/%s", basis, liste[i]); char *s = strrchr(b, '/'); *s = 0; ordner_anlegen(b); *s = '/'; rename(a, b); }
  if (ok) { char alt[PFAD + 32]; snprintf(a, sizeof a, "%s/.update/eboot.elf", basis); snprintf(b, sizeof b, "%s/eboot.elf", basis); snprintf(alt, sizeof alt, "%s/eboot.alt", basis); unlink(alt); if (link(b, alt)) { size_t g; char *d = datei_lesen(b, &g); if (d) datei_schreiben(alt, d, g); free(d); }
    chmod(a, 0777); ok = rename(a, b) == 0; if (!ok) snprintf(fehler, fn, "Das Update konnte nicht gespeichert werden"); }
  for (int i = 0; i < n; i++) { snprintf(a, sizeof a, "%s/.update/%s", basis, liste[i]); unlink(a); } for (const char *const *o = (const char *const[]){"/cover", "/sce_sys", "", NULL}; *o; o++) { snprintf(a, sizeof a, "%s/.update%s", basis, *o); rmdir(a); }
  return ok;
}
static void *faden(void *u) {
  bool von_hand = u != NULL; char f[300], t[300], z[PFAD + 32]; snprintf(z, sizeof z, "%s/eboot.elf", basis); const char *url = VERSION_URL;
#ifdef FOX_TEST
  if (getenv("FOX_UPDATE")) url = getenv("FOX_UPDATE");
#endif
  char *j = NULL;
  if (!datei_da(z)) setze(von_hand ? 4 : 0, "Updates gehen nur, wenn die App auf der Konsole liegt, nicht auf USB");
  else if (!(j = netz_text(url, f, sizeof f))) { snprintf(t, sizeof t, "Keine Update-Auskunft: %s", f); setze(von_hand ? 4 : 0, t); }
  else {
    cJSON *o = cJSON_Parse(j); const char *v = cJSON_GetStringValue(cJSON_GetObjectItem(o, "version")), *d = cJSON_GetStringValue(cJSON_GetObjectItem(o, "url")), *s = cJSON_GetStringValue(cJSON_GetObjectItem(o, "sha256"));
    if (!v || !d || !s || strlen(s) != 64 || strncmp(d, url, 19)) setze(4, "Die Update-Auskunft ist unvollständig");
    else if (vergleich(v, FOX_VERSION) <= 0) setze(1, "Du hast die neueste Version");
    else {
      snprintf(t, sizeof t, "Version %.20s wird geladen", v); setze(2, t); snprintf(z, sizeof z, "%s/update.zip", basis);
      if (!netz_datei(d, z, s, f, sizeof f) || !einbauen(z, f, sizeof f)) setze(4, f); else { snprintf(t, sizeof t, "Version %.20s ist eingebaut. Starte die App neu", v); setze(3, t); } unlink(z);
    }
    cJSON_Delete(o); free(j); }
  pthread_mutex_lock(&m); laeuft = false; pthread_mutex_unlock(&m); return NULL;
}
void update_suchen(bool von_hand) {
  pthread_mutex_lock(&m); bool los = !laeuft && stand != 3; if (los) laeuft = true; pthread_mutex_unlock(&m); if (!los) return; if (von_hand) setze(2, "Suche nach Updates");
  pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 2 << 20); if (pthread_create(&t, &a, faden, von_hand ? (void *)1 : NULL)) { pthread_mutex_lock(&m); laeuft = false; pthread_mutex_unlock(&m); } else pthread_detach(t); pthread_attr_destroy(&a);
}
