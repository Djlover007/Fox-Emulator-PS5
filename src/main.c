// Fox Emulator PS5 - Oberflaeche (SDL2). Design by Mr.Fox. Lizenz: GPL 2 oder neuer
#include "fox.h"
#include "libretro.h"
#include "qrcodegen.h"
#include <SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "stb_truetype.h"
#pragma GCC diagnostic pop
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STBI_MAX_DIMENSIONS 6000
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "stb_image.h"
#pragma GCC diagnostic pop
#define B 1920
#define H 1080
extern const unsigned char a_fett[], a_normal[], a_logo[], a_logo2[], a_logo3[], a_logo4[]; // Logo: 512x512 RGBA

static SDL_Window *fenster; static SDL_Surface *flaeche; static uint32_t *px; static uint32_t *hinten;
static SDL_AudioDeviceID ton_dev; static bool ende;

// ---------- Zeichnen ----------
enum { C_TEXT = 0xFFF4F4FA, C_MATT = 0xFFA9A9C8, C_ORANGE = 0xFFFF8A2A, C_DUNKEL = 0xFF1D0D00, C_KARTE = 0xFF1B1B36, C_KARTE2 = 0xFF2A2A52, C_GUT = 0xFF5FD08A, C_ROT = 0xFFFF7A70 };
static const uint32_t REGENBOGEN[5] = {0xFFE0443A, 0xFFF08A24, 0xFFF2D33C, 0xFF55B848, 0xFF3D7BE0};
static inline uint32_t misch(uint32_t u, uint32_t o, unsigned a) {
  unsigned i = 255 - a; uint32_t rb = ((o & 0xFF00FF) * a + (u & 0xFF00FF) * i + 0x800080) >> 8, g = ((o & 0xFF00) * a + (u & 0xFF00) * i + 0x8000) >> 8;
  return 0xFF000000 | (rb & 0xFF00FF) | (g & 0xFF00);
}
static inline void punkt(int x, int y, uint32_t c, unsigned a) { if ((unsigned)x < B && (unsigned)y < H) { uint32_t *p = &px[y * B + x]; *p = a >= 255 ? c : misch(*p, c, a); } }
static void kasten(int x, int y, int w, int h, uint32_t c, unsigned a) {
  int x1 = x + w, y1 = y + h; if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > B) x1 = B; if (y1 > H) y1 = H;
  for (; y < y1; y++) for (int i = x; i < x1; i++) { uint32_t *p = &px[y * B + i]; *p = a >= 255 ? c : misch(*p, c, a); }
}
static void rund(int x, int y, int w, int h, int r, uint32_t c, unsigned a) {
  if (r * 2 > h) r = h / 2;
  kasten(x, y + r, w, h - 2 * r, c, a); kasten(x + r, y, w - 2 * r, r, c, a); kasten(x + r, y + h - r, w - 2 * r, r, c, a);
  for (int j = 0; j < r; j++) for (int i = 0; i < r; i++) {
    float d = r - sqrtf((r - i - .5f) * (r - i - .5f) + (r - j - .5f) * (r - j - .5f)) + .5f; if (d <= 0) continue; unsigned k = d >= 1 ? a : (unsigned)(a * d);
    punkt(x + i, y + j, c, k); punkt(x + w - 1 - i, y + j, c, k); punkt(x + i, y + h - 1 - j, c, k); punkt(x + w - 1 - i, y + h - 1 - j, c, k); }
}
static bool logo_app; // Startbild zeigt das App-Symbol
static void logo(int x, int y, int g) { const unsigned char *bildl = logo_app ? a_logo3 : sys == PS2 ? a_logo4 : sys == PS1 ? a_logo2 : a_logo;  // Flaechenmittelung beim Verkleinern
  for (int j = 0; j < g; j++) for (int i = 0; i < g; i++) {
    int x0 = i * 512 / g, x1 = (i + 1) * 512 / g, y0 = j * 512 / g, y1 = (j + 1) * 512 / g; if (x1 == x0) x1++; if (y1 == y0) y1++;
    unsigned r = 0, gr = 0, b = 0, a = 0, n = (x1 - x0) * (y1 - y0);
    for (int v = y0; v < y1; v++) for (int u = x0; u < x1; u++) { const unsigned char *p = bildl + (v * 512 + u) * 4; r += p[0] * p[3]; gr += p[1] * p[3]; b += p[2] * p[3]; a += p[3]; }
    if (a) punkt(x + i, y + j, 0xFF000000 | (r / a) << 16 | (gr / a) << 8 | b / a, a / n); }
}
typedef struct { int cp, gr, fett, w, h, ox, oy; float vor; unsigned char *b; } Glyphe;
static Glyphe glyphen[4096]; static stbtt_fontinfo schrift[2];
static Glyphe *glyphe(int cp, int gr, int fett) {
  unsigned k = (cp * 31 + gr * 7 + fett) % 4096;
  for (int n = 0; n < 64; n++, k = (k + 1) % 4096) {
    Glyphe *g = &glyphen[k]; if (g->gr && g->cp == cp && g->gr == gr && g->fett == fett) return g;
    if (!g->gr) { float s = stbtt_ScaleForMappingEmToPixels(&schrift[fett], (float)gr); int adv, l; stbtt_GetCodepointHMetrics(&schrift[fett], cp, &adv, &l);
      g->cp = cp; g->gr = gr; g->fett = fett; g->vor = adv * s; g->b = stbtt_GetCodepointBitmap(&schrift[fett], s, s, cp, &g->w, &g->h, &g->ox, &g->oy); return g; } }
  return NULL;
}
static int utf8(const char **s) {
  const unsigned char *p = (const unsigned char *)*s; int c = *p++, n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
  if (n) c &= 0x3F >> n; while (n-- && (*p & 0xC0) == 0x80) c = c << 6 | (*p++ & 0x3F);
  *s = (const char *)p; return c;
}
static int breite(const char *t, int gr, int fett) { float x = 0; while (*t) { Glyphe *g = glyphe(utf8(&t), gr, fett); if (g) x += g->vor; } return (int)ceilf(x); }
static int text(int x0, int y, const char *t, int gr, int fett, uint32_t c, int maxw) { // y = Grundlinie
  float x = x0; int punkte = maxw && breite(t, gr, fett) > maxw ? breite("…", gr, fett) : 0;
  while (*t) { const char *v = t; int cp = utf8(&t); Glyphe *g = glyphe(cp, gr, fett); if (!g) continue;
    if (punkte && x + g->vor > x0 + maxw - punkte) { (void)v; g = glyphe(0x2026, gr, fett); t = ""; if (!g) break; }
    int bx = (int)lroundf(x) + g->ox; for (int j = 0; j < g->h; j++) for (int i = 0; i < g->w; i++) { unsigned a = g->b[j * g->w + i]; if (a) punkt(bx + i, y + g->oy + j, c, a); }
    x += g->vor; }
  return (int)x;
}
static void mitte(int cx, int y, const char *t, int gr, int fett, uint32_t c) { text(cx - breite(t, gr, fett) / 2, y, t, gr, fett, c, 0); }
static int absatz(int x, int y, int w, const char *t, int gr, uint32_t c) { // Zeilenumbruch
  char z[400] = "", v[400]; 
  while (*t) { size_t n = strcspn(t, " \n"); char wort[200]; snprintf(wort, sizeof wort, "%.*s", (int)(n < 199 ? n : 199), t);
    snprintf(v, sizeof v, "%.190s%s%s", z, *z ? " " : "", wort); if (*z && breite(v, gr, 0) > w) { text(x, y, z, gr, 0, c, w); y += gr * 14 / 10; snprintf(z, sizeof z, "%s", wort); } else snprintf(z, sizeof z, "%s", v);
    t += n; if (*t == '\n') { text(x, y, z, gr, 0, c, w); y += gr * 14 / 10; z[0] = 0; } if (*t) t++; }
  if (*z) { text(x, y, z, gr, 0, c, w); y += gr * 14 / 10; } return y;
}
// PS-Tasten als gezeichnete Symbole: x o q d, sonst Beschriftung
static int taste(int x, int cy, const char *t) {
  if (strlen(t) == 1 && strchr("xoqd", *t)) {
    rund(x, cy - 21, 42, 42, 21, C_KARTE2, 255); int mx = x + 21;
    uint32_t c = *t == 'x' ? 0xFF8FB4FF : *t == 'o' ? 0xFFFF8585 : *t == 'q' ? 0xFFF0A0E0 : 0xFF6FE0B8;
    for (int j = -11; j <= 11; j++) for (int i = -12; i <= 12; i++) { float d = 9;
      if (*t == 'x') d = fminf(fabsf((float)(i - j)), fabsf((float)(i + j))) / 1.41f + (abs(i) > 9 ? 9 : 0); else if (*t == 'o') d = fabsf(sqrtf((float)(i * i + j * j)) - 9); else if (*t == 'q') d = fabsf(fmaxf((float)abs(i), (float)abs(j)) - 8);
      else { float a = (float)(j - 7), e = (-(float)j * .5f + fabsf((float)i) * .87f - 5.0f); d = fabsf(fmaxf(a, e)); }
      float k = 2.0f - d; if (k > 0) punkt(mx + i, cy + j, c, k >= 1 ? 255 : (unsigned)(k * 255)); }
    return x + 42; }
  int w = breite(t, 22, 1) + 26; if (w < 48) w = 48; rund(x, cy - 20, w, 40, 10, C_KARTE2, 255); mitte(x + w / 2, cy + 8, t, 22, 1, C_TEXT); return x + w;
}
static void hilfe(const char *const *p) { int x = 96; for (; *p; p += 2) { x = taste(x, 1010, p[0]) + 12; x = text(x, 1019, p[1], 26, 0, C_MATT, 0) + 40; } }

// ---------- Ton ----------
static SDL_AudioStream *strom; static int strom_rate;
void ton_ausgabe(const int16_t *d, size_t n) { // die PS5 spielt immer 48000 Hz, die PS1 liefert 44100
  if (!ton_dev) return; if (kern_rate == 48000) { SDL_QueueAudio(ton_dev, d, (Uint32)(n * 4)); return; }
  if (strom_rate != kern_rate) { if (strom) SDL_FreeAudioStream(strom); strom = SDL_NewAudioStream(AUDIO_S16LSB, 2, kern_rate, AUDIO_S16LSB, 2, 48000); strom_rate = kern_rate; }
  static int16_t b[16384]; if (!strom || SDL_AudioStreamPut(strom, d, (int)(n * 4))) return; for (int k; (k = SDL_AudioStreamGet(strom, b, sizeof b)) > 0;) SDL_QueueAudio(ton_dev, b, (Uint32)k);
}
static int ton_ms(void) { return (int)(SDL_GetQueuedAudioSize(ton_dev) / 192); }

