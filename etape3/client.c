#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <arpa/inet.h>
#include "couches.h"

#define PORT 5000

int main(int argc, char *argv[]) {
    int erreur = (argc > 1 && strcmp(argv[1], "-e") == 0);
    srand(time(NULL));
    if (erreur) printf("Mode injection d'erreur activé\n");

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); exit(1); }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("connect"); exit(1); }
    printf("Connecté au serveur.\n");

    char msg[16], bits[TRAME_LEN * 8 + 1], rep[64];
    uint8_t trame[TRAME_LEN];

    while (printf("Message (max 4 car., vide pour quitter) : "), fgets(msg, sizeof(msg), stdin)) {
        msg[strcspn(msg, "\n")] = '\0';
        if (strlen(msg) == 0) break;
        if (strlen(msg) > 4) { printf("Trop long (4 car. max).\n"); continue; }

        /* Couche 2 : trame (source 1 -> destination 3) */
        if (realisation_Trame(1, 3, (uint8_t *)msg, strlen(msg), trame) < 0) {
            printf("Trame invalide.\n");
            continue;
        }
        printf("[Liaison] Trame : ");
        for (int i = 0; i < TRAME_LEN; i++) printf("%02X ", trame[i]);
        printf("\n");

        /* Couche 1 : bits */
        codage_Physique(trame, TRAME_LEN, bits);
        printf("[Physique] Bits : %s\n", bits);
        if (erreur) injecter_erreur(bits);

        send(sock, bits, strlen(bits), 0);
        send(sock, "\n", 1, 0);

        int n = recv(sock, rep, sizeof(rep) - 1, 0);
        if (n <= 0) break;
        rep[n] = '\0';
        printf("Réponse : %s\n", rep);
    }

    close(sock);
    return 0;
}