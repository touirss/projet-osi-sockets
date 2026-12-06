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
    if (erreur) printf("Mode injection d'erreur activé\n");

    int sock = -1, saut_courant = -1;
    char ligne[32], msg[16], bits[TRAME_LEN * 8 + 1], rep[64];
    uint8_t trame[TRAME_LEN];

    while (1) {
        printf("Destination (1-9, vide pour quitter) : ");
        if (!fgets(ligne, sizeof(ligne), stdin) || ligne[0] == '\n') break;
        int dest = atoi(ligne);

        printf("Message (1 à 4 car.) : ");
        if (!fgets(msg, sizeof(msg), stdin)) break;
        msg[strcspn(msg, "\n")] = '\0';
        if (strlen(msg) == 0 || strlen(msg) > 4) { printf("Message invalide.\n"); continue; }

        /* Couche 3 : routage + construction de la trame (couche 2) */
        int saut;
        if (traitement_Routage_emission(ma_adr, dest, (uint8_t *)msg, strlen(msg),
                                        table, nt, trame, &saut) < 0) {
            printf("Envoi annulé.\n");
            continue;
        }
        printf("[Liaison] Trame : ");
        for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", trame[i]);
        printf("\n");

        /* Couche 1 : bits */
        codage_Physique(trame, TRAME_LEN, bits);
        printf("[Physique] Bits : %s\n", bits);
        if (erreur) injecter_erreur(bits);

        /* Connexion vers le saut suivant */
        if (sock < 0 || saut != saut_courant) {
            if (sock >= 0) close(sock);
            int port = port_de(saut);
            sock = (port < 0) ? -1 : connecter_a(port);
            if (sock < 0) { printf("Saut %d injoignable.\n", saut); continue; }
            saut_courant = saut;
        }

        send(sock, bits, strlen(bits), 0);
        send(sock, "\n", 1, 0);

        if (recv_ligne(sock, rep, sizeof(rep)) < 0) {
            printf("Connexion perdue.\n");
            close(sock);
            sock = -1;
            continue;
        }
        printf("Réponse : %s\n", rep);
    }

    if (sock >= 0) close(sock);
    return 0;
}