// ---------- Einstellungen ----------
static struct { int format, scan, crop, modell, sid, port, turbo, farben, laut, pad, hoch, cd, upd; } ein = {0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
static const char *const W_FORMAT[] = {"Original 4:3", "Bildschirm füllen", "Ganze Pixel", NULL}, *const W_AN[] = {"Aus", "An", NULL}, *const W_CROP[] = {"Voller Rand", "Schmaler Rand", "Kein Rand", NULL},
  *const W_MODELL[] = {"Automatisch", "C64 PAL (Europa)", "C64 NTSC (USA)", "C64C PAL", NULL}, *const W_SID[] = {"Passend zum Modell", "6581 (alter C64)", "8580 (neuer C64)", NULL}, *const W_PORT[] = {"Anschluss 1", "Anschluss 2", NULL},
  *const W_FARBEN[] = {"Colodore", "Pepto", "Community", "Grüner Monitor", NULL}, *const W_LADEN[] = {"Schnell", "Wie früher", NULL}, *const W_PAD[] = {"Digital", "Analog (DualShock)", NULL}, *const W_HOCH[] = {"Original", "Doppelt so fein", NULL}, *const W_CD[] = {"Normal", "Turbo", NULL}, *const W_UPD[] = {"Automatisch", "Nur von Hand", NULL};
enum { BEIDE = 3, NUR_C64 = 1, NUR_PS1 = 2, NUR_PS2 = 4, ALLE = 7 };
static const struct { const char *name, *info; int *wert; const char *const *w; int fuer; } EIN[] = { // neue nur hinten anfuegen, die Reihenfolge steht so in der Datei
  {"Bildformat", "Wie das Bild auf den Fernseher passt", &ein.format, W_FORMAT, BEIDE}, {"Bildrand", "Der farbige Rahmen um das Spielfeld", &ein.crop, W_CROP, NUR_C64},
  {"Röhren-Zeilen", "Feine dunkle Zeilen wie auf einem alten Fernseher", &ein.scan, W_AN, BEIDE}, {"Farben", "Farbpalette des C64", &ein.farben, W_FARBEN, NUR_C64},
  {"C64-Modell", "Europäische Spiele brauchen PAL, amerikanische NTSC", &ein.modell, W_MODELL, NUR_C64}, {"Soundchip", "Klang des SID", &ein.sid, W_SID, NUR_C64},
  {"Controller 1 steckt in", "Die meisten Spiele nutzen Anschluss 2", &ein.port, W_PORT, NUR_C64}, {"Dauerfeuer", "Gedrückte Kreuz-Taste schießt von selbst weiter", &ein.turbo, W_AN, NUR_C64}, {"Laden von Diskette und Kassette", "Schnell spult die Ladezeit vor", &ein.laut, W_LADEN, NUR_C64},
  {"Controller-Art", "Digital passt immer, Analog für Spiele mit Stick-Steuerung", &ein.pad, W_PAD, NUR_PS1}, {"3D-Auflösung", "Doppelt so feine 3D-Grafik, braucht mehr Leistung", &ein.hoch, W_HOCH, NUR_PS1}, {"CD-Laufwerk", "Turbo lädt schneller, manche Spiele stürzen dann ab", &ein.cd, W_CD, NUR_PS1}, {"Updates", "Neue Versionen beim Start laden und einbauen", &ein.upd, W_UPD, ALLE}};
enum { EIN_N = sizeof EIN / sizeof *EIN };
static void ein_anwenden(void) {
  static const char *const crop[] = {"disabled", "small", "maximum"}, *const mod[] = {"C64 PAL auto", "C64 PAL", "C64 NTSC", "C64C PAL"}, *const sid[] = {"default", "6581", "8580"}, *const pal[] = {"colodore", "pepto-pal", "community-colors", "palette_C64_green"};
  kern_option(C64, "vice_crop", crop[ein.crop]); kern_option(C64, "vice_c64_model", mod[ein.modell]); kern_option(C64, "vice_sid_model", sid[ein.sid]); kern_option(C64, "vice_external_palette", pal[ein.farben]);
  kern_option(C64, "vice_joyport", ein.port ? "2" : "1"); kern_option(C64, "vice_turbo_fire", ein.turbo ? "enabled" : "disabled");
  kern_option(C64, "vice_autoloadwarp", ein.laut ? "disabled" : "enabled"); kern_option(C64, "vice_autostart", ein.laut ? "enabled" : "warp");
  kern_option(PS1, "pcsx_rearmed_neon_enhancement_enable", ein.hoch ? "enabled" : "disabled"); kern_option(PS1, "pcsx_rearmed_cd_turbo", ein.cd ? "enabled" : "disabled"); kern_option(PS1, "pcsx_rearmed_analog_axis_modifier", "circle");
}
static void ein_sichern(void) { char p[PFAD + 32], t[300] = ""; snprintf(p, sizeof p, "%s/system.txt", basis); datei_schreiben(p, sys == PS2 ? "ps2" : sys == PS1 ? "ps1" : "c64", 3); snprintf(p, sizeof p, "%s/einstellungen.txt", basis); for (int i = 0; i < EIN_N; i++) sprintf(t + strlen(t), "%d ", *EIN[i].wert); datei_schreiben(p, t, strlen(t)); }
static int anzahl(const char *const *w) { int n = 0; while (w[n]) n++; return n; }
static void ein_lesen(void) { char p[PFAD + 32]; snprintf(p, sizeof p, "%s/system.txt", basis); char *y = datei_lesen(p, NULL); sys = y && !strncmp(y, "ps2", 3) ? PS2 : y && !strncmp(y, "ps1", 3) ? PS1 : C64; free(y); snprintf(p, sizeof p, "%s/einstellungen.txt", basis); char *d = datei_lesen(p, NULL), *s = d; for (int i = 0; d && i < EIN_N; i++) { char *e; long v = strtol(s, &e, 10); if (e == s) break; s = e; if (v >= 0 && v < anzahl(EIN[i].w)) *EIN[i].wert = (int)v; } free(d); }

// ---------- Eingabe ----------
#define J(x) (1u << RETRO_DEVICE_ID_JOYPAD_##x)
#define HOCH J(UP)
#define RUNTER J(DOWN)
#define LINKS J(LEFT)
#define RECHTS J(RIGHT)
#define KREUZ J(B)
#define KREIS J(A)
#define QUADRAT J(Y)
#define DREIECK J(X)
#define OPTIONEN J(START)
#define TOUCH (1u << 20)
#define MENUETASTE (sys == PS1 ? TOUCH : OPTIONEN | TOUCH)
enum { MENUE, SPIEL } modus; static bool pause_offen;
static SDL_GameController *pads[4]; static unsigned roh[2], alt, neu_gedrueckt; static Uint32 wdh_zeit; static int pad_zahl;
static void pads_finden(void) { for (int i = 0; i < 4; i++) { if (pads[i]) SDL_GameControllerClose(pads[i]); pads[i] = NULL; } pad_zahl = 0; for (int i = 0; i < SDL_NumJoysticks() && pad_zahl < 4; i++) if (SDL_IsGameController(i) && (pads[pad_zahl] = SDL_GameControllerOpen(i))) pad_zahl++; }
static unsigned pad_lesen(SDL_GameController *c, int16_t *a) {
  static const struct { int s; unsigned r; } K[] = {{SDL_CONTROLLER_BUTTON_A, KREUZ}, {SDL_CONTROLLER_BUTTON_B, KREIS}, {SDL_CONTROLLER_BUTTON_X, QUADRAT}, {SDL_CONTROLLER_BUTTON_Y, DREIECK}, {SDL_CONTROLLER_BUTTON_START, OPTIONEN}, {SDL_CONTROLLER_BUTTON_TOUCHPAD, TOUCH},
    {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, J(L)}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, J(R)}, {SDL_CONTROLLER_BUTTON_LEFTSTICK, J(L3)}, {SDL_CONTROLLER_BUTTON_RIGHTSTICK, J(R3)}, {SDL_CONTROLLER_BUTTON_DPAD_UP, HOCH}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, RUNTER}, {SDL_CONTROLLER_BUTTON_DPAD_LEFT, LINKS}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, RECHTS}};
  unsigned r = 0; for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (SDL_GameControllerGetButton(c, K[i].s)) r |= K[i].r;
  for (int i = 0; i < 4; i++) a[i] = SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)i);
  if (sys == PS1 && ein.pad && modus == SPIEL && !pause_offen) return r | (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8000 ? J(L2) : 0) | (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8000 ? J(R2) : 0); // Stick bleibt Stick
  if (a[0] < -14000) r |= LINKS; if (a[0] > 14000) r |= RECHTS; if (a[1] < -14000) r |= HOCH; if (a[1] > 14000) r |= RUNTER;
  if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 16000) r |= J(L2); if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000) r |= J(R2);
  return r;
}
#ifdef FOX_TEST
static unsigned test_bits; static char test_shot[PFAD]; static int test_frame;
static void test_schritt(void) { // Skript: "warte 60 / taste KREUZ 5 / bild datei.bmp"
  static FILE *f; static int warten; if (!f) { f = fopen(getenv("FOX_SKRIPT") ? getenv("FOX_SKRIPT") : "/dev/null", "r"); if (!f) exit(9); }
  test_frame++; if (warten > 0) { warten--; return; } test_bits = 0; char z[PFAD];
  while (fgets(z, sizeof z, f)) { char a[64], b[900]; int n = 1; z[strcspn(z, "\n")] = 0;
    if (sscanf(z, "warte %d", &n) == 1) { warten = n; return; }
    if (sscanf(z, "bild %899[^\n]", b) == 1) { snprintf(test_shot, sizeof test_shot, "%s", b); return; }
    if (sscanf(z, "schlaf %d", &n) == 1) { SDL_Delay(n); return; }
    if (sscanf(z, "taste %63s %d", a, &n) >= 1) { static const struct { const char *n; unsigned b; } T[] = {{"HOCH", HOCH}, {"RUNTER", RUNTER}, {"LINKS", LINKS}, {"RECHTS", RECHTS}, {"KREUZ", KREUZ}, {"KREIS", KREIS}, {"QUADRAT", QUADRAT}, {"DREIECK", DREIECK}, {"OPTIONEN", OPTIONEN}, {"L1", J(L)}, {"R1", J(R)}, {"L2", J(L2)}, {"R2", J(R2)}, {"L3", J(L3)}, {"R3", J(R3)}, {"TOUCH", TOUCH}};
      for (size_t i = 0; i < sizeof T / sizeof *T; i++) if (!strcmp(a, T[i].n)) test_bits |= T[i].b; warten = n; return; } }
  ende = true;
}
#endif
static void eingaben(void) {
  for (SDL_Event e; SDL_PollEvent(&e);) {
    if (e.type == SDL_QUIT) ende = true;
    if (e.type == SDL_CONTROLLERDEVICEADDED || e.type == SDL_CONTROLLERDEVICEREMOVED || e.type == SDL_JOYDEVICEADDED) pads_finden();
    if ((e.type == SDL_KEYDOWN || e.type == SDL_KEYUP) && !e.key.repeat) { // USB-Tastatur
      SDL_Keycode k = e.key.keysym.sym; unsigned r = 0; static const struct { SDL_Keycode s; unsigned r; } M[] = {{SDLK_UP, RETROK_UP}, {SDLK_DOWN, RETROK_DOWN}, {SDLK_LEFT, RETROK_LEFT}, {SDLK_RIGHT, RETROK_RIGHT}, {SDLK_LSHIFT, RETROK_LSHIFT}, {SDLK_RSHIFT, RETROK_RSHIFT}, {SDLK_LCTRL, RETROK_LCTRL}, {SDLK_RCTRL, RETROK_RCTRL}, {SDLK_LALT, RETROK_LALT}, {SDLK_HOME, RETROK_HOME}, {SDLK_END, RETROK_END}, {SDLK_INSERT, RETROK_INSERT}, {SDLK_PAGEUP, RETROK_PAGEUP}, {SDLK_PAGEDOWN, RETROK_PAGEDOWN}, {SDLK_CAPSLOCK, RETROK_CAPSLOCK}};
      if (k > 0 && k < 128) r = (unsigned)k; else if (k >= SDLK_F1 && k <= SDLK_F12) r = RETROK_F1 + (k - SDLK_F1); else for (size_t i = 0; i < sizeof M / sizeof *M; i++) if (M[i].s == k) r = M[i].r;
      if (r && modus == SPIEL && !pause_offen) kern_taste(e.type == SDL_KEYDOWN, r, 0, 0); }
  }
  roh[0] = roh[1] = 0; memset(pad_achse, 0, sizeof pad_achse);
  for (int i = 0; i < pad_zahl; i++) { int z = i ? 1 : 0; roh[z] |= pad_lesen(pads[i], pad_achse[z]); }
#ifdef FOX_TEST
  test_schritt(); roh[0] |= test_bits;
#endif
  unsigned jetzt = roh[0] | roh[1]; neu_gedrueckt = jetzt & ~alt; Uint32 t = SDL_GetTicks();
  unsigned richtung = jetzt & (HOCH | RUNTER | LINKS | RECHTS);
  if (neu_gedrueckt & richtung) wdh_zeit = t + 380; else if (richtung && t > wdh_zeit) { neu_gedrueckt |= richtung; wdh_zeit = t + 70; }
  alt = jetzt;
}
#define DR(x) (neu_gedrueckt & (x))

// ---------- Spiel ----------
static char spiel_pfad[PFAD], spiel_name[200]; static char hinweis[300]; static Uint32 hinweis_bis; static bool sperre; // Tasten erst nach Loslassen ans Spiel geben
static void melde(const char *t) { snprintf(hinweis, sizeof hinweis, "%s", t); hinweis_bis = SDL_GetTicks() + 3500; }
void stand_pfad(char *o, size_t n, const char *spiel, const char *end) {
  char b[200]; if (*spiel && bib_system_pfad(spiel) == PS1) { // CDs heissen oft gleich, deshalb mit Ordnername
    char d[PFAD]; snprintf(d, sizeof d, "%s", spiel); char *t = strrchr(d, '/'); *t = 0; const char *e = basisname(d); bool eigen = strcmp(e, "Spiele") && strcmp(e, "Demos") && strcasecmp(e, "ps1") && strcasecmp(e, "psx"); snprintf(b, sizeof b, "ps1/%.80s%s%.100s", eigen ? e : "", eigen ? " - " : "", t + 1); }
  else snprintf(b, sizeof b, "%.190s", *spiel ? basisname(spiel) : "BASIC");
  snprintf(o, n, "%s/speicher/%s.%s", basis, b, end); }
