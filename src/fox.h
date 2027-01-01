// Fox Emulator PS5 - gemeinsame Deklarationen. Lizenz: GPL 2 oder neuer
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#define FOX_VERSION "2.9"
#define APP_NAME "Fox Emulator PS5"
#define PFAD 1024

// --- Systeme ---
enum { C64, PS1, PS2, SYS_N };     // SYS_N zugleich: passt zu mehreren
extern int sys;                     // gerade gewaehltes System

// --- Speicherorte ---
extern char basis[PFAD];            // Ordner der App
void log_zeile(const char *fmt, ...);
bool ordner_anlegen(const char *p);
bool datei_da(const char *p);
char *datei_lesen(const char *p, size_t *len);      // mit free() freigeben, endet mit 0
bool datei_schreiben(const char *p, const void *d, size_t n); // erst .teil, dann umbenennen

// --- Spieleliste (bib.c) ---
typedef struct { char pfad[PFAD]; char name[200]; char art[16]; char endung[8]; bool demo; int64_t groesse; } Spiel;
extern Spiel *spiele; extern int spiele_n;
void bib_einlesen(void);             // nur im Haupt-Thread
bool bib_endung_ok(const char *name);
const char *bib_ordner(const char *name); // Unterordner passend zum Format
bool bib_zielpfad(const char *name, bool demo, char *out, size_t n); // saeubert den Namen
const char *bib_art(const char *name);
int bib_system(const char *name);    // C64, PS1, SYS_N = beides (M3U, Archive), -1 = unbekannt
int bib_system_pfad(const char *pfad); // wie oben, M3U und Archive nach dem Ordner
bool bib_zielpfad_in(const char *name, bool demo, const char *unter, char *out, size_t n); // unter = eigener Ordner eines PS1-Spiels, NULL = sicher C64
bool bib_ist_bild(const char *name);
bool bib_klingt_nach_demo(const char *name);
bool bib_cover(const char *spielpfad, char *out, size_t n); // Bild neben dem Spiel
const char *basisname(const char *p);

// --- Kern (kern.c) ---
bool kern_start(void);
bool kern_laden(int system, const char *pfad);   // NULL = BASIC
void kern_entladen(void);
void kern_frame(void);
bool kern_warp(void);
void kern_reset(void);
void kern_option(int system, const char *key, const char *wert);
bool kern_speichern(const char *pfad);
bool kern_wiederherstellen(const char *pfad);
uint8_t *kern_speicher(uint32_t *n);  // Arbeitsspeicher (C64: 64 KB, PS1: 2 MB) oder NULL
extern int kern_rate;                // Tonrate des laufenden Systems
void kern_controller(bool analog);   // nur PS1
void kern_karte_sichern(const char *pfad, bool immer); // Speicherkarte
void kern_karte_laden(const char *pfad);
int bios_einsortieren(const char *pfad, char *msg, size_t n); // 0 kein BIOS, 1 einsortiert, -1 Fehler
bool kern_bios(void);                // liegt ein PS1-BIOS im Ordner system?
bool kern_disk_wechseln(const char *pfad);
int kern_cds(void);                  // Zahl der CDs des laufenden PS1-Spiels
bool kern_cd_name(int i, char *o, size_t n);
bool kern_cd_einlegen(int i);
void kern_taste(bool unten, unsigned retrok, uint32_t zeichen, uint16_t mod);
extern const uint32_t *bild; extern int bild_w, bild_h, bild_pitch; extern double bild_fps, bild_aspekt;
extern unsigned pad_bits[2];         // Bits = RETRO_DEVICE_ID_JOYPAD_*
extern int16_t pad_achse[2][4];
extern bool ton_stumm;
void ton_ausgabe(const int16_t *d, size_t frames); // in main.c

// --- Netz (netz.c) ---
typedef struct { char name[160], autor[100], lizenz[80], info[300], genre[24], url[900], datei[240], sha[65], quelle[120], bild[700]; int64_t groesse; bool da, demo, tipp; int sys; } Angebot;
extern Angebot *angebote; extern int angebote_n;
void netz_start(void);
void netz_sperren(void); void netz_freigeben(void);  // schuetzt angebote + quellen
void netz_neu_laden(void);           // Katalog und Quellen im Hintergrund holen
bool netz_laedt(void);
void netz_herunterladen(int idx);
char *netz_text(const char *url, char *fehler, size_t fn); // mit free() freigeben
bool netz_datei(const char *url, const char *ziel, const char *sha256, char *fehler, size_t fn);
// Status: 0 nichts, 1 laeuft, 2 fertig, 3 Fehler
int netz_status(float *anteil, char *text, size_t n, char *pfad, size_t pn);
void netz_status_weg(void);
// Cover: liefert den lokalen Bildpfad oder holt es im Hintergrund
bool netz_cover(const Angebot *a, char *pfad, size_t n);
#define QUELLEN_MAX 32
extern char quellen[QUELLEN_MAX][400]; extern int quellen_n;
bool netz_fertig(const Angebot *a, char *o, size_t n); // schon geladen? dann der Pfad
bool quelle_dazu(const char *eingabe, int system, char *meldung, size_t n);
char *netz_codes(const char *name, char *f, size_t fn); // Cheat-Datei eines PS1-Spiels
void quelle_weg(int i);

