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