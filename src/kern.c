// Bindet den VICE-Kern (libretro) ein
#include "fox.h"
#include "libretro.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const uint32_t *bild; int bild_w, bild_h, bild_pitch; double bild_fps = 50.125, bild_aspekt = 1.4;
unsigned pad_bits[2]; int16_t pad_achse[2][4]; bool ton_stumm;
extern bool retro_ui_finalized, request_reload_restart; // aus dem Kern

typedef struct { char key[64], wert[64]; } Opt;
static Opt opt[256]; static int opt_n; static bool opt_neu, warp, geladen; static int frisch;
static char d_system[PFAD + 16], d_save[PFAD + 16], d_spiele[PFAD + 16];
static retro_keyboard_event_t taste_cb;
static struct retro_disk_control_ext_callback disk; static bool disk_da;

const char *kern_option_lesen(const char *k) {
  for (int i = 0; i < opt_n; i++) if (!strcmp(opt[i].key, k)) return opt[i].wert;
  return NULL;
}
static void setzen(const char *k, const char *w, bool ueber) {
  int i; for (i = 0; i < opt_n; i++) if (!strcmp(opt[i].key, k)) break;
  if (i == opt_n) { if (opt_n == 256) return; opt_n++; snprintf(opt[i].key, 64, "%s", k); }
  else if (!ueber) return;
  snprintf(opt[i].wert, 64, "%s", w ? w : "");
}
void kern_option(const char *k, const char *w) { setzen(k, w, true); opt_neu = true; }