// --- Handy-Verbindung (web.c) ---
void web_start(void);
bool web_adresse(char *out, size_t n);  // volle Adresse mit Schluessel
bool web_spielwunsch(char *pfad, size_t n); // vom Handy: dieses Spiel starten
bool web_neu(void);                  // es kam eine Datei an
bool web_verbunden(void);

// --- Kachel auf dem Startbildschirm (kachel.c) ---
#define KACHEL_ID "FOXE01508"
void kachel_start(void); void kachel_anlegen(void); bool kachel_da(void);
int kachel_stand(char *t, size_t n); // 1 laeuft, 2 fertig, 3 Fehler
int websrv_fragen(const char *weg, char *antwort, size_t n, int sekunden);

// --- PS2 ueber PS5SX2 (ps2.c) ---
const char *ps2_wurzel(void); bool ps2_installiert(void);
bool ps2_format(const char *name); bool ps2_pfad(const char *pfad);
bool ps2_zielpfad(const char *name, char *out, size_t n);
bool ps2_lesen(const char *iso, char *nummer, size_t n); // true: ISO ist ein PS2-Spiel
bool ps2_einsortieren(char *pfad, size_t n);             // PS2-ISO in den Ordner von PS5SX2 verschieben
bool ps2_cover(const char *spiel, char *out, size_t n);
bool ps2_starten(const char *spiel, char *msg, size_t n);

// --- Action-Replay-Codes fuer PS1 (codes.c) ---
#define CODES_MAX 60
#define SAMMLUNG_MAX 4000
typedef struct { uint32_t a; uint16_t w, frei; } CodeZeile;
typedef struct { char name[120]; bool an; int n; CodeZeile *z; } Code;
typedef struct { char name[120], *text; int nr; bool gut; } Angebotscode;
extern Code codes[CODES_MAX]; extern int codes_n;
void codes_laden(const char *datei);
bool codes_dazu(const char *datei, const char *name, const char *text, char *msg, size_t n); // datei NULL: laufendes Spiel
void codes_schalten(int i); void codes_weg(int i); int codes_finden(const char *text);
void codes_frame(void);
extern int fund[SAMMLUNG_MAX], fund_n; const char *sammlung_name(int i);
void sammlung_suchen(const char *spiel, bool alle); void sammlung_holen(int i); void sammlung_zu(void);
extern Angebotscode *acodes; extern int acodes_n; int sammlung_stand(char *fehler, size_t n); // 1 laedt, 2 fertig, 3 Fehler
void stand_pfad(char *o, size_t n, const char *spiel, const char *end);

// --- Cheats (cheat.c) ---
#define CHEATS_MAX 24
typedef struct { uint32_t adr; uint16_t wert; bool an, wort; } Cheat;
extern Cheat cheats[CHEATS_MAX]; extern int cheats_n;
void cheat_laden(const char *datei);     // Cheats des Spiels, neue Suche
void cheat_sichern(void);
void cheat_neu(void);
int cheat_suche_wert(int w);             // gibt die Zahl der Treffer zurueck
int cheat_suche_vergleich(int richtung); // -1 weniger, 0 gleich, 1 mehr
int cheat_treffer(uint32_t *adr, int max);
uint16_t cheat_lesen(uint32_t adr, bool *wort); // Wert an der Stelle, 16 Bit wenn so gefunden
int cheat_schritte(void);
bool cheat_dazu(uint32_t adr, uint16_t wert, bool wort);
void cheat_weg(int i);
void cheat_frame(void);                  // nach jedem C64-Bild

// --- Archive (archiv.c) ---
bool bib_ist_archiv(const char *name);
bool bib_fertig(const char *name, bool demo, char *out, size_t n); // startbare Datei, falls schon geladen
int archiv_auspacken(const char *datei, const char *name, bool demo, bool ps2, char *haupt, size_t hn, char *msg, size_t mn);
bool archiv_haupt(const char *name, char *out, size_t n);

// --- Updates (update.c) ---
void update_suchen(bool von_hand);
int update_stand(char *text, size_t n); // 0 nichts, 1 aktuell, 2 laeuft, 3 eingebaut (Neustart noetig), 4 Fehler
