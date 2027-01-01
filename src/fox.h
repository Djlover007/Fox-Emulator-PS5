// Fox C64 - gemeinsame Deklarationen. Lizenz: GPL 2 oder neuer
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define FOX_VERSION "1.2"
#define PFAD 1024

// --- Speicherorte ---
extern char basis[PFAD];            // Ordner der App
void log_zeile(const char *fmt, ...);
bool ordner_anlegen(const char *p);
bool datei_da(const char *p);
char *datei_lesen(const char *p, size_t *len);      // mit free() freigeben, endet mit 0
bool datei_schreiben(const char *p, const void *d, size_t n); // erst .teil, dann umbenennen

// --- Spieleliste (bib.c) ---
typedef struct { char pfad[PFAD]; char name[200]; char art[16]; char endung[8]; bool demo; long groesse; } Spiel;
extern Spiel *spiele; extern int spiele_n;
void bib_einlesen(void);             // nur im Haupt-Thread
bool bib_endung_ok(const char *name);
const char *bib_ordner(const char *name); // Unterordner passend zum Format
bool bib_zielpfad(const char *name, bool demo, char *out, size_t n); // saeubert den Namen
const char *bib_art(const char *name);
bool bib_ist_bild(const char *name);
bool bib_klingt_nach_demo(const char *name);
bool bib_cover(const char *spielpfad, char *out, size_t n); // Bild neben dem Spiel
const char *basisname(const char *p);

// --- Kern (kern.c) ---
bool kern_start(void);
bool kern_laden(const char *pfad);   // NULL = BASIC
void kern_entladen(void);
void kern_frame(void);
bool kern_warp(void);
void kern_reset(void);
void kern_option(const char *key, const char *wert);
const char *kern_option_lesen(const char *key);
bool kern_speichern(const char *pfad);
bool kern_wiederherstellen(const char *pfad);
uint8_t *kern_speicher(void);         // 64 KB RAM des C64 oder NULL
bool kern_disk_wechseln(const char *pfad);
void kern_taste(bool unten, unsigned retrok, uint32_t zeichen, uint16_t mod);
extern const uint32_t *bild; extern int bild_w, bild_h, bild_pitch; extern double bild_fps, bild_aspekt;
extern unsigned pad_bits[2];         // Bits = RETRO_DEVICE_ID_JOYPAD_*
extern int16_t pad_achse[2][4];
extern bool ton_stumm;
void ton_ausgabe(const int16_t *d, size_t frames); // in main.c

// --- Netz (netz.c) ---
typedef struct { char name[160], autor[100], lizenz[80], info[300], genre[24], url[900], datei[240], sha[65], quelle[120], bild[700]; long groesse; bool da, demo; } Angebot;
extern Angebot *angebote; extern int angebote_n;
void netz_start(void);
void netz_sperren(void); void netz_freigeben(void);  // schuetzt angebote + quellen
void netz_neu_laden(void);           // Katalog und Quellen im Hintergrund holen
bool netz_laedt(void);
void netz_herunterladen(int idx);
// Status: 0 nichts, 1 laeuft, 2 fertig, 3 Fehler
int netz_status(float *anteil, char *text, size_t n, char *pfad, size_t pn);
void netz_status_weg(void);
// Cover: liefert den lokalen Bildpfad oder holt es im Hintergrund
bool netz_cover(const Angebot *a, char *pfad, size_t n);
#define QUELLEN_MAX 32
extern char quellen[QUELLEN_MAX][400]; extern int quellen_n;
bool quelle_dazu(const char *eingabe, char *meldung, size_t n);
void quelle_weg(int i);

// --- Handy-Verbindung (web.c) ---
void web_start(void);
bool web_adresse(char *out, size_t n);  // volle Adresse mit Schluessel
bool web_spielwunsch(char *pfad, size_t n); // vom Handy: dieses Spiel starten
bool web_neu(void);                  // es kam eine Datei an
bool web_verbunden(void);

// --- Cheats (cheat.c) ---
#define CHEATS_MAX 24
typedef struct { uint16_t adr; uint8_t wert; bool an; } Cheat;
extern Cheat cheats[CHEATS_MAX]; extern int cheats_n;
void cheat_laden(const char *datei);     // Cheats des Spiels, neue Suche
void cheat_sichern(void);
void cheat_neu(void);
int cheat_suche_wert(int w);             // gibt die Zahl der Treffer zurueck
int cheat_suche_vergleich(int richtung); // -1 weniger, 0 gleich, 1 mehr
int cheat_treffer(uint16_t *adr, int max);
int cheat_schritte(void);
bool cheat_dazu(uint16_t adr, uint8_t wert);
void cheat_weg(int i);
void cheat_frame(void);                  // nach jedem C64-Bild

// --- Archive (archiv.c) ---
bool bib_ist_archiv(const char *name);
bool bib_fertig(const char *name, bool demo, char *out, size_t n); // startbare Datei, falls schon geladen
int archiv_auspacken(const char *datei, const char *name, bool demo, char *haupt, size_t hn, char *msg, size_t mn);
bool archiv_haupt(const char *name, char *out, size_t n);
