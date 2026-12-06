#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include "couches.h"
#include <unistd.h>
#include <arpa/inet.h>
#include <strings.h>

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
/* ===== Étape 6 : couches hautes (5, 6, 7) ===== */

static void afficher_hex(const uint8_t *d, int n) {
    for (int i = 0; i < n; i++) printf("%02X ", d[i]);
    printf("\n");
}

/* Prépare l'émetteur : table de routage + état des connexions */
int emetteur_init(Emetteur *e, int ma_adr, const char *fichier_routage, int erreur) {
    e->ma_adr = ma_adr;
    e->erreur = erreur;
    e->sock = -1;
    e->saut_courant = -1;
    e->nt = charger_routage(fichier_routage, e->table);
    return (e->nt < 0) ? -1 : 0;
}

/* Couche 4 côté émetteur : segmente le message, envoie chaque segment dans une trame,
   attend l'ACK, retransmet si NAK (3 essais).
   Retourne ENV_OK, ENV_ECHEC ou ENV_NOROUTE */
int couche4_envoyer(Emetteur *e, int dest, const uint8_t *msg, int n) {
    int nb = couche4_nb_segments(n);
    char bits[TRAME_LEN * 8 + 1], rep[64];
    uint8_t trame[TRAME_LEN], seg[1 + SEG_DATA];

    printf("[Transport] Message de %d octets -> %d segment(s)\n", n, nb);
    for (int k = 0; k < nb; k++) {
        int taille = couche4_construire(msg, n, k, seg);
        printf("[Transport] Segment %d/%d : en-tête 0x%02X, %d octet(s) de données\n",
               k + 1, nb, seg[0], taille - 1);

        int acquitte = 0;
        for (int essai = 1; essai <= 3 && !acquitte; essai++) {
            if (essai > 1) printf("[Transport] Retransmission du segment %d (essai %d)\n", k + 1, essai);

            /* Couche 3 : routage + trame (couche 2) */
            int saut;
            int r = traitement_Routage_emission(e->ma_adr, dest, seg, taille,
                                                e->table, e->nt, trame, &saut);
            if (r == -2) return ENV_NOROUTE;
            if (r < 0) return ENV_ECHEC;
            printf("[Liaison] Trame : ");
            afficher_hex(trame, TRAME_LEN);

            /* Couche 1 : bits */
            codage_Physique(trame, TRAME_LEN, bits);
            printf("[Physique] Bits : %s\n", bits);
            if (e->erreur && essai == 1) injecter_erreur(bits);

            /* Connexion vers le saut suivant */
            if (e->sock < 0 || saut != e->saut_courant) {
                if (e->sock >= 0) close(e->sock);
                int port = port_de(saut);
                e->sock = (port < 0) ? -1 : connecter_a(port);
                if (e->sock < 0) { printf("Saut %d injoignable.\n", saut); return ENV_ECHEC; }
                e->saut_courant = saut;
            }

            send(e->sock, bits, strlen(bits), 0);
            send(e->sock, "\n", 1, 0);

            if (recv_ligne(e->sock, rep, sizeof(rep)) < 0) {
                printf("Connexion perdue, nouvelle tentative.\n");
                close(e->sock);
                e->sock = -1;
                continue;
            }
            printf("Réponse : %s\n", rep);

            if (strcmp(rep, "ACK") == 0) acquitte = 1;
            else if (strcmp(rep, "NOROUTE") == 0) return ENV_NOROUTE;
            else if (strcmp(rep, "NAK") != 0) return ENV_ECHEC;   /* INJOIGNABLE... */
        }
        if (!acquitte) return ENV_ECHEC;
    }
    return ENV_OK;
}

/* ----- Couche 7 : annuaire (nom -> adresse), -1 si le nom est inconnu ----- */
int annuaire(const char *nom) {
    static const struct { const char *nom; int adr; } table[] = {
        { "SERVEUR",   3 },   /* hôte B */
        { "TERMINAL5", 5 },   /* route absente chez le routeur */
        { "TERMINAL7", 7 }    /* route absente chez l'hôte A */
    };
    for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++)
        if (strcasecmp(nom, table[i].nom) == 0) return table[i].adr;
    return -1;
}

/* ----- Couche 6 : présentation (chiffrement XOR) -----
   Le XOR est symétrique : la même fonction code et décode. */
#define CLE_XOR 0x5A
void presentation(const uint8_t *in, int n, uint8_t *out) {
    for (int i = 0; i < n; i++) out[i] = in[i] ^ CLE_XOR;
}

/* ----- Couche 5 : session (côté émetteur) -----
   Ouverture (SPDU 'C' + nom d'utilisateur), échange (SPDU 'D' + données codées),
   fermeture (SPDU 'F'). etape : 0 rien, 1 session ouverte, 2 message acquitté,
   3 session fermée. Retourne ENV_OK ou un code d'erreur. */
int gestion_Session(Emetteur *e, int dest, const char *user, const uint8_t *msg, int n, int *etape) {
    uint8_t spdu[MAX_MSG + 1], codees[MAX_MSG];
    int r, len = strlen(user);
    if (len > USER_MAX) len = USER_MAX;
    *etape = 0;

    /* 1. Ouverture */
    spdu[0] = SPDU_CONNECT;
    memcpy(spdu + 1, user, len);
    printf("[Session] Ouverture de la session (utilisateur \"%.*s\")\n", len, user);
    r = couche4_envoyer(e, dest, spdu, 1 + len);
    if (r != ENV_OK) return r;
    *etape = 1;
    printf("[Session] Session ouverte\n");

    /* 2. Échange : présentation (codage), puis SPDU de données */
    presentation(msg, n, codees);
    printf("[Présentation] Message codé : ");
    afficher_hex(codees, n);
    spdu[0] = SPDU_DATA;
    memcpy(spdu + 1, codees, n);
    r = couche4_envoyer(e, dest, spdu, 1 + n);
    if (r != ENV_OK) return r;
    *etape = 2;
    printf("[Session] Message acquitté\n");

    /* 3. Fermeture */
    spdu[0] = SPDU_FIN;
    r = couche4_envoyer(e, dest, spdu, 1);
    if (r != ENV_OK) return r;
    *etape = 3;
    printf("[Session] Session fermée\n");
    return ENV_OK;
}

/* ----- Couches 5, 6, 7 côté récepteur : traite une SPDU complète ----- */
void session_recevoir(Session *s, const uint8_t *spdu, int n, int src) {
    if (n < 1) return;
    switch (spdu[0]) {
    case SPDU_CONNECT: {
        int len = n - 1;
        if (len > USER_MAX) len = USER_MAX;
        memcpy(s->user, spdu + 1, len);
        s->user[len] = '\0';
        s->ouverte = 1;
        printf("[Session] Session ouverte par \"%s\" (hôte %d)\n", s->user, src);
        break;
    }
    case SPDU_DATA: {
        if (!s->ouverte) {
            printf("[Session] Données reçues sans session ouverte : ignorées\n");
            break;
        }
        uint8_t clair[MAX_MSG];
        int len = n - 1;
        printf("[Session] Données reçues (codées) : ");
        afficher_hex(spdu + 1, len);
        presentation(spdu + 1, len, clair);
        printf("[Application] Message de \"%s\" : \"%.*s\"\n", s->user, len, (char *)clair);
        break;
    }
    case SPDU_FIN:
        printf("[Session] Fermeture de la session de \"%s\"\n", s->user);
        s->ouverte = 0;
        break;
    default:
        printf("[Session] SPDU inconnue : 0x%02X\n", spdu[0]);
    }
}