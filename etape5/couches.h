#ifndef COUCHES_H
#define COUCHES_H
#include <stdint.h>

#define TRAME_LEN 7
#define MAX_ROUTES 16
#define LOCAL 1
#define RELAI 2
#define NOROUTE 3
#define SEG_DATA 2
#define MAX_MSG 60

typedef struct { int dest; int saut; } Route;
typedef struct { uint8_t buf[MAX_MSG + 1]; int len; int attendu; } Reassemblage;

/* Couche 1 : physique */
void codage_Physique(const uint8_t *octets, int n, char *bits);
int  decodage_Physique(const char *bits, uint8_t *octets);
void injecter_erreur(char *bits);
int  recv_ligne(int sock, char *buf, int max);

/* Couche 2 : CRC et trame */
uint8_t calcul_CRC(const uint8_t *data, int n);
int     verifier_CRC(const uint8_t *data, int n, uint8_t crc);
int  realisation_Trame(uint8_t src, uint8_t dst, const uint8_t *data, int n, uint8_t *trame);
int  analyser_controle_Erreur(const uint8_t *trame);
void extraire_Trame(const uint8_t *trame, uint8_t *src, uint8_t *dst, uint8_t *data);

/* Couche 3 : routage */
int  charger_routage(const char *fichier, Route *table);
int  saut_suivant(const Route *t, int n, int dest);
int  port_de(int adresse);
int  connecter_a(int port);
int  traitement_Routage_emission(uint8_t src, uint8_t dst, const uint8_t *data, int n,
                                 const Route *t, int nt, uint8_t *trame, int *saut);
int  traitement_Routage_reception(uint8_t ma_adr, const Route *t, int nt,
                                  const uint8_t *trame, int *saut);

/* Couche 4 : transport (segmentation) */
int couche4_nb_segments(int n);
int couche4_construire(const uint8_t *msg, int n, int k, uint8_t *seg);
int couche4_recevoir(Reassemblage *r, const uint8_t *seg);

#endif