static uint32_t vorschau[384 * 272]; static char vorschau_von[PFAD];
static void vorschau_sichern(void) { if (!bild || bild_w < 160) return; char p[PFAD]; static uint32_t v[384 * 272]; for (int y = 0; y < 272; y++) for (int x = 0; x < 384; x++) v[y * 384 + x] = bild[(y * bild_h / 272) * bild_pitch + x * bild_w / 384] | 0xFF000000; stand_pfad(p, sizeof p, spiel_pfad, "bild"); datei_schreiben(p, v, sizeof v); vorschau_von[0] = 1; vorschau_von[1] = 0; }
static bool vorschau_holen(const char *spiel) { static bool da; if (strcmp(vorschau_von, spiel)) { char p[PFAD]; size_t n; stand_pfad(p, sizeof p, spiel, "bild"); char *d = datei_lesen(p, &n); da = d && n == sizeof vorschau; if (da) memcpy(vorschau, d, n); free(d); snprintf(vorschau_von, sizeof vorschau_von, "%s", spiel); } return da; }
static void spiel_starten(const char *pfad0, const char *name0, bool weiter) {
  char pfad[PFAD], name[200]; snprintf(pfad, sizeof pfad, "%s", pfad0 ? pfad0 : ""); snprintf(name, sizeof name, "%s", name0); // Kopien, die Liste wird evtl. neu eingelesen
  if (bib_ist_archiv(pfad)) { char h[PFAD], t[300]; if (!archiv_haupt(pfad, h, sizeof h)) { bool ok = archiv_auspacken(pfad, pfad, strcasestr(pfad, "/demos/") != NULL, false, h, sizeof h, t, sizeof t) > 0; melde(t); if (!ok) return; bib_einlesen(); } snprintf(pfad, sizeof pfad, "%s", h); }
  if (ps2_pfad(pfad) || ps2_lesen(pfad, NULL, 0)) { char t[200]; ps2_starten(pfad, t, sizeof t); melde(t); hinweis_bis += 3000; return; }
  log_zeile("start: %s", *pfad ? pfad : "BASIC"); if (ton_dev) SDL_ClearQueuedAudio(ton_dev);
  int y = *pfad ? bib_system_pfad(pfad) : C64; if (y != sys) { sys = y; ein_sichern(); bib_einlesen(); }
  ein_anwenden(); if (!kern_laden(sys, *pfad ? pfad : NULL)) { melde(sys == PS1 ? "Diese CD konnte nicht geladen werden" : "Das Spiel konnte nicht geladen werden"); return; }
  if (sys == PS1) { kern_controller(ein.pad); char k[PFAD]; stand_pfad(k, sizeof k, pfad, "mcr"); kern_karte_laden(k); } if (strom) SDL_AudioStreamClear(strom);
  snprintf(spiel_pfad, sizeof spiel_pfad, "%s", pfad); snprintf(spiel_name, sizeof spiel_name, "%s", name); modus = SPIEL; pause_offen = false; sperre = true; { char c[PFAD]; stand_pfad(c, sizeof c, spiel_pfad, "cheats"); cheat_laden(c); stand_pfad(c, sizeof c, spiel_pfad, "codes"); codes_laden(sys == PS1 ? c : ""); }
  if (weiter) { char p[PFAD]; stand_pfad(p, sizeof p, spiel_pfad, "auto"); ton_stumm = true; if (!kern_wiederherstellen(p)) melde("Der alte Spielstand passt nicht, das Spiel startet neu"); ton_stumm = false; }
}
static void karte_sichern(bool immer) { if (sys != PS1) return; char k[PFAD]; stand_pfad(k, sizeof k, spiel_pfad, "mcr"); kern_karte_sichern(k, immer); }
static void spiel_beenden(void) { char p[PFAD]; vorschau_sichern(); karte_sichern(true); stand_pfad(p, sizeof p, spiel_pfad, "auto"); kern_speichern(p); kern_entladen(); if (ton_dev) SDL_ClearQueuedAudio(ton_dev); modus = MENUE; pause_offen = false; }

