// Kleiner Helfer: meldet die Fox-Kachel bei der PS5 an. Liest param.json und icon0.png aus dem Ordner in argv[1].
// Der Ablauf folgt websrv und install_app aus ps5-payload-dev von John Toernblom (GPL 3 oder neuer).
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <ps5/kernel.h>
#define ORDNER "/user/app/" KACHEL_ID
int sceAppInstUtilInitialize(void);
int sceAppInstUtilAppInstallAll(void *);
static int kopieren(const char *von, const char *nach) {
  static char b[65536]; FILE *f = fopen(von, "rb"), *g = f ? fopen(nach, "wb") : NULL; size_t n; int ok = g != NULL;
  while (ok && (n = fread(b, 1, sizeof b, f)) > 0) ok = fwrite(b, 1, n, g) == n;
  if (f) fclose(f); if (g && fclose(g)) ok = 0; if (ok) chmod(nach, 0644); return ok;
}
static int fertig(const char *wo, int e) { printf("FOXKACHEL %s %x\n", wo, (unsigned)e); fflush(stdout); return e != 0; }
int main(int argc, char **argv) {
  struct stat st; int e, neu = stat(ORDNER, &st) != 0; if (argc > 1 && chdir(argv[1])) return fertig("ordner", errno);
  kernel_set_ucred_authid(-1, 0x4801000000000013L);
  if ((e = sceAppInstUtilInitialize())) return fertig("dienst", e);
  if ((mkdir(ORDNER, 0755) && errno != EEXIST) || (mkdir(ORDNER "/sce_sys", 0755) && errno != EEXIST)) return fertig("anlegen", errno);
  if (!kopieren("param.json", ORDNER "/sce_sys/param.json") || !kopieren("icon0.png", ORDNER "/sce_sys/icon0.png")) e = errno ? errno : 1;
  const char *wo = "kopieren";
  if (!e) { int (*einer)(const char *, const char *, void *) = 0; uint32_t h; wo = "anmelden"; // nicht jede Firmware nennt die Funktion beim Namen
    if (!kernel_dynlib_handle(-1, "libSceAppInstUtil.sprx", &h)) einer = (void *)kernel_dynlib_resolve(-1, h, "Wudg3Xe3heE");
    e = einer ? einer(KACHEL_ID, "/user/app/", 0) : sceAppInstUtilAppInstallAll(0); }
  if (e && neu) { unlink(ORDNER "/sce_sys/param.json"); unlink(ORDNER "/sce_sys/icon0.png"); rmdir(ORDNER "/sce_sys"); rmdir(ORDNER); }
  return fertig(e ? wo : "fertig", e);
}
