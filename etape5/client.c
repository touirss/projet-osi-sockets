#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <arpa/inet.h>
#include "couches.h"

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printf("Usage : %s <mon_adresse> <fichier_routage> [-e]\n", argv[0]);
        return 1;
    }
    int ma_adr = atoi(argv[1]);
    int erreur = (argc > 3 && strcmp(argv[3], "-e") == 0);
    srand(time(NULL));
    signal(SIGPIPE, SIG_IGN);

    Route table[MAX_ROUTES];
    int nt = charger_routage(argv[2], table);
    if (nt < 0) return 1;
    if (erreur) printf("Mode injection d'erreur activé (1re transmission de chaque segment)\n");

    int sock = -1, saut_courant = -1;
    char ligne[32], msg[128], bits[TRAME_LEN * 8 + 1], rep[64];
    uint8_t trame[TRAME_LEN], seg[1 + SEG_DATA];

    while (1) {
        printf("\nDestination (1-9, vide pour quitter) : ");
        if (!fgets(ligne, sizeof(ligne), stdin) || ligne[0] == '\n') break;
        int dest = atoi(ligne);

        printf("Message (1 à %d car.) : ", MAX_MSG);
        if (!fgets(msg, sizeof(msg), stdin)) break;
        msg[strcspn(msg, "\n")] = '\0';
        int n = strlen(msg);
        if (n == 0 || n > MAX_MSG) { printf("Message invalide.\n"); continue; }

        int nb = couche4_nb_segments(n);
        printf("[Transport] Message de %d octets -> %d segment(s)\n", n, nb);

        int ok = 1;
        for (int k = 0; k < nb && ok; k++) {
            int taille = couche4_construire((uint8_t *)msg, n, k, seg);
            printf("[Transport] Segment %d/%d : en-tête 0x%02X, %d octet(s) de données\n",
                   k + 1, nb, seg[0], taille - 1);

            int acquitte = 0;
            for (int essai = 1; essai <= 3 && !acquitte && ok; essai++) {
                if (essai > 1) printf("[Transport] Retransmission du segment %d (essai %d)\n", k + 1, essai);

                /* Couche 3 : routage + trame (couche 2) */
                int saut;
                if (traitement_Routage_emission(ma_adr, dest, seg, taille,
                                                table, nt, trame, &saut) < 0) {
                    ok = 0;
                    break;
                }
                printf("[Liaison] Trame : ");
                for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", trame[i]);
                printf("\n");

                /* Couche 1 : bits */
                codage_Physique(trame, TRAME_LEN, bits);
                printf("[Physique] Bits : %s\n", bits);
                if (erreur && essai == 1) injecter_erreur(bits);

                /* Connexion vers le saut suivant */
                if (sock < 0 || saut != saut_courant) {
                    if (sock >= 0) close(sock);
                    int port = port_de(saut);
                    sock = (port < 0) ? -1 : connecter_a(port);
                    if (sock < 0) { printf("Saut %d injoignable.\n", saut); ok = 0; break; }
                    saut_courant = saut;
                }

                send(sock, bits, strlen(bits), 0);
                send(sock, "\n", 1, 0);

                if (recv_ligne(sock, rep, sizeof(rep)) < 0) {
                    printf("Connexion perdue.\n");
                    close(sock);
                    sock = -1;
                    ok = 0;
                    break;
                }
                printf("Réponse : %s\n", rep);

                if (strcmp(rep, "ACK") == 0) acquitte = 1;
                else if (strcmp(rep, "NAK") != 0) ok = 0;   /* NOROUTE, INJOIGNABLE... */
            }
            if (!acquitte) ok = 0;
        }
        printf(ok ? "[Transport] Message entièrement acquitté.\n"
                  : "[Transport] Échec de l'envoi.\n");
    }

    if (sock >= 0) close(sock);
    return 0;
}