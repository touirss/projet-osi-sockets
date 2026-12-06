#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>

#define PORT 5000

int main(void) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) { perror("socket"); exit(1); }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(PORT);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (connect(sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("connect"); exit(1); }
    printf("Connecté au serveur.\n");

    char msg[1024], rep[1024];
    while (printf("Message (vide pour quitter) : "), fgets(msg, sizeof(msg), stdin)) {
        msg[strcspn(msg, "\n")] = '\0';
        if (strlen(msg) == 0) break;
        send(sock, msg, strlen(msg), 0);
        int n = recv(sock, rep, sizeof(rep) - 1, 0);
        if (n <= 0) break;
        rep[n] = '\0';
        printf("Réponse : %s\n", rep);
    }

    close(sock);
    return 0;
}