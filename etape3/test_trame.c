#include <stdio.h>
#include <string.h>
#include "couches.h"

static void afficher(const char *titre, const uint8_t *t) {
    printf("%s : ", titre);
    for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", t[i]);
    printf("\n");
}

int main(void) {
    uint8_t trame[TRAME_LEN], data[4], src, dst;
    char bits[TRAME_LEN * 8 + 1];

    if (realisation_Trame(1, 3, (uint8_t *)"Hi", 2, trame) < 0) return 1;
    afficher("Trame (hex)", trame);
    codage_Physique(trame, TRAME_LEN, bits);
    printf("Trame (bits) : %s (%d bits)\n", bits, (int)strlen(bits));

    printf("Controle sans erreur : %s\n", analyser_controle_Erreur(trame) ? "OK" : "ERREUR");

    extraire_Trame(trame, &src, &dst, data);
    printf("src=%d dst=%d data=%c%c\n", src, dst, data[0], data[1]);

    trame[2] ^= 0x01;   /* on corrompt un bit des données */
    afficher("Trame corrompue", trame);
    printf("Controle avec erreur : %s\n", analyser_controle_Erreur(trame) ? "OK" : "ERREUR");

    printf("Adresse invalide (10) : %s\n",
           realisation_Trame(10, 3, (uint8_t *)"Hi", 2, trame) < 0 ? "refusée" : "acceptée");
    return 0;
}