static void bild_zeichnen(void) {
  if (!bild || bild_w < 1 || bild_h < 1) { kasten(0, 0, B, H, 0xFF000000, 255); return; }
  int zh = H, zw; if (ein.format == 1) zw = B; else { zw = (int)(zh * bild_aspekt); if (ein.format == 2) { int f = H / bild_h; if (f < 1) f = 1; zh = bild_h * f; zw = sys == PS1 ? zh * 4 / 3 : (int)(bild_w * f * .9365); } } if (zw > B) zw = B;
  int ox = (B - zw) / 2, oy = (H - zh) / 2; static int kw, kb; static short ix[B]; static unsigned char ia[B];
  if (kw != zw || kb != bild_w) { kw = zw; kb = bild_w; float s = (float)zw / bild_w; for (int x = 0; x < zw; x++) { float q = (x + .5f) / s - .5f; int i = (int)floorf(q); float f = (q - i - .5f) * s + .5f; f = f < 0 ? 0 : f > 1 ? 1 : f; ix[x] = (short)i; ia[x] = (unsigned char)(f * 255); } }
  if (oy) { kasten(0, 0, B, oy, 0xFF000000, 255); kasten(0, oy + zh, B, H - oy - zh, 0xFF000000, 255); }
  static uint32_t z[2][B]; int in[2] = {-1, -1}; float sy = (float)zh / bild_h; bool scharf = ein.format == 2;
  for (int y = 0; y < zh; y++) {
    float q = (y + .5f) / sy - .5f; int a = (int)floorf(q); float f = (q - a - .5f) * sy + .5f; f = f < 0 ? 0 : f > 1 ? 1 : f; if (scharf) { a = (int)(y / sy); f = 0; }
    int r[2] = {a < 0 ? 0 : a, a + 1 >= bild_h ? bild_h - 1 : a + 1}; uint32_t *l[2];
    for (int k = 0; k < 2; k++) { int slot = r[k] & 1; if (in[slot] != r[k]) { const uint32_t *s = bild + r[k] * bild_pitch; for (int x = 0; x < zw; x++) { int i = ix[x]; uint32_t u = s[i < 0 ? 0 : i], o = s[i + 1 >= bild_w ? bild_w - 1 : i + 1]; z[slot][x] = ia[x] == 0 || u == o ? u | 0xFF000000 : ia[x] == 255 ? o | 0xFF000000 : misch(u, o, ia[x]); } in[slot] = r[k]; } l[k] = z[slot]; }
    uint32_t *d = px + (oy + y) * B; for (int x = 0; x < ox; x++) d[x] = 0xFF000000; for (int x = ox + zw; x < B; x++) d[x] = 0xFF000000;
    unsigned fa = (unsigned)(f * 255); if (fa == 0) memcpy(d + ox, l[0], zw * 4); else if (fa == 255) memcpy(d + ox, l[1], zw * 4); else for (int x = 0; x < zw; x++) d[ox + x] = misch(l[0][x], l[1][x], fa);
    if (ein.scan) { float ph = (y + .5f) / sy; ph -= floorf(ph); if (ph > .72f) for (int x = 0; x < zw; x++) { uint32_t c = d[ox + x]; d[ox + x] = 0xFF000000 | (((c & 0xFF00FF) * 150 >> 8) & 0xFF00FF) | (((c & 0xFF00) * 150 >> 8) & 0xFF00); } }
  }
}
static int pm, pm_slot = 1; static int disk_wahl = -1;
static const char *const PAUSE[] = {"Weiterspielen", "Spielstand speichern", "Spielstand laden", "Cheats (wie Action Replay)", "Diskette wechseln", "Controller 1 steckt in", "Bildformat", "Röhren-Zeilen", "C64 neu starten", "Spiel von vorn laden", "Zurück zur Spieleliste"};
static const char *pause_name(int i) { return sys == C64 ? PAUSE[i] : i == 4 ? "CD wechseln" : i == 5 ? "SELECT-Taste drücken" : i == 8 ? "PS1 neu starten" : PAUSE[i]; }
static int select_rest;
enum { PAUSE_N = sizeof PAUSE / sizeof *PAUSE };
static int disks[400], disks_n;
// Werte ab CD_KERN sind CDs, die schon zum laufenden Spiel gehoeren (M3U)
#define CD_KERN 100000
static void disks_suchen(void) { disks_n = 0; if (kern_cds() > 1) { for (int i = 0; i < kern_cds() && i < 20; i++) disks[disks_n++] = CD_KERN + i; return; } for (int p = 0; p < 2; p++) for (int i = 0; i < spiele_n && disks_n < 400; i++) if (!strcmp(spiele[i].art, sys == PS1 ? "CD" : "Diskette") && strcmp(spiele[i].endung, "M3U")) { bool nah = !strncasecmp(spiele[i].name, spiel_name, 5); if (nah == !p) disks[disks_n++] = i; } }
// ---------- Cheat-Menue ----------
static bool cheat_offen; static int cw, c_wert = 3, c_treffer = -1, c_adr = 53280, c_poke, c_stelle; static char c_text[200];
// Fertige Codes: erst die Spielfassung waehlen, dann die Cheats
static bool sm_offen, sm_alle, sm_codes; static int sm_w, sm_spiel; static char c_hex[13] = "800000000000";
static void sammlung_menue(void) {
  int x = 330, w = 1260, y0 = 90; char f[300]; int st = sm_codes ? sammlung_stand(f, sizeof f) : 0, n = !sm_codes ? fund_n : st == 2 ? acodes_n : 0; if (sm_w >= n) sm_w = n ? n - 1 : 0;
  rund(x, y0, w, 890, 28, 0xFF15152B, 250); text(x + 44, y0 + 62, sm_codes ? sammlung_name(sm_spiel) : "Welche Fassung spielst du?", 34, 1, C_TEXT, w - 260); char z[200];
  if (n) { snprintf(z, sizeof z, "%d von %d", sm_w + 1, n); text(x + w - 44 - breite(z, 25, 0), y0 + 60, z, 25, 0, C_MATT, 0); }
  text(x + 44, y0 + 106, sm_codes ? "Nimm nur, was du brauchst. Zu viele Cheats auf einmal können ein Spiel abstürzen lassen." : sm_alle ? "Alle Spiele der Sammlung. Mit L2 und R2 springst du zum nächsten Buchstaben." : "Die Region muss zu deinem Spiel passen, bei deutschen Spielen meist Europe oder Germany.", 24, 0, C_MATT, w - 88);
  if (st == 1) text(x + 46, y0 + 190, "Codes werden geladen …", 28, 0, C_TEXT, 0); if (st == 3) absatz(x + 46, y0 + 190, w - 92, f, 28, C_ROT); if (!sm_codes && !n) text(x + 46, y0 + 190, "Dazu habe ich nichts gefunden", 28, 0, C_TEXT, 0);
  int von = sm_w > 5 ? sm_w - 5 : 0; if (von > n - 11) von = n > 11 ? n - 11 : 0;
  for (int i = von; i < n && i < von + 11; i++) { int y = y0 + 132 + (i - von) * 66; bool an = i == sm_w; if (an) rund(x + 24, y, w - 48, 58, 14, C_ORANGE, 255); uint32_t c = an ? C_DUNKEL : C_TEXT; text(x + 46, y + 39, sm_codes ? acodes[i].name : sammlung_name(fund[i]), 27, an, c, w - 200);
    if (sm_codes) { int k = codes_finden(acodes[i].text); bool ein = k >= 0 && codes[k].an; const char *q = ein ? "An" : "Aus"; text(x + w - 60 - breite(q, 26, 1), y + 39, q, 26, 1, an ? C_DUNKEL : ein ? C_GUT : C_MATT, 0); } }
  if (sm_codes) hilfe((const char *const[]){"x", "An/Aus", "L1", "", "R1", "Weiter blättern", "o", "Zurück", "OPTIONS", "Weiterspielen", NULL}); else hilfe((const char *const[]){"x", "Auswählen", "d", sm_alle ? "Nur passende" : "Alle Spiele", "L1", "", "R1", "Weiter blättern", "o", "Zurück", NULL});
  if (DR(MENUETASTE)) { sammlung_zu(); sm_offen = pause_offen = cheat_offen = false; sperre = true; return; }
  if (DR(KREIS)) { if (sm_codes) { sammlung_zu(); sm_codes = false; for (sm_w = 0; sm_w < fund_n - 1 && fund[sm_w] != sm_spiel;) sm_w++; } else sm_offen = false; return; }
  if (!sm_codes && DR(DREIECK)) { sm_alle = !sm_alle; sammlung_suchen(spiel_name, sm_alle); sm_w = 0; return; } if (!n) return;
  if (DR(HOCH)) sm_w = (sm_w + n - 1) % n; if (DR(RUNTER)) sm_w = (sm_w + 1) % n; if (DR(J(L))) sm_w = sm_w > 10 ? sm_w - 11 : 0; if (DR(J(R))) sm_w = sm_w + 11 < n ? sm_w + 11 : n - 1;
  #define BST(i) (sammlung_name(fund[i])[0] | 32)
  if (!sm_codes && DR(J(R2))) { int b = BST(sm_w); while (sm_w < n - 1 && BST(sm_w) == b) sm_w++; } if (!sm_codes && DR(J(L2))) { while (sm_w && BST(sm_w - 1) == BST(sm_w)) sm_w--; if (sm_w) sm_w--; while (sm_w && BST(sm_w - 1) == BST(sm_w)) sm_w--; }
  if (!DR(KREUZ)) return;
  if (!sm_codes) { sm_spiel = fund[sm_w]; sm_codes = true; sm_w = 0; sammlung_holen(sm_spiel); return; }
  int k = codes_finden(acodes[sm_w].text); if (k >= 0) codes_schalten(k); else { char msg[200]; if (!codes_dazu(NULL, acodes[sm_w].name, acodes[sm_w].text, msg, sizeof msg)) melde(msg); }
}
static void cheat_menue(void) {
  enum { Z_DB, Z_WERT, Z_WENIGER, Z_MEHR, Z_GLEICH, Z_NEU, Z_POKE, Z_LISTE }; if (sm_offen) { sammlung_menue(); return; } if (sys == C64 && cw == Z_DB) cw = Z_WERT;
  int x = 330, w = 1260, y0 = 90; uint32_t t[6]; if (!cheat_schritte()) c_treffer = -1; int tn = c_treffer >= 0 ? cheat_treffer(t, 6) : 0, tz = tn > 0 && tn <= 6 ? tn : 0; uint32_t ram; uint8_t *m = kern_speicher(&ram); bool poke = sys == C64;
  rund(x, y0, w, 890, 28, 0xFF15152B, 250); text(x + 44, y0 + 62, "Cheats", 38, 1, C_TEXT, 0); text(x + 200, y0 + 60, spiel_name, 28, 0, C_MATT, w - 260);
  const char *const N[] = {"Fertige Cheats auswählen", "Ich habe gerade genau", "Der Wert ist weniger geworden", "Der Wert ist mehr geworden", "Der Wert ist gleich geblieben", "Neue Suche beginnen", poke ? "POKE eingeben" : "Code eingeben"};
  int lw = 600, zeilen = Z_LISTE + tz + codes_n + cheats_n; if (cw >= zeilen) cw = zeilen - 1;
  for (int i = poke; i < Z_LISTE; i++) { int y = y0 + 92 + (i - poke) * 62; bool an = i == cw; if (an) rund(x + 24, y, lw, 60, 14, C_ORANGE, 255); uint32_t c = an ? C_DUNKEL : (i == Z_WENIGER || i == Z_MEHR || i == Z_GLEICH) && !cheat_schritte() ? 0xFF6A6A88 : C_TEXT; text(x + 46, y + 40, N[i], 27, an, c, 0); char r[60] = "";
    if (i == Z_WERT) snprintf(r, sizeof r, "‹ %d ›", c_wert); if (i == Z_POKE && poke) snprintf(r, sizeof r, "%05d , %03d", c_adr, c_poke); if (i == Z_POKE && !poke) snprintf(r, sizeof r, "%.8s %s", c_hex, c_hex + 8); if (*r) { int bx = x + lw - breite(r, 27, 1); text(bx, y + 40, r, 27, 1, c, 0);
      if (i == Z_POKE && an) { int st = poke ? c_stelle < 5 ? c_stelle : c_stelle + 3 : c_stelle < 8 ? c_stelle : c_stelle + 1; char v[20]; snprintf(v, sizeof v, "%.*s", st, r); char z[2] = {r[st], 0}; kasten(bx + breite(v, 27, 1), y + 47, breite(z, 27, 1), 4, C_DUNKEL, 255); } } }
  int rx = x + lw + 60, rw = w - lw - 84, y = y0 + 96; 
  if (cw == Z_DB) y = absatz(rx, y + 30, rw, "Für viele PS1-Spiele gibt es fertige Codes wie beim Action Replay: unendlich Leben, Geld, Energie und mehr. Such dein Spiel aus der Liste aus und schalte ein, was du willst.", 26, C_MATT);
  else if (cw == Z_POKE && !poke) y = absatz(rx, y + 30, rw, "Code vom Action Replay oder GameShark eintippen. Links und rechts wählt die Stelle, L1 und R1 ändern sie.\n \nLange Codes gehen leichter am Handy: beim Spiel auf „Codes“ tippen.", 26, C_MATT);
  else if (c_treffer < 0) y = absatz(rx, y + 30, rw, "Selbst suchen: Stell links ein, wie viele Leben du gerade hast, und drück Kreuz. Spiel weiter, bis sich die Zahl ändert. Dann komm zurück und gib die neue Zahl ein. Nach zwei, drei Runden bleibt die richtige Stelle übrig.\n \nBei Balken ohne Zahl zuerst „Neue Suche“, danach „weniger“ oder „mehr“.", 26, C_MATT);
  else { char z[80]; snprintf(z, sizeof z, c_treffer == 1 ? "1 Treffer" : "%d Treffer", c_treffer); text(rx, y + 30, z, 32, 1, tz ? C_GUT : C_TEXT, 0); y = absatz(rx, y + 74, rw, *c_text ? c_text : tz > 1 ? "Geh auf einen Treffer: Quadrat hält alle fest, Kreuz nur diesen." : tz ? "Geh auf den Treffer und halte ihn mit Kreuz fest." : c_treffer ? "Noch zu viele. Spiel weiter, bis sich der Wert ändert, und such dann noch mal." : "Nichts gefunden. Fang mit „Neue Suche“ noch mal an.", 25, C_MATT); }
  bool wo; int ly = y0 + 530; kasten(x + 24, ly - 8, w - 48, 2, C_KARTE2, 255); int ln = tz + codes_n + cheats_n, lv = cw - Z_LISTE > 3 ? cw - Z_LISTE - 3 : 0;
  if (!ln) text(x + 46, ly + 44, "Hier erscheinen Treffer und festgehaltene Werte", 26, 0, C_MATT, 0);
  for (int i = lv; i < ln && i < lv + 5; i++) { int yy = ly + 6 + (i - lv) * 66; bool an = cw == Z_LISTE + i; char z[120]; if (an) rund(x + 24, yy, w - 48, 58, 14, C_ORANGE, 255); uint32_t c = an ? C_DUNKEL : C_TEXT;
    if (i < tz) { snprintf(z, sizeof z, "Treffer: Speicherstelle %u, steht auf %u", t[i], cheat_lesen(t[i], &wo)); text(x + 46, yy + 39, z, 27, an, c, 0); z[0] = 0; snprintf(z, sizeof z, "Festhalten"); text(x + w - 60 - breite(z, 26, 1), yy + 39, z, 26, 1, an ? C_DUNKEL : C_ORANGE, 0); }
    else if (i < tz + codes_n) { Code *k = &codes[i - tz]; text(x + 46, yy + 39, k->name, 27, an, c, w - 220); const char *q = k->an ? "An" : "Aus"; text(x + w - 60 - breite(q, 26, 1), yy + 39, q, 26, 1, an ? C_DUNKEL : k->an ? C_GUT : C_MATT, 0); }
    else { Cheat *k = &cheats[i - tz - codes_n]; snprintf(z, sizeof z, "Festgehalten: %u bleibt auf ‹ %u ›", k->adr, k->wert); text(x + 46, yy + 39, z, 27, an, c, 0); const char *q = k->an ? "An" : "Aus"; text(x + w - 60 - breite(q, 26, 1), yy + 39, q, 26, 1, an ? C_DUNKEL : k->an ? C_GUT : C_MATT, 0); } }
  bool code = cw >= Z_LISTE + tz && cw < Z_LISTE + tz + codes_n, liste = cw >= Z_LISTE + tz && !code; if (code) hilfe((const char *const[]){"x", "An/Aus", "q", "Löschen", "o", "Zurück", NULL}); else if (cw == Z_DB) hilfe((const char *const[]){"x", "Öffnen", "o", "Zurück", "OPTIONS", "Weiterspielen", NULL}); else if (liste) hilfe((const char *const[]){"x", "An/Aus", "L1", "", "R1", "Wert ändern", "q", "Löschen", "o", "Zurück", NULL}); else if (cw == Z_POKE) hilfe((const char *const[]){"x", "Übernehmen", "L1", "", "R1", "Ziffer ändern", "o", "Zurück", NULL}); else if (cw >= Z_LISTE) hilfe((const char *const[]){"q", "Alle Treffer festhalten", "x", "Nur diesen", "o", "Zurück", "OPTIONS", "Weiterspielen", NULL}); else hilfe((const char *const[]){"x", "Suchen", "L1", "", "R1", sys == PS1 ? "10er, mit R2 1000er" : "10er-Schritte", "o", "Zurück", NULL});
  if (DR(MENUETASTE)) { pause_offen = cheat_offen = false; sperre = true; return; } if (DR(KREIS)) { cheat_offen = false; return; }
  if (DR(HOCH)) cw = (cw + zeilen - 1) % zeilen; if (DR(RUNTER)) cw = (cw + 1) % zeilen; if (poke && cw == Z_DB) cw = DR(HOCH) ? zeilen - 1 : Z_WERT; if (DR(HOCH | RUNTER)) return;
  int d = (DR(RECHTS) ? 1 : 0) - (DR(LINKS) ? 1 : 0), d10 = (DR(J(R)) ? 1 : 0) - (DR(J(L)) ? 1 : 0);
  if (cw == Z_WERT) { int gr = roh[0] & J(R2) || roh[0] & J(L2) ? 1000 : 10; c_wert += d + d10 * gr; int max = sys == PS1 ? 65535 : 255; if (c_wert < 0) c_wert = 0; if (c_wert > max) c_wert = max; }
  if (cw == Z_POKE && !poke) { c_stelle = (c_stelle + d + 12) % 12; if (d10) { static const char X[] = "0123456789ABCDEF"; int k = (int)(strchr(X, c_hex[c_stelle]) - X); c_hex[c_stelle] = X[(k + d10 + 16) & 15]; } if (DR(KREUZ)) { char t[20], n[60], msg[200]; snprintf(t, sizeof t, "%.8s %s", c_hex, c_hex + 8); snprintf(n, sizeof n, "Eigener Code %s", t); codes_dazu(NULL, n, t, msg, sizeof msg); melde(msg); } return; }
  if (cw == Z_DB) { if (DR(KREUZ)) { sm_offen = true; sm_alle = false; sm_codes = false; sm_w = 0; sammlung_suchen(spiel_name, false); if (!fund_n) { char o[PFAD]; snprintf(o, sizeof o, "%s", spiel_pfad); char *e = strrchr(o, '/'); if (e) { *e = 0; sammlung_suchen(basisname(o), false); } } if (!fund_n) { sm_alle = true; sammlung_suchen("", true); } } return; }
  if (cw == Z_POKE) { c_stelle = (c_stelle + d + 8) % 8; static const int P[] = {10000, 1000, 100, 10, 1, 100, 10, 1}; int *v = c_stelle < 5 ? &c_adr : &c_poke, max = c_stelle < 5 ? 65535 : 255, neu = *v + d10 * P[c_stelle]; if (neu >= (c_stelle < 5 ? 2 : 0) && neu <= max) *v = neu; }
  if (code) { if (DR(KREUZ)) codes_schalten(cw - Z_LISTE - tz); else if (DR(QUADRAT)) codes_weg(cw - Z_LISTE - tz); return; }
  if (liste) { Cheat *k = &cheats[cw - Z_LISTE - tz - codes_n]; if (d || d10) { k->wert = (uint16_t)((k->wert + d + d10 * 10) & (k->wort ? 65535 : 255)); cheat_sichern(); } if (DR(QUADRAT)) { cheat_weg(cw - Z_LISTE - tz - codes_n); return; } if (DR(KREUZ)) { k->an = !k->an; cheat_sichern(); } return; }
  if (cw >= Z_LISTE && DR(QUADRAT) && m) { for (int i = 0; i < tz; i++) { uint16_t v = cheat_lesen(t[i], &wo); cheat_dazu(t[i], v, wo); } melde("Alle Treffer festgehalten"); return; }
  if (!DR(KREUZ)) return; c_text[0] = 0;
  if (cw == Z_WERT) { c_treffer = cheat_suche_wert(c_wert); } else if (cw >= Z_WENIGER && cw <= Z_GLEICH) { if (!cheat_schritte()) snprintf(c_text, sizeof c_text, "Erst „Neue Suche beginnen“ wählen"); else c_treffer = cheat_suche_vergleich(cw == Z_WENIGER ? -1 : cw == Z_MEHR ? 1 : 0); }
  else if (cw == Z_NEU) { cheat_neu(); c_treffer = cheat_suche_vergleich(0); snprintf(c_text, sizeof c_text, "Suche läuft. Spiel weiter und komm zurück, sobald sich der Wert geändert hat."); }
  else { bool p = cw == Z_POKE; wo = false; uint32_t a = p ? (uint32_t)c_adr : t[cw - Z_LISTE]; uint16_t v = p ? (uint16_t)c_poke : cheat_lesen(a, &wo); char z[120]; if (cheat_dazu(a, v, wo)) snprintf(z, sizeof z, "Festgehalten: %u bleibt auf %u", a, v); else snprintf(z, sizeof z, "Mehr als %d Cheats gehen nicht", CHEATS_MAX); melde(z); }
}
static void pause_menue(void) {
  kasten(0, 0, B, H, 0xFF06060F, 170); int x = 560, w = 800, y0 = 120;
  if (cheat_offen) { cheat_menue(); return; }
  rund(x, y0, w, 850, 28, 0xFF15152B, 245); text(x + 44, y0 + 66, spiel_name, 36, 1, C_TEXT, w - 88);
  if (disk_wahl >= 0) {
    text(x + 44, y0 + 110, sys == PS1 ? "Welche CD einlegen?" : "Welche Diskette einlegen?", 26, 0, C_MATT, 0); int von = disk_wahl > 8 ? disk_wahl - 8 : 0;
    if (!disks_n) text(x + 44, y0 + 190, sys == PS1 ? "Keine CDs in deiner Liste" : "Keine Disketten in deiner Liste", 28, 0, C_TEXT, 0);
    for (int i = von; i < disks_n && i < von + 9; i++) { int y = y0 + 140 + (i - von) * 66; if (i == disk_wahl) rund(x + 24, y, w - 48, 58, 14, C_ORANGE, 255); char cn[120], cz[160]; if (disks[i] >= CD_KERN) { if (!kern_cd_name(disks[i] - CD_KERN, cn, sizeof cn)) cn[0] = 0; snprintf(cz, sizeof cz, "CD %d%s%s", disks[i] - CD_KERN + 1, *cn ? ": " : "", cn); } text(x + 48, y + 39, disks[i] >= CD_KERN ? cz : spiele[disks[i]].name, 28, i == disk_wahl, i == disk_wahl ? C_DUNKEL : C_TEXT, w - 96); }
    hilfe((const char *const[]){"x", "Einlegen", "o", "Zurück", NULL});
    if (DR(HOCH) && disk_wahl) disk_wahl--; if (DR(RUNTER) && disk_wahl < disks_n - 1) disk_wahl++; if (DR(KREIS | MENUETASTE)) disk_wahl = -1;
    else if (DR(KREUZ) && disks_n && disks[disk_wahl] >= CD_KERN) { int c = disks[disk_wahl] - CD_KERN; char t[80]; snprintf(t, sizeof t, kern_cd_einlegen(c) ? "CD %d eingelegt" : "CD %d ließ sich nicht einlegen", c + 1); melde(t); disk_wahl = -1; pause_offen = false; sperre = true; }
    else if (DR(KREUZ) && disks_n) { Spiel *s = &spiele[disks[disk_wahl]]; char t[260]; snprintf(t, sizeof t, kern_disk_wechseln(s->pfad) ? "Eingelegt: %s" : "Ging nicht: %s", s->name); melde(t); disk_wahl = -1; pause_offen = false; sperre = true; }
    return; }
  for (int i = 0; i < PAUSE_N; i++) { int y = y0 + 100 + i * 66; bool an = i == pm; if (an) rund(x + 24, y, w - 48, 58, 14, C_ORANGE, 255); uint32_t c = an ? C_DUNKEL : C_TEXT; text(x + 48, y + 39, pause_name(i), 28, an, c, 0);
    char r[60] = ""; if (i == 1 || i == 2) snprintf(r, sizeof r, "‹ Platz %d ›", pm_slot); if (i == 3) { int k = 0; for (int c = 0; c < cheats_n; c++) k += cheats[c].an; for (int c = 0; c < codes_n; c++) k += codes[c].an; if (k) snprintf(r, sizeof r, "%d an", k); } if (i == 5 && sys == C64) snprintf(r, sizeof r, "‹ %s ›", W_PORT[ein.port]); if (i == 6) snprintf(r, sizeof r, "‹ %s ›", W_FORMAT[ein.format]); if (i == 7) snprintf(r, sizeof r, "‹ %s ›", W_AN[ein.scan]);
    if (*r) text(x + w - 48 - breite(r, 26, 0), y + 38, r, 26, 0, an ? C_DUNKEL : C_MATT, 0); }
  hilfe((const char *const[]){"x", "Auswählen", "o", "Weiterspielen", NULL});
  if (DR(HOCH)) pm = (pm + PAUSE_N - 1) % PAUSE_N; if (DR(RUNTER)) pm = (pm + 1) % PAUSE_N;
  int d = DR(RECHTS) ? 1 : DR(LINKS) ? -1 : 0; bool ok = DR(KREUZ); char p[PFAD], e[16], t[80];
  if (DR(KREIS | MENUETASTE)) { pause_offen = false; sperre = true; return; }
  if (pm == 1 || pm == 2) pm_slot = (pm_slot - 1 + d + 4) % 4 + 1;
  if (pm == 5 && sys == PS1) { if (ok) { select_rest = 12; pause_offen = false; sperre = true; } return; }
  if (pm >= 5 && pm <= 7 && (d || ok)) { int *v = pm == 5 ? &ein.port : pm == 6 ? &ein.format : &ein.scan; int n = pm == 6 ? 3 : 2; *v = (*v + (d ? d : 1) + n) % n; ein_anwenden(); ein_sichern(); return; }
  if (!ok) return;
  snprintf(e, sizeof e, "stand%d", pm_slot); stand_pfad(p, sizeof p, spiel_pfad, e);
  switch (pm) {
  case 1: snprintf(t, sizeof t, kern_speichern(p) ? "Gespeichert auf Platz %d" : "Speichern auf Platz %d ging nicht", pm_slot); melde(t); break;
  case 2: if (!datei_da(p)) { snprintf(t, sizeof t, "Platz %d ist noch leer", pm_slot); melde(t); return; } melde(kern_wiederherstellen(p) ? "Spielstand geladen" : "Der Spielstand passt nicht"); break;
  case 3: cheat_offen = true; sm_offen = false; cw = 0; return;
  case 4: disks_suchen(); disk_wahl = 0; return;
  case 8: kern_reset(); break;
  case 9: { char a[PFAD], n[200]; strcpy(a, spiel_pfad); strcpy(n, spiel_name); spiel_starten(a, n, false); break; }
  case 10: spiel_beenden(); return; }
  pause_offen = false; sperre = true;
}
static void hinweis_zeichnen(void) { if (*hinweis && SDL_GetTicks() < hinweis_bis) { int w = breite(hinweis, 28, 1) + 64; rund((B - w) / 2, 880, w, 68, 34, 0xFF15152B, 245); mitte(B / 2, 924, hinweis, 28, 1, C_TEXT); } }
static void spiel_lauf(void) {
  static double konto; static Uint64 zuletzt; Uint64 f = SDL_GetPerformanceFrequency(), t = SDL_GetPerformanceCounter(); double dt = (double)(t - zuletzt) / f; zuletzt = t; if (dt > .1) dt = .1;
  if (!pause_offen && DR(MENUETASTE)) { pause_offen = true; pm = 0; disk_wahl = -1; cheat_offen = false; neu_gedrueckt = 0; if (ton_dev) SDL_ClearQueuedAudio(ton_dev); vorschau_sichern(); }
  if (!pause_offen) {
    if (sperre && !(roh[0] | roh[1])) sperre = false; bool vor = !sperre && (sys == C64 ? roh[0] & J(R2) : !ein.pad && (roh[0] & J(R3)));
    for (int i = 0; i < 2; i++) { unsigned b = sperre ? 0 : roh[i] & 0xFFFF;
      if (sys == C64) b &= ~(OPTIONEN | J(R2) | J(SELECT)); else if (!ein.pad) { if (b & J(L3)) b |= J(SELECT); b &= ~(J(L3) | J(R3)); } else if ((b & (J(L3) | J(R3))) == (J(L3) | J(R3))) b = (b & ~(J(L3) | J(R3))) | J(SELECT);
      if (!i && select_rest > 0) { select_rest--; b |= J(SELECT); } pad_bits[i] = b; }
    static Uint32 karte_zeit; if (SDL_GetTicks() - karte_zeit > 5000) { karte_zeit = SDL_GetTicks(); karte_sichern(false); }
    if (vor || kern_warp()) { ton_stumm = true; Uint64 bis = t + f / 75; int n = 0; do kern_frame(); while (++n < 40 && SDL_GetPerformanceCounter() < bis); ton_stumm = false; konto = 0; }
#ifndef FOX_TEST
    else if (ton_dev) { for (int n = 0; n < 4 && ton_ms() < 50; n++) kern_frame(); }
    else { konto += dt * bild_fps; if (konto > 4) konto = 4; while (konto >= 1) { kern_frame(); konto -= 1; } }
#else
    else kern_frame();
#endif
  }
  bild_zeichnen();
  if (!pause_offen && !sperre && (sys == C64 ? roh[0] & J(R2) : !ein.pad && (roh[0] & J(R3)))) { rund(96, 60, 190, 56, 28, 0xFF15152B, 230); text(124, 98, "Vorspulen", 26, 1, C_TEXT, 0); }
  if (pause_offen) pause_menue();
}

