#ifndef COUCHES_H
#define COUCHES_H
#include <stdint.h>

/* Couche 1 : physique */
void codage_Physique(const uint8_t *octets, int n, char *bits);
int  decodage_Physique(const char *bits, uint8_t *octets);
void injecter_erreur(char *bits);
int  recv_ligne(int sock, char *buf, int max);

/* Couche 2 : CRC */
uint8_t calcul_CRC(const uint8_t *data, int n);
int     verifier_CRC(const uint8_t *data, int n, uint8_t crc);

#endif