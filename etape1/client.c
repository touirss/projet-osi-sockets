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

    char msg[64], bits[64 * 8 + 1], rep[64];
    while (printf("Message (max 60 car., vide pour quitter) : "), fgets(msg, 61, stdin)) {
        msg[strcspn(msg, "\n")] = '\0';
        if (strlen(msg) == 0) break;

        codage_Physique((uint8_t *)msg, strlen(msg), bits);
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