// ---------- Hauptmenue ----------
static const char *const REITER[] = {"Meine Spiele", "Store", "Handy", "Einstellungen"}; static int reiter, wahl[4]; static int dl_zuletzt = -1;
static void kopf(void) {
  memcpy(px, hinten, B * H * 4); logo(96, 52, 104); text(216, 102, APP_NAME, 34, 1, C_TEXT, 0);
  int ux = taste(528, 90, "OPTIONS") + 10; for (int i = 0; i < 3; i++) { bool an = i == sys; const char *n = i == PS2 ? "PS2" : i ? "PS1" : "C64"; int b = breite(n, 24, 1) + 20; if (an) rund(ux, 68, b, 44, 22, C_ORANGE, 255); text(ux + 10, 99, n, 24, 1, an ? C_DUNKEL : C_MATT, 0); ux += b; } text(217, 138, "Design by Mr.Fox", 23, 0, C_MATT, 0);
  int w = 0; for (int i = 0; i < 4; i++) w += breite(REITER[i], 28, 1) + 64; int x = B - 96 - w - 62; taste(x - 62, 104, "L1");
  for (int i = 0; i < 4; i++) { int b = breite(REITER[i], 28, 1) + 64; if (i == reiter) rund(x, 74, b, 60, 30, C_ORANGE, 255); text(x + 32, 114, REITER[i], 28, 1, i == reiter ? C_DUNKEL : C_MATT, 0); x += b; } taste(x + 12, 104, "R1");
  for (int i = 0; i < 5; i++) kasten(96 + i * 346, 182, 345, 5, REGENBOGEN[i], 255);
}
static void zeile(int i, int y, bool an, const char *t, const char *u, const char *r, uint32_t rc) {
  (void)i; rund(96, y, 1020, 84, 16, an ? C_ORANGE : C_KARTE, an ? 255 : 220); int rw = r && *r ? breite(r, 24, 1) + 24 : 0;
  text(124, y + 38, t, 30, 1, an ? C_DUNKEL : C_TEXT, 964 - rw); text(124, y + 69, u, 23, 0, an ? 0xFF4A2200 : C_MATT, 964 - rw); if (rw) text(1116 - rw, y + 51, r, 24, 1, an ? C_DUNKEL : rc, 0);
}
#define ZEILEN 7
#define OBEN 300
static void rollen(int n, int *w, int *von) { if (*w >= n) *w = n - 1; if (*w < 0) *w = 0; *von = *w > 3 ? *w - 3 : 0; if (*von > n - ZEILEN) *von = n > ZEILEN ? n - ZEILEN : 0; }
static void blaettern(int n, int *w) { if (DR(HOCH)) *w = *w ? *w - 1 : n - 1; if (DR(RUNTER)) *w = *w < n - 1 ? *w + 1 : 0; if (DR(J(L2))) *w -= ZEILEN; if (DR(J(R2))) *w += ZEILEN; if (*w >= n) *w = n - 1; if (*w < 0) *w = 0; }
static void leiste(int n, int von) { if (n <= ZEILEN) return; int h = 644 * ZEILEN / n; if (h < 40) h = 40; rund(1130, OBEN + (636 - h) * von / (n - ZEILEN), 8, h, 4, C_KARTE2, 255); }
static void karte(void) { rund(1164, 216, 660, 728, 24, C_KARTE, 235); }
// Filterleiste, mit links/rechts umschalten
static int filter[2]; static int treffer[20001], treffer_n;
static const char *const F_SPIELE[] = {"Alle", "Spiele", "Demos", "Diskette", "Kassette", "Modul", "Programm", NULL}, *const F_PS1[] = {"Alle", "Spiele", "Demos", "CD", "Programm", NULL}, *const F_PS2[] = {"Alle", NULL}, *const F_LADEN[] = {"Alle", "Ballern", "Action", "Rennen", "Knobeln", "Abenteuer", "Demos", "Andere", NULL};
static void filterleiste(const char *const *f, int *w, int *auswahl) {
  int n = anzahl(f), x = 96; if (DR(LINKS)) { *w = (*w + n - 1) % n; *auswahl = 0; } if (DR(RECHTS)) { *w = (*w + 1) % n; *auswahl = 0; }
  for (int i = 0; i < n; i++) { int gr = n > 7 ? 24 : 26, pol = n > 7 ? 16 : 22, b = breite(f[i], gr, i == *w) + 2 * pol; rund(x, 216, b, 56, 28, i == *w ? C_TEXT : C_KARTE2, i == *w ? 255 : 200); text(x + pol, 253, f[i], gr, i == *w, i == *w ? 0xFF15152B : C_MATT, 0); x += b + (n > 7 ? 8 : 12); }
}
// Ein Coverbild im Speicher halten
static unsigned char *cb; static int cbw, cbh; static char cb_von[PFAD]; static Uint32 cb_zeit;
static bool cover_laden(const char *p) {
  if (strcmp(cb_von, p)) { stbi_image_free(cb); int k; cb = stbi_load(p, &cbw, &cbh, &k, 3); snprintf(cb_von, sizeof cb_von, "%s", p); cb_zeit = SDL_GetTicks(); } return cb != NULL; }
