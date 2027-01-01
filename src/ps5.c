// Nur PS5: dem SDK fehlt die CPU-Erkennung des Compilers. "Nichts Besonderes" melden reicht, dann laufen die Standardwege.
struct { unsigned hersteller, art, unterart, merkmale[1]; } __cpu_model;
int __cpu_indicator_init(void);
int __cpu_indicator_init(void) { return 0; }
