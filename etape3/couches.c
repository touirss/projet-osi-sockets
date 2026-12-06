#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "couches.h"

/* octets -> chaîne de '0'/'1' */
void codage_Physique(const uint8_t *octets, int n, char *bits) {
    int k = 0;
    for (int i = 0; i < n; i++)
        for (int b = 7; b >= 0; b--)
            bits[k++] = ((octets[i] >> b) & 1) ? '1' : '0';
    bits[k] = '\0';
}

/* Fonction inverse : chaîne de '0'/'1' -> octets (retourne le nombre d'octets) */
int decodage_Physique(const char *bits, uint8_t *octets) {
    int n = strlen(bits) / 8;
    for (int i = 0; i < n; i++) {
        uint8_t o = 0;
        for (int b = 0; b < 8; b++)
            o = (o << 1) | (bits[i * 8 + b] - '0');
        octets[i] = o;
    }
    return n;
}

/* Injection d'erreur : inverse un bit au hasard */
void injecter_erreur(char *bits) {
    int len = strlen(bits);
    if (len == 0) return;
    int pos = rand() % len;
    bits[pos] = (bits[pos] == '0') ? '1' : '0';
    printf("[Physique] Erreur injectée au bit %d\n", pos);
}

/* Lit jusqu'au '\n' (TCP est un flux : un recv peut couper les données) */
int recv_ligne(int sock, char *buf, int max) {
    int i = 0;
    char c;
    while (i < max - 1) {
        int n = recv(sock, &c, 1, 0);
        if (n <= 0) return -1;
        if (c == '\n') break;
        buf[i++] = c;
    }
    buf[i] = '\0';
    return i;
}
/* ===== Couche 2 : CRC, G(x) = x^7 + x + 1 = 10000011 ===== */
#define GEN 0x83

/* Fait entrer un bit dans le registre de 7 bits (division binaire par G) */
static uint8_t crc_bit(uint8_t reg, int bit) {
    uint8_t w = (uint8_t)((reg << 1) | bit);   /* fenêtre de 8 bits */
    if (w & 0x80) w ^= GEN;                    /* bit de poids fort à 1 -> XOR avec G */
    return w & 0x7F;
}

/* Émission : data suivi de 7 zéros, le reste de la division est le CRC */
uint8_t calcul_CRC(const uint8_t *data, int n) {
    uint8_t reg = 0;
    for (int i = 0; i < n; i++)
        for (int b = 7; b >= 0; b--)
            reg = crc_bit(reg, (data[i] >> b) & 1);
    for (int i = 0; i < 7; i++)
        reg = crc_bit(reg, 0);
    return reg;
}

/* Réception : on divise data + CRC (7 bits) par G. Reste 0 -> pas d'erreur */
int verifier_CRC(const uint8_t *data, int n, uint8_t crc) {
    uint8_t reg = 0;
    for (int i = 0; i < n; i++)
        for (int b = 7; b >= 0; b--)
            reg = crc_bit(reg, (data[i] >> b) & 1);
    for (int b = 6; b >= 0; b--)
        reg = crc_bit(reg, (crc >> b) & 1);
    return reg == 0;   /* 1 = trame correcte, 0 = erreur détectée */
}
/* ===== Couche 2 : réalisation de la trame (7 octets) ===== */

/* Construit la trame de 7 octets. Retourne 0 si OK, -1 si paramètres invalides */
int realisation_Trame(uint8_t src, uint8_t dst, const uint8_t *data, int n, uint8_t *trame) {
    if (src < 1 || src > 9 || dst < 1 || dst > 9 || n < 0 || n > 4) return -1;
    trame[0] = src;
    trame[1] = dst;
    for (int i = 0; i < 4; i++)
        trame[2 + i] = (i < n) ? data[i] : 0x00;   /* bourrage (4-n) x 0x00 */
    trame[6] = calcul_CRC(trame, 6);
    return 0;
}

/* Retourne 1 si la trame est correcte, 0 si une erreur est détectée */
int analyser_controle_Erreur(const uint8_t *trame) {
    if (trame[6] & 0x80) return 0;   /* le CRC fait 7 bits : le bit de poids fort doit rester à 0 */
    return verifier_CRC(trame, 6, trame[6]);
}

/* Extrait les champs : data reçoit 4 octets (les 0x00 de fin sont du bourrage) */
void extraire_Trame(const uint8_t *trame, uint8_t *src, uint8_t *dst, uint8_t *data) {
    *src = trame[0];
    *dst = trame[1];
    for (int i = 0; i < 4; i++) data[i] = trame[2 + i];
}