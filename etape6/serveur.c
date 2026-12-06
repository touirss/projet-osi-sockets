#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <arpa/inet.h>
#include "couches.h"

int main(int argc, char *argv[]) {
    if (argc < 2) { printf("Usage : %s <mon_adresse>\n", argv[0]); return 1; }
    int ma_adr = atoi(argv[1]);
    int port = port_de(ma_adr);
    if (port < 0) { printf("Adresse inconnue.\n"); return 1; }
    signal(SIGPIPE, SIG_IGN);

    Route table[MAX_ROUTES];
    int nt = 0;   /* hôte final : pas de relais */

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
    printf("Hôte %d en attente sur le port %d...\n", ma_adr, port);

    char bits[600];
    uint8_t trame[80], data[4], src, dst;
    Reassemblage r;
    Session sess;

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) { perror("accept"); continue; }
        printf("Client connecté.\n");
        memset(&r, 0, sizeof(r));
        memset(&sess, 0, sizeof(sess));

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
            if (traitement_Routage_reception(ma_adr, table, nt, trame, &saut) != LOCAL) {
                send(cli, "NOROUTE\n", 8, 0);
                continue;
            }

            extraire_Trame(trame, &src, &dst, data);
            int res = couche4_recevoir(&r, data);
            if (res < 0) { send(cli, "NAK\n", 4, 0); continue; }
            if (res == 1) session_recevoir(&sess, r.buf, r.len, src);
            send(cli, "ACK\n", 4, 0);
        }
        close(cli);
        printf("Client déconnecté.\n");
    }
}