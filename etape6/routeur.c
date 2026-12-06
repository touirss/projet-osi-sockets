#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include "couches.h"

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printf("Usage : %s <mon_adresse> <fichier_routage>\n", argv[0]);
        return 1;
    }
    int ma_adr = atoi(argv[1]);
    int port = port_de(ma_adr);
    if (port < 0) { printf("Adresse inconnue.\n"); return 1; }
    signal(SIGPIPE, SIG_IGN);

    Route table[MAX_ROUTES];
    int nt = charger_routage(argv[2], table);
    if (nt < 0) return 1;

    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); exit(1); }
    if (listen(srv, 5) < 0) { perror("listen"); exit(1); }
    printf("Routeur %d en attente sur le port %d...\n", ma_adr, port);

    int sortie[10];
    for (int i = 0; i < 10; i++) sortie[i] = -1;

    char bits[600], rep[64];
    uint8_t trame[80];

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) { perror("accept"); continue; }
        printf("Client connecté.\n");

        while (recv_ligne(cli, bits, sizeof(bits)) >= 0) {
            printf("\n[Physique] Bits reçus : %s\n", bits);
            if (strlen(bits) != TRAME_LEN * 8) {
                printf("[Physique] Longueur invalide, trame rejetée.\n");
                send(cli, "NAK\n", 4, 0);
                continue;
            }
            decodage_Physique(bits, trame);
            printf("[Liaison] Trame : ");
            for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", trame[i]);
            printf("\n");

            if (!analyser_controle_Erreur(trame)) {
                printf("[Liaison] ERREUR détectée par le CRC : trame rejetée.\n");
                send(cli, "NAK\n", 4, 0);
                continue;
            }

            int saut;
            int r = traitement_Routage_reception(ma_adr, table, nt, trame, &saut);
            if (r == NOROUTE) { send(cli, "NOROUTE\n", 8, 0); continue; }
            if (r == LOCAL)   { send(cli, "ACK\n", 4, 0); continue; }

            /* RELAI vers le saut suivant */
            int port_s = port_de(saut);
            if (saut < 1 || saut > 9 || port_s < 0) { send(cli, "NOROUTE\n", 8, 0); continue; }
            if (sortie[saut] < 0) sortie[saut] = connecter_a(port_s);
            if (sortie[saut] < 0) {
                printf("[Physique] Saut %d injoignable.\n", saut);
                send(cli, "INJOIGNABLE\n", 12, 0);
                continue;
            }

            codage_Physique(trame, TRAME_LEN, bits);
            printf("[Physique] Relais des bits vers le saut %d\n", saut);
            send(sortie[saut], bits, strlen(bits), 0);
            send(sortie[saut], "\n", 1, 0);

            if (recv_ligne(sortie[saut], rep, sizeof(rep)) < 0) {
                close(sortie[saut]);
                sortie[saut] = -1;
                send(cli, "NAK\n", 4, 0);
                continue;
            }
            printf("[Routeur] Réponse du saut %d : %s\n", saut, rep);
            send(cli, rep, strlen(rep), 0);
            send(cli, "\n", 1, 0);
        }
        close(cli);
        printf("Client déconnecté.\n");
    }
}