static void cover_zeigen(int x0, int y0, int w, int h) { // ganz sichtbar, Rest dunkel
  rund(x0, y0, w, h, 16, 0xFF0B0B18, 255); int zw = w, zh = (int)((long)w * cbh / cbw); if (zh > h) { zh = h; zw = (int)((long)h * cbw / cbh); } x0 += (w - zw) / 2; y0 += (h - zh) / 2; if (zw < 1 || zh < 1) return;
  float s = (float)cbw / zw; int k = s > 1.5f ? (int)ceilf(s) : 1; if (k > 6) k = 6;
  for (int y = 0; y < zh; y++) for (int x = 0; x < zw; x++) { unsigned r = 0, g = 0, b = 0; for (int j = 0; j < k; j++) for (int i = 0; i < k; i++) { int u = (int)((x + (i + .5f) / k) * s), v = (int)((y + (j + .5f) / k) * cbh / zh); if (u >= cbw) u = cbw - 1; if (v >= cbh) v = cbh - 1; const unsigned char *p = cb + (v * cbw + u) * 3; r += p[0]; g += p[1]; b += p[2]; } unsigned n = k * k; punkt(x0 + x, y0 + y, 0xFF000000 | r / n << 16 | g / n << 8 | b / n, 255); }
}
static void platzhalter(void) { rund(1204, 256, 580, 406, 16, sys == PS2 ? 0xFF2A62B0 : sys == PS1 ? 0xFF5A6075 : 0xFF3B3BB0, 255); rund(1250, 296, 488, 326, 4, sys == PS2 ? 0xFF173A6C : sys == PS1 ? 0xFF3A3F50 : 0xFF2B2B90, 255); logo(1394, 359, 200); }
static int marke(int x, int y, const char *t, uint32_t c) { int b = breite(t, 24, 1) + 32; rund(x, y, b, 42, 21, c, 255); text(x + 16, y + 30, t, 24, 1, 0xFF12121F, 0); return x + b + 12; }
static void groesse_text(int64_t g, char *o, size_t n) { if (g >= 10 << 20) snprintf(o, n, "%d MB", (int)(g >> 20)); else snprintf(o, n, "%d KB", (int)((g + 1023) / 1024)); }
static uint32_t format_farbe(const char *art) { return *art == 'C' ? 0xFF9FD0FF : *art == 'D' ? 0xFF8FB4FF : *art == 'K' ? 0xFFF2D33C : *art == 'M' ? 0xFF6FE0B8 : *art == 'P' ? 0xFFFFA45C : 0xFFC9C9DD; }
static void endung_gross(const char *d, char *o) { const char *e = strrchr(d, '.'); int i = 0; if (e) for (e++; e[i] && i < 7; i++) o[i] = e[i] >= 'a' && e[i] <= 'z' ? e[i] - 32 : e[i]; o[i] = 0; }

