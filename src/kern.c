// Bindet die beiden Kerne ein: VICE (C64) und PCSX-ReARMed (PS1)
#include "fox.h"
#include "libretro.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

const uint32_t *bild; int bild_w, bild_h, bild_pitch; double bild_fps = 50.125, bild_aspekt = 1.4;
unsigned pad_bits[2]; int16_t pad_achse[2][4]; bool ton_stumm;
extern bool retro_ui_finalized, request_reload_restart; // aus dem Kern

typedef struct { char key[64], wert[64]; } Opt;
static Opt opt[SYS_N][256]; static int opt_n[SYS_N]; static bool opt_neu[SYS_N], warp, geladen, bereit[SYS_N]; static int frisch;
static int ks; int kern_rate = 48000; // ks = System des geladenen Spiels
// Der PS1-Kern traegt den Vorsatz ps1_, siehe ps1kern.sh
#define KERNFN(X) X(void, init, (void)) X(void, set_environment, (retro_environment_t)) X(void, set_video_refresh, (retro_video_refresh_t)) X(void, set_audio_sample, (retro_audio_sample_t)) \
  X(void, set_audio_sample_batch, (retro_audio_sample_batch_t)) X(void, set_input_poll, (retro_input_poll_t)) X(void, set_input_state, (retro_input_state_t)) X(unsigned, api_version, (void)) \
  X(void, get_system_av_info, (struct retro_system_av_info *)) X(void, set_controller_port_device, (unsigned, unsigned)) X(void, reset, (void)) X(void, run, (void)) X(size_t, serialize_size, (void)) \
  X(bool, serialize, (void *, size_t)) X(bool, unserialize, (const void *, size_t)) X(bool, load_game, (const struct retro_game_info *)) X(void, unload_game, (void)) X(void *, get_memory_data, (unsigned)) X(size_t, get_memory_size, (unsigned))
#define VOR(r, n, a) extern r ps1_retro_##n a;
KERNFN(VOR)
#define FELD(r, n, a) r (*n) a;
#define WERT_C64(r, n, a) retro_##n,
#define WERT_PS1(r, n, a) ps1_retro_##n,
static const struct { KERNFN(FELD) } K[SYS_N] = {{KERNFN(WERT_C64)}, {KERNFN(WERT_PS1)}};
static bool rgb565;
static char d_system[PFAD + 16], d_save[PFAD + 16], d_spiele[PFAD + 16];
static retro_keyboard_event_t taste_cb;
static struct retro_disk_control_ext_callback disks[SYS_N]; static bool disk_da[SYS_N];

static const char *kern_option_lesen(const char *k) {
  for (int i = 0; i < opt_n[ks]; i++) if (!strcmp(opt[ks][i].key, k)) return opt[ks][i].wert;
  return NULL;
}
static void setzen(int y, const char *k, const char *w, bool ueber) {
  int i; for (i = 0; i < opt_n[y]; i++) if (!strcmp(opt[y][i].key, k)) break;
  if (i == opt_n[y]) { if (opt_n[y] == 256) return; opt_n[y]++; snprintf(opt[y][i].key, 64, "%s", k); }
  else if (!ueber) return;
  snprintf(opt[y][i].wert, 64, "%s", w ? w : "");
}
void kern_option(int y, const char *k, const char *w) { setzen(y, k, w, true); opt_neu[y] = true; }

