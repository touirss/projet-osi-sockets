#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "couches.h"
#include <unistd.h>
#include <arpa/inet.h>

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
/* ===== Couche 3 : routage ===== */

int charger_routage(const char *fichier, Route *table) {
    FILE *f = fopen(fichier, "r");
    if (!f) { perror(fichier); return -1; }
    int n = 0, d, s;
    while (n < MAX_ROUTES && fscanf(f, "%d %d", &d, &s) == 2) {
        table[n].dest = d;
        table[n].saut = s;
        n++;
    }
    fclose(f);
    printf("[Réseau] Table de routage chargée (%d routes)\n", n);
    for (int i = 0; i < n; i++)
        printf("         destination %d -> saut suivant %d\n", table[i].dest, table[i].saut);
    return n;
}

int saut_suivant(const Route *t, int n, int dest) {
    for (int i = 0; i < n; i++)
        if (t[i].dest == dest) return t[i].saut;
    return -1;
}

/* Adresse -> port TCP de la station (tout tourne sur 127.0.0.1) */
int port_de(int adresse) {
    if (adresse == 3) return 5000;   /* hôte B */
    if (adresse == 2) return 6000;   /* routeur */
    return -1;
}

int connecter_a(int port) {
    int s = socket(AF_INET, SOCK_STREAM, 0);
    if (s < 0) return -1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    if (connect(s, (struct sockaddr *)&a, sizeof(a)) < 0) { close(s); return -1; }
    return s;
}

/* Émission : choisit le saut suivant puis construit la trame.
   Retourne 0 si OK, -1 paramètres invalides, -2 aucune route */
int traitement_Routage_emission(uint8_t src, uint8_t dst, const uint8_t *data, int n,
                                const Route *t, int nt, uint8_t *trame, int *saut) {
    *saut = saut_suivant(t, nt, dst);
    if (*saut < 0) {
        printf("[Réseau] ERREUR : aucune route vers %d\n", dst);
        return -2;
    }
    if (realisation_Trame(src, dst, data, n, trame) < 0) return -1;
    printf("[Réseau] Destination %d : saut suivant = %d\n", dst, *saut);
    return 0;
}

/* Réception : LOCAL (pour moi), RELAI (saut renseigné) ou NOROUTE (trame détruite) */
int traitement_Routage_reception(uint8_t ma_adr, const Route *t, int nt,
                                 const uint8_t *trame, int *saut) {
    uint8_t dst = trame[1];
    if (dst == ma_adr) {
        printf("[Réseau] Trame pour moi (adresse %d) : remontée à la couche 4\n", ma_adr);
        return LOCAL;
    }
    *saut = saut_suivant(t, nt, dst);
    if (*saut < 0) {
        printf("[Réseau] ERREUR : aucune route vers %d, trame détruite\n", dst);
        return NOROUTE;
    }
    printf("[Réseau] Trame pour %d : relais vers le saut suivant %d\n", dst, *saut);
    return RELAI;
}
/* ===== Couche 4 : segmentation ===== */

int couche4_nb_segments(int n) {
    return (n + SEG_DATA - 1) / SEG_DATA;
}

/* Construit le segment k : en-tête + données. Retourne la taille du segment (1 à 3 octets) */
int couche4_construire(const uint8_t *msg, int n, int k, uint8_t *seg) {
    int nb = couche4_nb_segments(n);
    int reste = n - k * SEG_DATA;
    int len = (reste > SEG_DATA) ? SEG_DATA : reste;
    int dernier = (k == nb - 1);
    seg[0] = (uint8_t)((dernier << 7) | (len << 5) | (k & 0x1F));
    for (int i = 0; i < len; i++) seg[1 + i] = msg[k * SEG_DATA + i];
    return 1 + len;
}

/* Réception d'un segment : -1 rejeté, 0 accepté (message incomplet), 1 message complet */
int couche4_recevoir(Reassemblage *r, const uint8_t *seg) {
    int dernier = (seg[0] >> 7) & 1;
    int len = (seg[0] >> 5) & 3;
    int seq = seg[0] & 0x1F;

    if (len > SEG_DATA) { printf("[Transport] En-tête invalide, segment rejeté\n"); return -1; }
    if (seq == 0) { r->len = 0; r->attendu = 0; }   /* début d'un nouveau message */
    if (seq != r->attendu) {
        printf("[Transport] Segment %d reçu, %d attendu : rejeté\n", seq, r->attendu);
        return -1;
    }
    if (r->len + len > MAX_MSG) return -1;

    memcpy(r->buf + r->len, seg + 1, len);
    r->len += len;
    r->buf[r->len] = '\0';
    r->attendu++;
    printf("[Transport] Segment %d accepté (%d octet(s) de données)%s\n",
           seq, len, dernier ? ", dernier segment" : "");
    return dernier ? 1 : 0;
}