// Was fuer PS2 noch fehlt oder wo die Spiele hinkommen
static bool ps2_bereit(void) { static Uint32 zeit; static bool da; if (!zeit || SDL_GetTicks() - zeit > 3000) { zeit = SDL_GetTicks() + 1; da = ps2_installiert(); } return da; }
static void ps2_hinweis(int y) {
  if (!ps2_bereit()) { text(1204, y, "PS5SX2 fehlt noch", 28, 1, C_ROT, 0); absatz(1204, y + 40, 580, y > 800 ? "Anleitung bei GitHub: Swordpdf/PS5SX2" : "PS2-Spiele laufen in der kostenlosen App PS5SX2. Die Anleitung zum Installieren steht bei GitHub: Swordpdf/PS5SX2", 25, C_MATT); }
  else absatz(1204, y, 580, "Schick deine eigenen PS2-Spiele vom Handy oder leg sie in den Ordner /data/PCSX2/games. Auf USB geht der Ordner „games“.", 26, C_MATT);
}
static void r_spiele(void) {
  const char *const *fl = sys == PS2 ? F_PS2 : sys == PS1 ? F_PS1 : F_SPIELE; filterleiste(fl, &filter[0], &wahl[0]); int f = filter[0]; treffer_n = 0; if (f < 2 && sys == C64) treffer[treffer_n++] = -1;
  for (int i = 0; i < spiele_n && treffer_n < 20000; i++) { Spiel *s = &spiele[i]; if (!f || (f == 1 && !s->demo) || (f == 2 && s->demo) || (f > 2 && !strcmp(s->art, fl[f]))) treffer[treffer_n++] = i; }
  int n = treffer_n, von; karte(); char r[64], p[PFAD];
  if (!n) { rund(96, OBEN, 1020, 120, 16, C_KARTE, 220); text(124, OBEN + 70, sys == PS2 ? "Noch keine PS2-Spiele da" : sys == PS1 && !f ? "Noch keine PS1-Spiele da" : "Hier ist noch nichts drin", 30, 1, C_TEXT, 0); platzhalter(); if (sys == PS2) ps2_hinweis(710); if (sys == PS1 && !f) absatz(1204, 720, 580, "Hol dir freie Spiele im Store, schick eigene vom Handy oder leg sie auf USB in den Ordner „ps1“.", 26, C_MATT); hilfe((const char *const[]){"o", "App beenden", NULL}); return; }
  char gt[40]; blaettern(n, &wahl[0]); rollen(n, &wahl[0], &von); int w = wahl[0];
  for (int i = von; i < n && i < von + ZEILEN; i++) { int y = OBEN + (i - von) * 92; if (treffer[i] < 0) zeile(0, y, w == i, "C64 einschalten", "Direkt ins BASIC, ganz ohne Spiel", "", 0); else { Spiel *s = &spiele[treffer[i]]; char u[200]; snprintf(u, sizeof u, "%s%s%s", s->demo ? "Demo, " : "", s->art, strncmp(s->pfad, "/mnt/", 5) ? "" : " auf USB"); zeile(i, y, w == i, s->name, u, s->endung, format_farbe(s->art)); } } leiste(n, von);
  Spiel *s = treffer[w] >= 0 ? &spiele[treffer[w]] : NULL; const char *pf = s ? s->pfad : ""; stand_pfad(p, sizeof p, pf, "auto"); bool stand = datei_da(p); char c[PFAD];
  if (s && bib_cover(pf, c, sizeof c) && cover_laden(c)) cover_zeigen(1204, 256, 580, 406);
  else if (vorschau_holen(pf)) for (int y = 0; y < 406; y++) for (int x = 0; x < 580; x++) punkt(1204 + x, 256 + y, vorschau[y * 272 / 406 * 384 + x * 384 / 580], 255); else platzhalter();
  text(1204, 720, s ? s->name : "C64 einschalten", 34, 1, C_TEXT, 580);
  if (s) { int x = marke(1204, 744, s->endung, format_farbe(s->art)); groesse_text(s->groesse, gt, sizeof gt); snprintf(r, sizeof r, "%s, %s", s->art, gt); text(x, 774, r, 26, 0, C_MATT, 1784 - x); }
  if (s && sys == PS2) { if (ps2_bereit()) absatz(1204, 830, 580, "Startet in PS5SX2. Fox Emulator wird dabei beendet.", 25, C_MATT); else ps2_hinweis(830); }
  else if (stand) text(1204, 842, "Spielstand vorhanden", 26, 1, C_GUT, 0); else if (!spiele_n) absatz(1204, 790, 580, "Noch keine Spiele da. Hol dir welche im Store oder schick sie vom Handy.", 26, C_MATT);
  if (stand) hilfe((const char *const[]){"x", "Weiterspielen", "q", "Neu starten", "o", "App beenden", NULL}); else hilfe((const char *const[]){"x", "Starten", "o", "App beenden", NULL});
  if (DR(KREUZ | QUADRAT)) spiel_starten(pf, s ? s->name : "C64 BASIC", stand && DR(KREUZ));
}
// ---------- Store ----------
static const char *netz_laeuft_text(void) { return angebote_n ? "Eigene Seiten hinzufügen" : "Der Store wird geladen …"; }
#define KW 264
#define KH 188
typedef struct { char pfad[PFAD]; uint32_t px[KW * KH]; Uint32 benutzt; bool da, ok; } Kachel;
static Kachel kacheln[40]; static int kachel_rest; // hoechstens ein Bild je Durchlauf laden, damit nichts ruckelt
static const uint32_t *kachel(const char *pfad) {
  Kachel *alt = &kacheln[0]; for (int i = 0; i < 40; i++) { Kachel *k = &kacheln[i]; if (k->da && !strcmp(k->pfad, pfad)) { k->benutzt = SDL_GetTicks(); return k->ok ? k->px : NULL; } if (!k->da || (alt->da && k->benutzt < alt->benutzt)) alt = k; }
  if (kachel_rest <= 0) return NULL; kachel_rest--;
  int w, h, n; unsigned char *b = stbi_load(pfad, &w, &h, &n, 3); alt->da = true; alt->ok = b != NULL; alt->benutzt = SDL_GetTicks(); snprintf(alt->pfad, sizeof alt->pfad, "%s", pfad); if (!b) return NULL;
  // Bild fuellt die Kachel, Ueberstand wird abgeschnitten
  float s = fminf((float)w / KW, (float)h / KH); float ox = (w - KW * s) / 2, oy = (h - KH * s) / 2; int f = s > 1.5f ? (int)ceilf(s) : 1; if (f > 6) f = 6;
  for (int y = 0; y < KH; y++) for (int x = 0; x < KW; x++) { unsigned r = 0, g = 0, c = 0; for (int j = 0; j < f; j++) for (int i = 0; i < f; i++) { int u = (int)(ox + (x + (i + .5f) / f) * s), v = (int)(oy + (y + (j + .5f) / f) * s); if (u < 0) u = 0; if (v < 0) v = 0; if (u >= w) u = w - 1; if (v >= h) v = h - 1; const unsigned char *p = b + (v * w + u) * 3; r += p[0]; g += p[1]; c += p[2]; } unsigned q = f * f; alt->px[y * KW + x] = 0xFF000000 | r / q << 16 | g / q << 8 | c / q; }
  stbi_image_free(b); return alt->px;
}
typedef struct { char titel[130]; int von, n; } Regal;
static Regal regale[60]; static int regale_n, regal_wahl, platz_wahl[60], laden_sys = -1; 
static void regal(const char *titel, int art, const char *wert) { // art 0 Tipps, 1 Spielart, 2 Demos, 3 andere, 4 eigene Quelle
  if (regale_n == 59) return; Regal *r = &regale[regale_n]; r->von = treffer_n; snprintf(r->titel, sizeof r->titel, "%s", titel);
  for (int i = 0; i < angebote_n && treffer_n < 20000; i++) { Angebot *g = &angebote[i]; if (g->sys != sys) continue; bool eigen = strcmp(g->quelle, "Fox-Auswahl") != 0, rein;
    bool bekannt = false; for (int k = 1; k <= 5; k++) bekannt |= !strcmp(g->genre, F_LADEN[k]);
    if (art == 4) rein = eigen && !strcmp(g->quelle, wert); else if (eigen) rein = false; else rein = art == 0 ? g->tipp : art == 1 ? !g->demo && !strcmp(g->genre, wert) : art == 2 ? g->demo : !g->demo && !bekannt;
    if (rein) treffer[treffer_n++] = i; }
  r->n = treffer_n - r->von; if (r->n) regale_n++;
}
static void regale_bauen(void) {
  regale_n = treffer_n = 0; static const char *const T[] = {"", "Ballerspiele", "Action", "Rennen", "Knobeln", "Abenteuer und Rollenspiele"};
  regal("Empfohlen", 0, NULL); for (int i = 1; i <= 5; i++) regal(T[i], 1, F_LADEN[i]); regal("Weitere Spiele", 3, NULL); regal("Demos", 2, NULL);
  char letzte[120] = ""; for (int i = 0; i < angebote_n; i++) { Angebot *g = &angebote[i]; if (g->sys != sys || !strcmp(g->quelle, "Fox-Auswahl") || !strcmp(g->quelle, letzte)) continue; snprintf(letzte, sizeof letzte, "%s", g->quelle); bool schon = false; for (int k = 0; k < i && !schon; k++) schon = angebote[k].sys == sys && !strcmp(angebote[k].quelle, letzte); if (!schon) regal(letzte, 4, letzte); }
  Regal *r = &regale[regale_n++]; snprintf(r->titel, sizeof r->titel, "Mehr Spiele"); r->von = treffer_n; r->n = 1; treffer[treffer_n++] = -1; // Kachel "Quelle hinzufuegen"
  if (laden_sys != sys) { laden_sys = sys; regal_wahl = 0; memset(platz_wahl, 0, sizeof platz_wahl); }
  if (regal_wahl >= regale_n) regal_wahl = regale_n - 1; for (int i = 0; i < regale_n; i++) if (platz_wahl[i] >= regale[i].n) platz_wahl[i] = regale[i].n - 1;
}
static void rahmen(int x, int y, int w, int h, uint32_t c) { rund(x - 7, y - 7, w + 14, h + 14, 18, c, 255); }
static void kachel_zeichnen(int x, int y, const Angebot *g, bool an) {
  if (an) rahmen(x, y, KW, KH, C_ORANGE); char c[PFAD]; const uint32_t *b = g && netz_cover(g, c, sizeof c) ? kachel(c) : NULL;
  if (b) { for (int j = 0; j < KH; j++) { int n = x + KW > B ? B - x : KW; if (n > 0) memcpy(px + (y + j) * B + x, b + j * KW, n * 4); } }
  else { kasten(x, y, KW, KH, sys == PS2 ? 0xFF1F4F8F : sys == PS1 ? 0xFF4A5064 : 0xFF33339A, 255); if (g) logo(x + KW / 2 - 50, y + 26, 100); else { kasten(x + KW / 2 - 4, y + 42, 8, 70, C_TEXT, 255); kasten(x + KW / 2 - 35, y + 73, 70, 8, C_TEXT, 255); } }
  kasten(x, y + KH - 44, KW, 44, 0xFF0A0A16, 215); text(x + 12, y + KH - 14, g ? g->name : "Quelle hinzufügen", 23, 1, C_TEXT, KW - 24 - (g && g->da ? 34 : 0));
  if (g && g->da) { rund(x + KW - 40, y + KH - 36, 28, 28, 14, C_GUT, 255); for (int i = 0; i < 6; i++) kasten(x + KW - 33 + i, y + KH - 22 + i, 3, 4, 0xFF0B2A18, 255); for (int i = 0; i < 10; i++) kasten(x + KW - 28 + i, y + KH - 17 - i, 3, 4, 0xFF0B2A18, 255); }
}
static void r_laden(void) {
  float a; char t[300], p[PFAD]; int st = netz_status(&a, t, sizeof t, p, sizeof p); char start[PFAD] = "", sname[200] = ""; int los = -1; kachel_rest = 1;
  netz_sperren(); regale_bauen();
  if (DR(HOCH) && regal_wahl) regal_wahl--; if (DR(RUNTER) && regal_wahl < regale_n - 1) regal_wahl++; Regal *r = &regale[regal_wahl]; int *pl = &platz_wahl[regal_wahl];
  if (DR(LINKS) && *pl) (*pl)--; if (DR(RECHTS) && *pl < r->n - 1) (*pl)++; if (DR(J(L2))) *pl = *pl > 5 ? *pl - 6 : 0; if (DR(J(R2))) *pl = *pl + 6 < r->n ? *pl + 6 : r->n - 1;
  Angebot *g = treffer[r->von + *pl] >= 0 ? &angebote[treffer[r->von + *pl]] : NULL;
  // Grosse Vorschau
  rund(96, 208, 1728, 262, 24, C_KARTE, 235); char c[PFAD], z[400]; int tx = 480; bool da = false;
  if (g) { char e[8]; if (netz_cover(g, c, sizeof c) && cover_laden(c)) cover_zeigen(112, 224, 340, 230); else { rund(112, 224, 340, 230, 16, sys == PS2 ? 0xFF2A62B0 : sys == PS1 ? 0xFF5A6075 : 0xFF3B3BB0, 255); logo(202, 259, 160); }
    text(tx, 268, g->name, 44, 1, C_TEXT, 860); endung_gross(g->datei, e); int x = marke(tx, 288, e, format_farbe(bib_art(g->datei))); if (g->demo) x = marke(x, 288, "Demo", 0xFFF0A0E0); else if (*g->genre) x = marke(x, 288, g->genre, 0xFFD9C8FF);
    char gt[40] = ""; if (g->groesse) groesse_text(g->groesse, gt, sizeof gt); snprintf(z, sizeof z, "%s%s%s", g->autor, *g->autor && *gt ? ", " : "", gt); text(x + 4, 318, z, 25, 0, C_MATT, 1360 - x);
    text(tx, 372, *g->info ? g->info : g->datei, 27, 0, C_TEXT, 880); snprintf(z, sizeof z, "Kostenlos, Lizenz: %s", g->lizenz); if (strcmp(g->quelle, "Fox-Auswahl")) snprintf(z, sizeof z, "Lizenz: %s, %s", g->lizenz, g->quelle); text(tx, 414, z, 23, 0, C_MATT, 880);
    da = g->da; if (da && DR(KREUZ)) { if (!netz_fertig(g, start, sizeof start)) g->da = false; snprintf(sname, sizeof sname, "%s", g->name); } else if (DR(KREUZ | QUADRAT) && st != 1) los = treffer[r->von + *pl];
    int kx = 1400; if (st == 1) { text(kx, 300, t, 25, 1, C_TEXT, 390); rund(kx, 322, 390, 22, 11, C_KARTE2, 255); int b = (int)(390 * a); if (b > 22) rund(kx, 322, b, 22, 11, C_ORANGE, 255); snprintf(z, sizeof z, "%d %%", (int)(a * 100)); text(kx, 384, z, 25, 1, C_TEXT, 0); }
    else { rund(kx, 288, 390, 72, 36, da ? C_GUT : C_ORANGE, 255); mitte(kx + 195, 334, da ? "Starten" : "Herunterladen", 30, 1, da ? 0xFF0B2A18 : C_DUNKEL); if (st) absatz(kx, 396, 390, t, 23, st == 2 ? C_GUT : C_ROT); }
  } else { text(128, 268, netz_laeuft_text(), 44, 1, C_TEXT, 1600); absatz(128, 322, 1500, "Trag mit dem Handy weitere Adressen ein: ein GitHub-Projekt, ein freies Spiel bei Archive.org oder eine Spieleliste. Jede Quelle bekommt hier ihr eigenes Regal. Kreuz zeigt dir den QR-Code.", 27, C_MATT); }
  // Zwei Regale sichtbar
  int von = regal_wahl; if (von > regale_n - 2) von = regale_n > 1 ? regale_n - 2 : 0;
  for (int i = von; i < regale_n && i < von + 2; i++) { Regal *q = &regale[i]; int y = 474 + (i - von) * 244; bool an = i == regal_wahl; text(96, y + 28, q->titel, 28, 1, an ? C_TEXT : C_MATT, 1300); if (q->n > 6) { snprintf(z, sizeof z, "%d von %d", platz_wahl[i] + 1, q->n); text(1824 - breite(z, 23, 0), y + 27, z, 23, 0, C_MATT, 0); }
    int w = platz_wahl[i], ab = w > 4 ? w - 4 : 0; if (ab > q->n - 6) ab = q->n > 6 ? q->n - 6 : 0; for (int k = ab; k < q->n && k < ab + 6; k++) kachel_zeichnen(96 + (k - ab) * 292, y + 46, treffer[q->von + k] >= 0 ? &angebote[treffer[q->von + k]] : NULL, an && k == w); }
  bool quelle = !g; netz_freigeben();
  if (quelle) hilfe((const char *const[]){"x", "QR-Code zeigen", "d", "Store neu laden", NULL}); else if (da) hilfe((const char *const[]){"x", "Starten", "q", "Noch mal laden", "d", "Store neu laden", NULL}); else hilfe((const char *const[]){"x", "Herunterladen", "d", "Store neu laden", "L2", "", "R2", "Weiter blättern", NULL});
  if (quelle && DR(KREUZ)) reiter = 2;
  if (DR(HOCH | RUNTER | LINKS | RECHTS)) netz_status_weg(); if (DR(DREIECK)) { netz_neu_laden(); melde("Der Store wird neu geladen"); } if (los >= 0) netz_herunterladen(los);
  if (st == 2 && dl_zuletzt != 2) bib_einlesen(); dl_zuletzt = st; if (*start) { if (datei_da(start)) spiel_starten(start, sname, false); else netz_neu_laden(); }
}
static void r_handy(void) {
  static char adr[200]; static Uint32 bis; static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(8)]; static bool da; char a[200] = "";
  if (SDL_GetTicks() > bis || !bis) { bis = SDL_GetTicks() + 3000; bool ok = web_adresse(a, sizeof a); if (!ok) da = false; else if (strcmp(a, adr) || !da) { uint8_t tmp[sizeof qr]; snprintf(adr, sizeof adr, "%s", a); da = qrcodegen_encodeText(a, tmp, qr, qrcodegen_Ecc_MEDIUM, 1, 8, qrcodegen_Mask_AUTO, true); } }
  rund(96, 216, 728, 728, 24, 0xFFFFFFFF, 255);
  if (da) { int n = qrcodegen_getSize(qr), s = 624 / n, o = (728 - n * s) / 2; for (int y = 0; y < n; y++) for (int x = 0; x < n; x++) if (qrcodegen_getModule(qr, x, y)) kasten(96 + o + x * s, 216 + o + y * s, s, s, 0xFF0B0B18, 255); } else mitte(460, 590, "Kein Netzwerk", 36, 1, 0xFF0B0B18);
  int y = 290; text(890, y, "Spiele vom Handy schicken", 44, 1, C_TEXT, 0); static const char *const S[] = {"Handy ins gleiche WLAN wie die PS5 bringen.", "QR-Code mit der Handy-Kamera scannen.", "Spiele für C64, PS1 oder PS2 auswählen und abschicken, oder eine neue Quelle eintragen."};
  for (int i = 0; i < 3; i++) { y += 84; rund(890, y - 34, 50, 50, 25, C_ORANGE, 255); char z[2] = {'1' + i, 0}; mitte(915, y, z, 28, 1, C_DUNKEL); y = absatz(962, y, 850, S[i], 30, C_TEXT) - 42; }
  y = absatz(890, y + 90, 920, "Fox Emulator legt jede Datei selbst in den richtigen Ordner. Das Spiel kannst du danach gleich vom Handy aus starten. Die App muss dabei offen bleiben.", 27, C_MATT);
  if (da) { char z[200]; snprintf(z, sizeof z, "%s", adr); text(890, y + 50, z, 25, 0, C_MATT, 930); } if (web_verbunden()) { rund(890, y + 90, 300, 58, 29, 0xFF1D4A35, 255); mitte(1040, y + 129, "Handy verbunden", 27, 1, C_GUT); }
  hilfe((const char *const[]){"L1", "", "R1", "Bereich wechseln", NULL});
}
static void r_einstellungen(void) {
  int idx[EIN_N], k = 0, von; for (int i = 0; i < EIN_N; i++) if (EIN[i].fuer & (sys == PS2 ? NUR_PS2 : sys == PS1 ? NUR_PS1 : NUR_C64)) idx[k++] = i;
  int n = k + 3, ka = k++; blaettern(n, &wahl[3]); rollen(n, &wahl[3], &von); int w = wahl[3];
  for (int i = von; i < n && i < von + ZEILEN; i++) { int y = OBEN - 84 + (i - von) * 92; if (i == ka) { char kt[300]; int ks = kachel_stand(kt, sizeof kt); static Uint32 kz; static bool kd; if (!kz || SDL_GetTicks() - kz > 3000) { kz = SDL_GetTicks() + 1; kd = kachel_da(); } zeile(i, y, i == w, "Auf den Startbildschirm", ks ? kt : kd ? "Die Kachel ist schon da. Kreuz legt sie neu an" : "Legt eine Kachel mit Fox-Symbol an", ks == 2 || (!ks && kd) ? "Fertig" : "", C_GUT); } else if (i == k) { char ut[300]; int us = update_stand(ut, sizeof ut); zeile(i, y, i == w, "Nach Updates suchen", us ? ut : "Installiert ist Version " FOX_VERSION, us == 3 ? "Fertig" : "", C_GUT); } else if (i == k + 1) zeile(i, y, i == w, "App beenden", "Zurück zum Homebrew-Menü", "", 0); else { char r[80]; int q = idx[i]; snprintf(r, sizeof r, "‹ %s ›", EIN[q].w[*EIN[q].wert]); zeile(i, y, i == w, EIN[q].name, EIN[q].info, r, C_ORANGE); } } leiste(n, von); karte();
  text(1204, 284, sys == PS2 ? "PS2-Spiele" : "Steuerung im Spiel", 34, 1, C_TEXT, 0); static const char *const T64[][2] = {{"x", "Feuer"}, {"o", "Joystick hoch (springen)"}, {"q", "Leertaste"}, {"d", "Bildschirm-Tastatur"}, {"R1", "F1"}, {"L1", "RUN/STOP"}, {"L2", "Joystick-Anschluss tauschen"}, {"R2", "Vorspulen (halten)"}, {"L3", "F7"}, {"R3", "RETURN"}, {"OPTIONS", "Pause und Spielstände"}, {0}};
  static const char *const TP[][2] = {{"x", "wie auf der PS1, alle Tasten"}, {"OPTIONS", "START"}, {"L3", "SELECT"}, {"R3", "Vorspulen (halten)"}, {"Touchpad", "Pause und Spielstände"}, {0}}, *const TA[][2] = {{"x", "wie auf der PS1, alle Tasten"}, {"OPTIONS", "START"}, {"L3", "und R3 zusammen: SELECT"}, {"Touchpad", "Pause und Spielstände"}, {0}};
  const char *const (*t)[2] = sys == C64 ? T64 : ein.pad ? TA : TP; int i = 0;
  if (sys == PS2) { ps2_hinweis(absatz(1204, 336, 580, "PS2-Spiele laufen in der App PS5SX2. Fox Emulator zeigt deine Spiele und startet sie dort. Steuerung, Speicherkarten, Grafik und Cheats stellst du in PS5SX2 ein.\n \nPS5SX2 braucht dazu das BIOS deiner eigenen PS2 im Ordner /data/PCSX2/bios.", 26, C_TEXT) + 30); } else for (; t[i][0]; i++) { int y = 332 + i * 50, x = taste(1204, y, t[i][0]); text(x < 1270 ? 1290 : x + 20, y + 9, t[i][1], 26, 0, C_TEXT, 0); }
  if (sys == PS1) { static Uint32 zeit; static bool bios; if (!zeit || SDL_GetTicks() - zeit > 3000) { zeit = SDL_GetTicks() + 1; bios = kern_bios(); } absatz(1204, 640, 580, bios ? "Eigenes BIOS gefunden, es wird benutzt." : "Läuft ohne BIOS mit eingebautem Ersatz. Falls ein Spiel nicht startet, leg dein eigenes BIOS (scph….bin) in den Ordner „system“.", 25, C_MATT); absatz(1204, 800, 580, "Jedes Spiel hat seine eigene Speicherkarte.", 25, C_MATT); }
  text(1204, 920, sys == PS2 ? "Version " FOX_VERSION ", PS2 über PS5SX2" : sys == PS1 ? "Version " FOX_VERSION ", Kern: PCSX-ReARMed" : "Version " FOX_VERSION ", Kern: VICE", 23, 0, C_MATT, 0);
  hilfe((const char *const[]){"x", "Ändern", "L1", "", "R1", "Bereich wechseln", NULL});
  int d = DR(RECHTS | KREUZ) ? 1 : DR(LINKS) ? -1 : 0; if (w == ka) { if (DR(KREUZ)) kachel_anlegen(); } else if (w == k) { if (DR(KREUZ)) update_suchen(true); } else if (w == k + 1) { if (DR(KREUZ)) ende = true; } else if (d) { int q = idx[w], z = anzahl(EIN[q].w); *EIN[q].wert = (*EIN[q].wert + d + z) % z; ein_sichern(); }
}
static bool frage_ende;
static void umschalten(void) { sys = (sys + 1) % SYS_N; ein_sichern(); memset(wahl, 0, sizeof wahl); filter[0] = filter[1] = 0; cb_von[0] = vorschau_von[0] = 0; vorschau_von[0] = 1; vorschau_von[1] = 0; netz_status_weg(); bib_einlesen(); }
static void menue(void) {
  if (web_neu()) { cb_von[0] = 0; bib_einlesen(); melde("Neues Spiel vom Handy angekommen"); netz_neu_laden(); }
  if (DR(OPTIONEN | TOUCH) && !frage_ende) { umschalten(); neu_gedrueckt = 0; }
  unsigned merk = neu_gedrueckt; if (frage_ende) neu_gedrueckt = 0;
  if (DR(J(L))) { reiter = (reiter + 3) % 4; neu_gedrueckt = 0; } else if (DR(J(R))) { reiter = (reiter + 1) % 4; neu_gedrueckt = 0; }
  kopf(); int vorher = reiter; if (DR(KREIS)) { if (reiter == 0) frage_ende = true; else reiter = 0; neu_gedrueckt = 0; merk = 0; }
  static int ks_alt; char kt[300]; int ks = kachel_stand(kt, sizeof kt); if (ks != ks_alt) { ks_alt = ks; if (ks > 1) melde(kt); }
  static int us_alt; char ut[300]; int us = update_stand(ut, sizeof ut); if (us != us_alt) { us_alt = us; if (us == 3 || (us == 2 && strstr(ut, "geladen"))) melde(ut); }
  if (us == 3) { int b = breite("Update fertig, bitte App neu starten", 24, 1) + 40; rund(B - 96 - b, 988, b, 46, 23, C_GUT, 255); text(B - 76 - b, 1019, "Update fertig, bitte App neu starten", 24, 1, 0xFF0B2A18, 0); }
  switch (vorher) { case 0: r_spiele(); break; case 1: r_laden(); break; case 2: r_handy(); break; default: r_einstellungen(); }
  if (frage_ende) { neu_gedrueckt = merk; kasten(0, 0, B, H, 0xFF06060F, 180); rund(610, 400, 700, 250, 28, 0xFF15152B, 255); mitte(960, 485, "Fox Emulator beenden?", 40, 1, C_TEXT); int x = taste(730, 575, "x"); x = text(x + 12, 584, "Beenden", 28, 0, C_TEXT, 0); x = taste(x + 60, 575, "o"); text(x + 12, 584, "Hier bleiben", 28, 0, C_TEXT, 0); if (DR(KREUZ)) ende = true; if (DR(KREIS)) frage_ende = false; }
}
static void hintergrund(void) {
  hinten = malloc(B * H * 4); for (int y = 0; y < H; y++) for (int x = 0; x < B; x++) { float t = (float)y / H, d = sqrtf((x - 200.f) * (x - 200.f) + (y - 60.f) * (y - 60.f)) / 1100; float g = d < 1 ? (1 - d) * (1 - d) * .22f : 0; float n = ((x * 7 + y * 13) % 17) / 17.f;
    int r = (int)(0x22 - t * 0x16 + g * 200 + n), gr = (int)(0x22 - t * 0x16 + g * 90 + n), b = (int)(0x4E - t * 0x34 + n); hinten[y * B + x] = 0xFF000000 | r << 16 | gr << 8 | b; }
}
static void zeigen(void) {
  SDL_Surface *s = SDL_GetWindowSurface(fenster); if (!s) { log_zeile("bild: %s", SDL_GetError()); ende = true; return; }
  if (s->w == B && s->h == H) SDL_BlitSurface(flaeche, NULL, s, NULL); else SDL_BlitScaled(flaeche, NULL, s, NULL);
#ifdef FOX_TEST
  if (*test_shot) { SDL_SaveBMP(flaeche, test_shot); *test_shot = 0; }
#endif
  SDL_UpdateWindowSurface(fenster);
}
static void basis_finden(const char *argv0) {
  const char *e = getenv("FOXC64_HOME"); if (e && *e) snprintf(basis, sizeof basis, "%s", e);
  else if (argv0 && argv0[0] == '/' && strrchr(argv0, '/') != argv0 && strstr(argv0, "homebrew")) { snprintf(basis, sizeof basis, "%s", argv0); *strrchr(basis, '/') = 0; }
  else snprintf(basis, sizeof basis, "/data/homebrew/FoxEmulatorPS5");
  char p[PFAD + 32]; for (int i = 0; i < 2; i++) { snprintf(p, sizeof p, "%s/spiele", basis); ordner_anlegen(p); snprintf(p, sizeof p, "%s/.test", basis); if (datei_schreiben(p, "1", 1)) { unlink(p); return; } snprintf(basis, sizeof basis, "/data/FoxEmulatorPS5"); } // nur lesbar (z. B. USB)
}
int main(int argc, char **argv) {
  basis_finden(argc ? argv[0] : NULL); log_zeile(APP_NAME " %s, Ordner %s", FOX_VERSION, basis);
  static const char *const O[] = {"Disketten", "Kassetten", "Module", "Programme", "Archive", "Demos", "PS1/Spiele", "PS1/Demos"}; for (int i = 0; i < 8; i++) { char p[PFAD + 64]; snprintf(p, sizeof p, "%s/spiele/%s", basis, O[i]); ordner_anlegen(p); }
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER)) { log_zeile("SDL: %s", SDL_GetError()); return 1; }
  fenster = SDL_CreateWindow(APP_NAME, SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, B, H, 0); flaeche = SDL_CreateRGBSurfaceWithFormat(0, B, H, 32, SDL_PIXELFORMAT_XRGB8888);
  if (!fenster || !flaeche) { log_zeile("Fenster: %s", SDL_GetError()); return 1; } SDL_SetSurfaceBlendMode(flaeche, SDL_BLENDMODE_NONE); px = flaeche->pixels; SDL_ShowCursor(0);
  if (!stbtt_InitFont(&schrift[0], a_normal, 0) || !stbtt_InitFont(&schrift[1], a_fett, 0)) { log_zeile("Schrift fehlt"); return 1; }
  hintergrund(); memcpy(px, hinten, B * H * 4); logo_app = true; logo(760, 250, 400); logo_app = false; mitte(960, 760, APP_NAME, 72, 1, C_TEXT); mitte(960, 815, "Design by Mr.Fox", 30, 0, C_MATT); for (int i = 0; i < 5; i++) kasten(760 + i * 80, 860, 80, 8, REGENBOGEN[i], 255); zeigen();