static void RETRO_CALLCONV kern_log(enum retro_log_level l, const char *f, ...) {
  if (l < RETRO_LOG_WARN && !getenv("FOX_DEBUG")) return;
  char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
  b[strcspn(b, "\n")] = 0; log_zeile("kern: %s", b);
}
static void av(const struct retro_system_av_info *i) {
  if (i->timing.fps > 10) bild_fps = i->timing.fps;
  if (i->timing.sample_rate > 8000) kern_rate = (int)(i->timing.sample_rate + .5);
  if (i->geometry.aspect_ratio > 0) bild_aspekt = i->geometry.aspect_ratio;
}
static bool RETRO_CALLCONV umgebung(unsigned cmd, void *d) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)d)->log = kern_log; return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)d = d_system; return true;
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = d_save; return true;
  case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY: *(const char **)d = d_spiele; return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: { enum retro_pixel_format f = *(enum retro_pixel_format *)d; if (f != RETRO_PIXEL_FORMAT_XRGB8888 && f != RETRO_PIXEL_FORMAT_RGB565) return false; rgb565 = f == RETRO_PIXEL_FORMAT_RGB565; return true; }
  case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool *)d = true; return true;
  case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)d = 1; return true;
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: d = ((struct retro_core_options_intl *)d)->us; /* weiter */
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
    for (const struct retro_core_option_definition *o = d; o && o->key; o++)
      setzen(ks, o->key, o->default_value ? o->default_value : o->values[0].value, false);
    return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE: { struct retro_variable *v = d; v->value = kern_option_lesen(v->key); return v->value != NULL; }
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = opt_neu[ks]; opt_neu[ks] = false; return true;
  case RETRO_ENVIRONMENT_SET_GEOMETRY: { struct retro_game_geometry *g = d; if (g->aspect_ratio > 0) bild_aspekt = g->aspect_ratio; return true; }
  case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: av(d); return true;
  case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: taste_cb = ((struct retro_keyboard_callback *)d)->callback; return true;
  case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)d = 1; return true;
  case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE: disks[ks] = *(struct retro_disk_control_ext_callback *)d; disk_da[ks] = true; return true;
  case RETRO_ENVIRONMENT_SET_FASTFORWARDING_OVERRIDE: if (d) warp = ((struct retro_fastforwarding_override *)d)->fastforward; return true;
  case RETRO_ENVIRONMENT_GET_FASTFORWARDING: *(bool *)d = warp; return true;
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
  case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
  case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: return true;
  }
  return false;
}
static void RETRO_CALLCONV video(const void *d, unsigned w, unsigned h, size_t p) {
  if (!d || !w || !h) return;
  if (ks == PS1 && rgb565) { static uint32_t puffer[1024 * 1024]; if (w > 1024 || h > 1024) return;
    for (unsigned y = 0; y < h; y++) { const uint16_t *q = (const uint16_t *)((const char *)d + y * p); uint32_t *z = puffer + y * w; for (unsigned x = 0; x < w; x++) { uint32_t c = q[x], r = c >> 11, g = c >> 5 & 63, b = c & 31; z[x] = (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2); } }
    d = puffer; p = w * 4; }
  bild = d; bild_w = (int)w; bild_h = (int)h; bild_pitch = (int)(p / 4);
}
static void RETRO_CALLCONV ton1(int16_t l, int16_t r) { int16_t s[2] = {l, r}; if (!ton_stumm) ton_ausgabe(s, 1); }
static size_t RETRO_CALLCONV ton(const int16_t *d, size_t n) { if (!ton_stumm) ton_ausgabe(d, n); return n; }
static void RETRO_CALLCONV abfragen(void) {}
static int16_t RETRO_CALLCONV eingabe(unsigned port, unsigned dev, unsigned idx, unsigned id) {
  if (port > 1) return 0;
  dev &= RETRO_DEVICE_MASK;
  if (dev == RETRO_DEVICE_JOYPAD) return id == RETRO_DEVICE_ID_JOYPAD_MASK ? (int16_t)pad_bits[port] : (pad_bits[port] >> id) & 1;
  if (dev == RETRO_DEVICE_ANALOG && idx < 2 && id < 2) return pad_achse[port][idx * 2 + id];
  return 0;
}
bool kern_start(void) {
  snprintf(d_system, sizeof d_system, "%s/system", basis); snprintf(d_save, sizeof d_save, "%s/speicher", basis);
  snprintf(d_spiele, sizeof d_spiele, "%s/spiele", basis);
  ordner_anlegen(d_system); ordner_anlegen(d_save); ordner_anlegen(d_spiele); char p[PFAD + 32]; snprintf(p, sizeof p, "%s/ps1", d_save); ordner_anlegen(p);
  static const char *const c64[][2] = {
    {"vice_gfx_colors","24bit"},{"vice_read_vicerc","disabled"},{"vice_statusbar_startup","disabled"},{"vice_statusbar_messages","disabled"},
    {"vice_autostart","warp"},{"vice_autoloadwarp","enabled"},{"vice_drive_true_emulation","enabled"},{"vice_sound_sample_rate","48000"},
    {"vice_work_disk","disabled"},{"vice_vkbd_theme","dark"},{"vice_reset","autostart"},
    {"vice_mapper_statusbar","---"},{"vice_mapper_select","---"},{"vice_mapper_start","---"},
    {"vice_mapper_x","TOGGLE_VKBD"},{"vice_mapper_y","RETROK_SPACE"},{"vice_mapper_l","RETROK_ESCAPE"},{"vice_mapper_r","RETROK_F1"},
    {"vice_mapper_l2","SWITCH_JOYPORT"},{"vice_mapper_r2","---"},{"vice_mapper_l3","RETROK_F7"},{"vice_mapper_r3","RETROK_RETURN"},
    {"vice_retropad_options","jump"},{"vice_external_palette","colodore"}};
  for (size_t i = 0; i < sizeof c64 / sizeof *c64; i++) setzen(C64, c64[i][0], c64[i][1], false);
  static const char *const ps1[][2] = {{"pcsx_rearmed_rgb32_output","enabled"},{"pcsx_rearmed_display_info","disabled"},{"pcsx_rearmed_vibration","disabled"},{"pcsx_rearmed_spu_interpolation","gaussian"},{"pcsx_rearmed_frameskip_type","disabled"}};
  for (size_t i = 0; i < sizeof ps1 / sizeof *ps1; i++) setzen(PS1, ps1[i][0], ps1[i][1], false);
  return true;
}
static void bereitmachen(int y) { // erst beim ersten Spiel, damit der Start schnell bleibt
  if (bereit[y]) return; bereit[y] = true;
  K[y].set_environment(umgebung); K[y].set_video_refresh(video); K[y].set_audio_sample(ton1); K[y].set_audio_sample_batch(ton); K[y].set_input_poll(abfragen); K[y].set_input_state(eingabe); K[y].init();
}
bool kern_laden(int y, const char *pfad) {
  kern_entladen(); warp = false; ks = y; bild = NULL; if (y == C64) { kern_option(C64, "vice_reset", "autostart"); frisch = 30; } else frisch = 2; opt_neu[y] = true; bereitmachen(y);
  struct retro_game_info i = {pfad, NULL, 0, NULL};
  if (!K[y].load_game(pfad ? &i : NULL)) { if (y == PS1) K[y].unload_game(); return false; }
  static bool erster = true; if (y == C64) { if (!erster) request_reload_restart = true; erster = false; } // sonst startet ab dem zweiten C64-Spiel nichts von selbst
  geladen = true;
  struct retro_system_av_info a; memset(&a, 0, sizeof a); K[y].get_system_av_info(&a); av(&a); if (y == PS1) bild_aspekt = 4. / 3;
  if (y == C64) for (int p = 0; p < 2; p++) K[y].set_controller_port_device(p, RETRO_DEVICE_JOYPAD);
  return true;
}
void kern_controller(bool analog) { if (ks == PS1) for (int p = 0; p < 2; p++) K[PS1].set_controller_port_device(p, analog ? RETRO_DEVICE_SUBCLASS(RETRO_DEVICE_ANALOG, 1) : RETRO_DEVICE_JOYPAD); }
void kern_entladen(void) { if (geladen) K[ks].unload_game(); geladen = false; }
void kern_frame(void) { K[ks].run(); if (frisch > 0) frisch--; else { cheat_frame(); codes_frame(); } }
bool kern_warp(void) { return warp; }
void kern_reset(void) { if (ks == C64) kern_option(C64, "vice_reset", "hard"); K[ks].reset(); }
void kern_taste(bool u, unsigned k, uint32_t z, uint16_t m) { if (ks == C64 && taste_cb) taste_cb(u, k, z, m); }
bool kern_speichern(const char *p) {
  size_t n = K[ks].serialize_size(); if (!n) return false;
  void *d = calloc(1, n); if (!d) return false;
  bool ok = K[ks].serialize(d, n) && datei_schreiben(p, d, n); free(d); return ok;
}
bool kern_wiederherstellen(const char *p) {
  size_t n; char *d = datei_lesen(p, &n); if (!d) return false;
  // Erst den eigenen Start des Spiels durchlaufen lassen (Reset, Diskette einlegen), sonst setzt er den Stand gleich wieder zurueck
  for (int i = 0; i < 300 && frisch > 0; i++) { K[ks].run(); if (ks != C64 || retro_ui_finalized) frisch--; }
  bool ok = K[ks].unserialize(d, n); free(d); return ok;
}
bool kern_disk_wechseln(const char *pfad) {
  if (!disk_da[ks]) return false; struct retro_disk_control_ext_callback *disk = &disks[ks];
  unsigned n = disk->get_num_images(), i; char b[PFAD];
  for (i = 0; i < n; i++) if (disk->get_image_path && disk->get_image_path(i, b, sizeof b) && !strcmp(b, pfad)) break;
  disk->set_eject_state(true); if (ks == PS1) for (int k = 0; k < 60; k++) K[PS1].run(); // die PS1 muss den offenen Deckel bemerken
  bool ok = true;
  if (i == n) { struct retro_game_info g = {pfad, NULL, 0, NULL}; ok = disk->add_image_index() && disk->replace_image_index(i, &g); }
  ok = ok && disk->set_image_index(i);
  disk->set_eject_state(false);
  return ok;
}
int kern_cds(void) { return ks == PS1 && geladen && disk_da[PS1] ? (int)disks[PS1].get_num_images() : 0; }
bool kern_cd_name(int i, char *o, size_t n) { char b[PFAD] = ""; if (!disks[PS1].get_image_path || !disks[PS1].get_image_path(i, b, sizeof b) || !*b) return false; snprintf(o, n, "%s", basisname(b)); char *p = strrchr(o, '.'); if (p) *p = 0; return true; }
bool kern_cd_einlegen(int i) { disks[PS1].set_eject_state(true); for (int k = 0; k < 60; k++) K[PS1].run(); bool ok = disks[PS1].set_image_index(i); disks[PS1].set_eject_state(false); return ok; }
uint8_t *kern_speicher(uint32_t *g) { *g = 0; if (!geladen) return NULL; size_t n = K[ks].get_memory_size(RETRO_MEMORY_SYSTEM_RAM); if (ks == C64) { if (n < 65536) return NULL; n = 65536; } *g = (uint32_t)n; return K[ks].get_memory_data(RETRO_MEMORY_SYSTEM_RAM); }
// Speicherkarte der PS1: wird beim Verlassen und alle paar Sekunden gesichert, wenn das Spiel etwas geschrieben hat
static uint64_t karte_alt; static uint64_t quer(const uint8_t *d, size_t n) { uint64_t h = 1469598103934665603ull; for (size_t i = 0; i + 8 <= n; i += 8) { uint64_t v; memcpy(&v, d + i, 8); h = (h ^ v) * 1099511628211ull; } return h; }
static uint8_t *karte(size_t *n) { if (ks != PS1 || !geladen) return NULL; *n = K[PS1].get_memory_size(RETRO_MEMORY_SAVE_RAM); return *n ? K[PS1].get_memory_data(RETRO_MEMORY_SAVE_RAM) : NULL; }
void kern_karte_laden(const char *p) { size_t n, g; uint8_t *k = karte(&n); if (!k) return; char *d = datei_lesen(p, &g); if (d && g == n) memcpy(k, d, n); free(d); karte_alt = quer(k, n); }
void kern_karte_sichern(const char *p, bool immer) { size_t n; uint8_t *k = karte(&n); if (!k) return; uint64_t q = quer(k, n); if (q != karte_alt || (immer && !datei_da(p) && q)) { if (datei_schreiben(p, k, n)) karte_alt = q; } }
#include <dirent.h>
#include <strings.h>
bool kern_bios(void) { bool da = false; DIR *d = opendir(d_system); if (!d) return false; for (struct dirent *e; !da && (e = readdir(d));) { const char *x = strrchr(e->d_name, '.'); da = x && !strcasecmp(x, ".bin") && (!strncasecmp(e->d_name, "scph", 4) || !strncasecmp(e->d_name, "ps", 2)); } closedir(d); return da; }
// Erkennt ein BIOS am Inhalt und verschiebt es: PS1 nach system, PS2 zu PS5SX2
static bool steckt_drin(const char *d, size_t n, const char *w) { size_t l = strlen(w); for (size_t i = 0; i + l <= n; i++) if (d[i] == *w && !memcmp(d + i, w, l)) return true; return false; }
int bios_einsortieren(const char *p, char *msg, size_t mn) {
  const char *x = strrchr(p, '.'); if (!x || strcasecmp(x, ".bin")) return 0; struct stat st; if (stat(p, &st) || (st.st_size != 512 << 10 && (st.st_size < 1 << 20 || st.st_size > 8 << 20))) return 0;
  bool eins = st.st_size == 512 << 10; size_t n; char *d = datei_lesen(p, &n), z[PFAD + 300], o[PFAD + 32]; if (!d) return 0;
  bool ja = eins ? steckt_drin(d, n, "Sony Computer Entertainment") : steckt_drin(d, n, "RESET") && steckt_drin(d, n, "ROMVER"); free(d); if (!ja) return 0;
  const char *b = basisname(p); bool name = !strncasecmp(b, "scph", 4) || !strncasecmp(b, "ps", 2); if (eins) snprintf(o, sizeof o, "%s/system", basis); else snprintf(o, sizeof o, "%s/bios", ps2_wurzel());
  snprintf(z, sizeof z, "%s/%s%.200s", o, eins && !name ? "scph_" : "", b); if (!ordner_anlegen(o) || rename(p, z)) { unlink(p); snprintf(msg, mn, "Das BIOS ließ sich nicht speichern"); return -1; }
  snprintf(msg, mn, eins ? "PS1-BIOS gespeichert. Starte Fox Emulator einmal neu, dann wird es benutzt" : "PS2-BIOS gespeichert, PS5SX2 findet es dort"); log_zeile("bios: %s", z); return 1;
}
