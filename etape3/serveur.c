#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include "couches.h"

#define PORT 5000

int main(void) {
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    if (srv < 0) { perror("socket"); exit(1); }

    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT);

    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); exit(1); }
    if (listen(srv, 5) < 0) { perror("listen"); exit(1); }
    printf("Serveur en attente sur le port %d...\n", PORT);

    int cli = accept(srv, NULL, NULL);
    if (cli < 0) { perror("accept"); exit(1); }
    printf("Client connecté.\n");

    char bits[600];
    uint8_t trame[80], data[4], src, dst;

    while (recv_ligne(cli, bits, sizeof(bits)) >= 0) {
        printf("[Physique] Bits reçus : %s\n", bits);

        if (strlen(bits) != TRAME_LEN * 8) {
            printf("[Physique] Longueur invalide, trame rejetée.\n");
            send(cli, "NAK", 3, 0);
            continue;
        }

        decodage_Physique(bits, trame);
        printf("[Liaison] Trame : ");
        for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", trame[i]);
        printf("\n");

        if (!analyser_controle_Erreur(trame)) {
            printf("[Liaison] ERREUR détectée par le CRC : trame rejetée.\n");
            send(cli, "NAK", 3, 0);
            continue;
        }

        extraire_Trame(trame, &src, &dst, data);
        char txt[5];
        memcpy(txt, data, 4);
        txt[4] = '\0';
        printf("[Liaison] CRC correct. src=%d dst=%d données=\"%s\"\n", src, dst, txt);
        send(cli, "ACK", 3, 0);
    }

    close(cli);
    close(srv);
    return 0;
}