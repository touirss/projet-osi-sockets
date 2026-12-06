#ifndef COUCHES_H
#define COUCHES_H
#include <stdint.h>

#define TRAME_LEN 7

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

#endif