#ifndef FOX_TEST
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { SDL_AudioSpec w = {0}, h; w.freq = 48000; w.format = AUDIO_S16LSB; w.channels = 2; w.samples = 512; ton_dev = SDL_OpenAudioDevice(NULL, 0, &w, &h, 0); if (ton_dev) SDL_PauseAudioDevice(ton_dev, 0); }
  if (!ton_dev) log_zeile("Ton: %s", SDL_GetError());
#endif
  pads_finden(); ein_lesen(); kern_start(); ein_anwenden(); bib_einlesen(); netz_start(); web_start(); kachel_start(); if (!ein.upd) update_suchen(false); log_zeile("%d Spiele, %d Controller", spiele_n, pad_zahl);
#ifndef FOX_TEST
  SDL_Delay(700);
#endif
  while (!ende) {
    Uint32 t = SDL_GetTicks(); eingaben(); char p[PFAD];
    if (web_spielwunsch(p, sizeof p)) { if (modus == SPIEL) spiel_beenden(); frage_ende = false; bib_einlesen(); char n[200]; snprintf(n, sizeof n, "%.190s", basisname(p)); char *e = strrchr(n, '.'); if (e) *e = 0; for (int i = 0; i < spiele_n; i++) if (!strcmp(spiele[i].pfad, p)) snprintf(n, sizeof n, "%s", spiele[i].name); spiel_starten(p, n, false); }
    if (modus == SPIEL) spiel_lauf(); else menue();
    hinweis_zeichnen(); zeigen();
#ifndef FOX_TEST
    t = SDL_GetTicks() - t; if (t < 8) SDL_Delay(8 - t); // falls das Bild nicht auf den Fernseher wartet
#else
    (void)t;
#endif
  }
  if (modus == SPIEL) spiel_beenden();
  if (ton_dev) SDL_CloseAudioDevice(ton_dev); log_zeile("Ende"); SDL_Quit(); fflush(NULL); _Exit(0);
}