static void RETRO_CALLCONV kern_log(enum retro_log_level l, const char *f, ...) {
  if (l < RETRO_LOG_WARN && !getenv("FOX_DEBUG")) return;
  char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a);
  b[strcspn(b, "\n")] = 0; log_zeile("kern: %s", b);
}
static void av(const struct retro_system_av_info *i) {
  if (i->timing.fps > 10) bild_fps = i->timing.fps;
  if (i->geometry.aspect_ratio > 0) bild_aspekt = i->geometry.aspect_ratio;
}
static bool RETRO_CALLCONV umgebung(unsigned cmd, void *d) {
  switch (cmd) {
  case RETRO_ENVIRONMENT_GET_LOG_INTERFACE: ((struct retro_log_callback *)d)->log = kern_log; return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)d = d_system; return true;
  case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char **)d = d_save; return true;
  case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY: *(const char **)d = d_spiele; return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: return *(enum retro_pixel_format *)d == RETRO_PIXEL_FORMAT_XRGB8888;
  case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned *)d = 1; return true;
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL: d = ((struct retro_core_options_intl *)d)->us; /* weiter */
  case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:
    for (const struct retro_core_option_definition *o = d; o && o->key; o++)
      setzen(o->key, o->default_value ? o->default_value : o->values[0].value, false);
    return true;
  case RETRO_ENVIRONMENT_GET_VARIABLE: { struct retro_variable *v = d; v->value = kern_option_lesen(v->key); return v->value != NULL; }
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool *)d = opt_neu; opt_neu = false; return true;
  case RETRO_ENVIRONMENT_SET_GEOMETRY: { struct retro_game_geometry *g = d; if (g->aspect_ratio > 0) bild_aspekt = g->aspect_ratio; return true; }
  case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: av(d); return true;
  case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK: taste_cb = ((struct retro_keyboard_callback *)d)->callback; return true;
  case RETRO_ENVIRONMENT_GET_DISK_CONTROL_INTERFACE_VERSION: *(unsigned *)d = 1; return true;
  case RETRO_ENVIRONMENT_SET_DISK_CONTROL_EXT_INTERFACE: disk = *(struct retro_disk_control_ext_callback *)d; disk_da = true; return true;
  case RETRO_ENVIRONMENT_SET_FASTFORWARDING_OVERRIDE: if (d) warp = ((struct retro_fastforwarding_override *)d)->fastforward; return true;
  case RETRO_ENVIRONMENT_GET_FASTFORWARDING: *(bool *)d = warp; return true;
  case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS: return true;
  case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
  case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: return true;
  }
  return false;
}
static void RETRO_CALLCONV video(const void *d, unsigned w, unsigned h, size_t p) {
  if (d) { bild = d; bild_w = (int)w; bild_h = (int)h; bild_pitch = (int)(p / 4); }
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
  ordner_anlegen(d_system); ordner_anlegen(d_save); ordner_anlegen(d_spiele);
  static const char *const fest[][2] = {
    {"vice_gfx_colors","24bit"},{"vice_read_vicerc","disabled"},{"vice_statusbar_startup","disabled"},{"vice_statusbar_messages","disabled"},
    {"vice_autostart","warp"},{"vice_autoloadwarp","enabled"},{"vice_drive_true_emulation","enabled"},{"vice_sound_sample_rate","48000"},
    {"vice_work_disk","disabled"},{"vice_vkbd_theme","dark"},{"vice_reset","autostart"},
    {"vice_mapper_statusbar","---"},{"vice_mapper_select","---"},{"vice_mapper_start","---"},
    {"vice_mapper_x","TOGGLE_VKBD"},{"vice_mapper_y","RETROK_SPACE"},{"vice_mapper_l","RETROK_ESCAPE"},{"vice_mapper_r","RETROK_F1"},
    {"vice_mapper_l2","SWITCH_JOYPORT"},{"vice_mapper_r2","TOGGLE_WARP"},{"vice_mapper_l3","RETROK_F7"},{"vice_mapper_r3","RETROK_RETURN"},
    {"vice_retropad_options","jump"},{"vice_external_palette","colodore"}};
  for (size_t i = 0; i < sizeof fest / sizeof *fest; i++) setzen(fest[i][0], fest[i][1], false);
  retro_set_environment(umgebung);
  retro_set_video_refresh(video); retro_set_audio_sample(ton1); retro_set_audio_sample_batch(ton);
  retro_set_input_poll(abfragen); retro_set_input_state(eingabe);
  retro_init();
  return retro_api_version() == RETRO_API_VERSION;
}
bool kern_laden(const char *pfad) {
  kern_entladen(); warp = false; kern_option("vice_reset", "autostart"); // gilt auch fuer das zweite Spiel
  struct retro_game_info i = {pfad, NULL, 0, NULL};
  if (!retro_load_game(pfad ? &i : NULL)) return false;
  static bool erster = true; if (!erster) request_reload_restart = true; erster = false; // sonst startet ab dem zweiten Spiel nichts von selbst
  geladen = true; frisch = 30;
  struct retro_system_av_info a; memset(&a, 0, sizeof a); retro_get_system_av_info(&a); av(&a);
  retro_set_controller_port_device(0, RETRO_DEVICE_JOYPAD); retro_set_controller_port_device(1, RETRO_DEVICE_JOYPAD);
  return true;
}
void kern_entladen(void) { if (geladen) retro_unload_game(); geladen = false; }
void kern_frame(void) { retro_run(); if (frisch > 0) frisch--; else cheat_frame(); }
bool kern_warp(void) { return warp; }
void kern_reset(void) { kern_option("vice_reset", "hard"); retro_reset(); }
void kern_taste(bool u, unsigned k, uint32_t z, uint16_t m) { if (taste_cb) taste_cb(u, k, z, m); }
bool kern_speichern(const char *p) {
  size_t n = retro_serialize_size(); if (!n) return false;
  void *d = malloc(n); if (!d) return false;
  bool ok = retro_serialize(d, n) && datei_schreiben(p, d, n); free(d); return ok;
}
bool kern_wiederherstellen(const char *p) {
  size_t n; char *d = datei_lesen(p, &n); if (!d) return false;
  // Erst den eigenen Start des Spiels durchlaufen lassen (Reset, Diskette einlegen), sonst setzt er den Stand gleich wieder zurueck
  for (int i = 0; i < 300 && frisch > 0; i++) { retro_run(); if (retro_ui_finalized) frisch--; }
  bool ok = retro_unserialize(d, n); free(d); return ok;
}
bool kern_disk_wechseln(const char *pfad) {
  if (!disk_da) return false;
  unsigned n = disk.get_num_images(), i; char b[PFAD];
  for (i = 0; i < n; i++) if (disk.get_image_path && disk.get_image_path(i, b, sizeof b) && !strcmp(b, pfad)) break;
  disk.set_eject_state(true);
  bool ok = true;
  if (i == n) { struct retro_game_info g = {pfad, NULL, 0, NULL}; ok = disk.add_image_index() && disk.replace_image_index(i, &g); }
  ok = ok && disk.set_image_index(i);
  disk.set_eject_state(false);
  return ok;
}
uint8_t *kern_speicher(void) { return geladen && retro_get_memory_size(RETRO_MEMORY_SYSTEM_RAM) >= 65536 ? retro_get_memory_data(RETRO_MEMORY_SYSTEM_RAM) : NULL; }
