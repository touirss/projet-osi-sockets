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
    uint8_t octets[80];
    while (recv_ligne(cli, bits, sizeof(bits)) >= 0) {
        printf("[Physique] Bits reçus : %s\n", bits);
        int n = decodage_Physique(bits, octets);
        octets[n] = '\0';
        printf("Message décodé : %s\n", (char *)octets);
        send(cli, "OK", 2, 0);
    }

    close(cli);
    close(srv);
    return 0;
}