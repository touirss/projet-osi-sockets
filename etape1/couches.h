#ifndef COUCHES_H
#define COUCHES_H
#include <stdint.h>

/* Couche 1 : physique */
void codage_Physique(const uint8_t *octets, int n, char *bits);
int  decodage_Physique(const char *bits, uint8_t *octets);
void injecter_erreur(char *bits);
int  recv_ligne(int sock, char *buf, int max);

#endif