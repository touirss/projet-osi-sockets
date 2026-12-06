/* Étape 6 : hôte A avec mini-serveur HTTP (port 8080) + pile OSI complète */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>
#include <signal.h>
#include <arpa/inet.h>
#include "couches.h"
#include <sys/time.h>

#define PORT_HTTP 8080

/* ---------- utilitaires HTTP ---------- */

static int val_hex(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Décode une valeur d'URL : '+' = espace, %XX = octet */
static void url_decode(const char *src, int len, char *dst, int max) {
    int j = 0;
    for (int i = 0; i < len && j < max - 1; i++) {
        if (src[i] == '+') {
            dst[j++] = ' ';
        } else if (src[i] == '%' && i + 2 < len && val_hex(src[i + 1]) >= 0 && val_hex(src[i + 2]) >= 0) {
            dst[j++] = (char)(val_hex(src[i + 1]) * 16 + val_hex(src[i + 2]));
            i += 2;
        } else {
            dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

/* Extrait la valeur du paramètre "nom" de la requête (dest=...&user=...&msg=...) */
static void get_param(const char *query, const char *nom, char *out, int max) {
    size_t ln = strlen(nom);
    const char *p = query;
    out[0] = '\0';
    while (p && *p) {
        if (strncmp(p, nom, ln) == 0 && p[ln] == '=') {
            const char *v = p + ln + 1;
            url_decode(v, strcspn(v, "&"), out, max);
            return;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
}

/* Protège le texte saisi par l'utilisateur avant de l'afficher dans une page HTML */
static void html_escape(const char *src, char *dst, int max) {
    int j = 0;
    for (int i = 0; src[i] && j < max - 7; i++) {
        switch (src[i]) {
        case '&': j += snprintf(dst + j, max - j, "&amp;");  break;
        case '<': j += snprintf(dst + j, max - j, "&lt;");   break;
        case '>': j += snprintf(dst + j, max - j, "&gt;");   break;
        case '"': j += snprintf(dst + j, max - j, "&quot;"); break;
        default:  dst[j++] = src[i];
        }
    }
    dst[j] = '\0';
}

static void envoyer_tout(int s, const char *buf, size_t len) {
    while (len > 0) {
        ssize_t n = send(s, buf, len, 0);
        if (n <= 0) return;
        buf += n;
        len -= n;
    }
}

static void repondre(int cli, const char *statut, const char *type, const char *corps, size_t len) {
    char entete[256];
    int n = snprintf(entete, sizeof(entete),
        "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
        statut, type, len);
    envoyer_tout(cli, entete, n);
    envoyer_tout(cli, corps, len);
}

/* Style de la page de résultat (même carte que connexion.html) */
static const char CSS_PAGE[] =
    ":root{--bg:#e8eef7;--card:#fff;--ink:#14213d;--muted:#5b6b86;--line:#c3d0e4;"
    "--accent:#2150d8;--accent-hover:#173fb0;--on-accent:#fff;"
    "--ok:#1f7a4d;--ko:#c0392b;--on-state:#fff}"
    "@media(prefers-color-scheme:dark){:root{--bg:#0e1626;--card:#16213a;--ink:#e8eef9;"
    "--muted:#9aa9c4;--line:#2c3b5c;--accent:#6c93ff;--accent-hover:#8aa9ff;--on-accent:#0b1220;"
    "--ok:#3fb27f;--ko:#ff7a70;--on-state:#0b1220}}"
    "*{box-sizing:border-box}"
    "body{margin:0;min-height:100vh;display:grid;place-items:center;padding:24px 16px;"
    "background:var(--bg);color:var(--ink);"
    "font-family:'Segoe UI',system-ui,-apple-system,Roboto,'Helvetica Neue',Arial,sans-serif;line-height:1.5}"
    ".carte{width:100%;max-width:480px;background:var(--card);border:1px solid var(--line);"
    "border-radius:16px;box-shadow:0 10px 30px rgba(20,33,61,.12);overflow:hidden}"
    ".entete{padding:22px 28px}"
    ".ok .entete{background:var(--ok);color:var(--on-state)}"
    ".ko .entete{background:var(--ko);color:var(--on-state)}"
    ".entete h1{margin:0;font-size:1.5rem;font-weight:700;letter-spacing:-.01em}"
    ".corps{padding:12px 28px 28px}"
    "ul{margin:0;padding:0;list-style:none}"
    "li{display:flex;gap:12px;align-items:flex-start;padding:12px 0;border-top:1px solid var(--line)}"
    "li:first-child{border-top:none}"
    ".ic{flex:none;width:24px;height:24px;border-radius:50%;display:grid;place-items:center;"
    "font-size:.8rem;font-weight:700;color:var(--on-state)}"
    "li.ok .ic{background:var(--ok)}li.ko .ic{background:var(--ko)}"
    ".btn{display:block;margin-top:20px;padding:13px;text-align:center;font-weight:600;font-size:1.05rem;"
    "color:var(--on-accent);background:var(--accent);border-radius:10px;text-decoration:none;"
    "transition:background .15s}"
    ".btn:hover{background:var(--accent-hover)}"
    ".btn:focus-visible{outline:3px solid var(--accent);outline-offset:2px}";

/* Ajoute une ligne "réussi / échoué" à la liste du résultat */
static void ligne(char *buf, int max, int ok, const char *texte) {
    int l = strlen(buf);
    snprintf(buf + l, max - l, "<li class=\"%s\"><span class=\"ic\">%s</span><span>%s</span></li>",
             ok ? "ok" : "ko", ok ? "&#10004;" : "&#10008;", texte);
}

static void page_reponse(int cli, const char *statut, int succes, const char *titre, const char *lignes) {
    char corps[8192];
    int n = snprintf(corps, sizeof(corps),
        "<!DOCTYPE html><html lang=\"fr\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
        "<title>Résultat - Projet OSI</title><style>%s</style></head><body>"
        "<main class=\"carte %s\"><header class=\"entete\"><h1>%s</h1></header>"
        "<div class=\"corps\"><ul>%s</ul><a class=\"btn\" href=\"/\">Retour au formulaire</a></div>"
        "</main></body></html>",
        CSS_PAGE, succes ? "ok" : "ko", titre, lignes);
    if (n >= (int)sizeof(corps)) n = sizeof(corps) - 1;
    repondre(cli, statut, "text/html", corps, n);
}

/* ---------- traitement de GET /connexion?dest=...&user=...&msg=... ---------- */

static void traiter_connexion(int cli, Emetteur *e, const char *query) {
    char dest[64], user[64], msg[256];
    char dest_h[200], user_h[200], msg_h[800], lignes[2048] = "", tmp[1100];

    get_param(query, "dest", dest, sizeof(dest));
    get_param(query, "user", user, sizeof(user));
    get_param(query, "msg", msg, sizeof(msg));
    html_escape(dest, dest_h, sizeof(dest_h));
    html_escape(user, user_h, sizeof(user_h));
    html_escape(msg, msg_h, sizeof(msg_h));

    printf("\n[Application] Requête reçue : dest=\"%s\" user=\"%s\" msg=\"%s\"\n", dest, user, msg);

    if (!dest[0] || !user[0] || !msg[0]) {
        ligne(lignes, sizeof(lignes), 0, "Formulaire incomplet : destinataire, utilisateur et message sont obligatoires.");
        page_reponse(cli, "400 Bad Request", 0, "Erreur : formulaire incomplet", lignes);
        return;
    }

    int n = strlen(msg);
    if (strlen(user) > USER_MAX || n > MAX_MSG - 1) {
        snprintf(tmp, sizeof(tmp), "Utilisateur limité à %d caractères et message limité à %d octets (un accent compte pour 2).",
                 USER_MAX, MAX_MSG - 1);
        ligne(lignes, sizeof(lignes), 0, tmp);
        page_reponse(cli, "400 Bad Request", 0, "Erreur : données trop longues", lignes);
        return;
    }

    /* Couche 7 : annuaire (résolution nom -> adresse) */
    int adr = annuaire(dest);
    if (adr < 0) {
        printf("[Application] annuaire(\"%s\") : nom inconnu\n", dest);
        snprintf(tmp, sizeof(tmp), "Annuaire : le nom \"%s\" est inconnu.", dest_h);
        ligne(lignes, sizeof(lignes), 0, tmp);
        page_reponse(cli, "200 OK", 0, "Erreur : nom inconnu", lignes);
        return;
    }
    printf("[Application] annuaire(\"%s\") = %d\n", dest, adr);

    /* Couches 5 à 1 : session, présentation, transport, réseau, liaison, physique */
    int etape;
    int r = gestion_Session(e, adr, user, (uint8_t *)msg, n, &etape);

    snprintf(tmp, sizeof(tmp), "Annuaire : %s &rarr; adresse %d", dest_h, adr);
    ligne(lignes, sizeof(lignes), 1, tmp);
    snprintf(tmp, sizeof(tmp), "Message de %s : %s", user_h, msg_h);
    ligne(lignes, sizeof(lignes), 1, tmp);
    ligne(lignes, sizeof(lignes), etape >= 1, etape >= 1 ? "Session ouverte" : "Session non ouverte");
    ligne(lignes, sizeof(lignes), etape >= 2, etape >= 2 ? "Message acquitté par le destinataire" : "Message non acquitté");
    ligne(lignes, sizeof(lignes), etape >= 3, etape >= 3 ? "Session fermée" : "Session non fermée");

    if (r == ENV_OK) {
        page_reponse(cli, "200 OK", 1, "Message acquitté", lignes);
    } else if (r == ENV_NOROUTE) {
        snprintf(tmp, sizeof(tmp), "Absence de route vers l'adresse %d.", adr);
        ligne(lignes, sizeof(lignes), 0, tmp);
        page_reponse(cli, "200 OK", 0, "Erreur : absence de route", lignes);
    } else {
        ligne(lignes, sizeof(lignes), 0, "Échec de la transmission (segment non acquitté après 3 essais).");
        page_reponse(cli, "200 OK", 0, "Erreur : échec de la transmission", lignes);
    }
}

/* GET / : renvoie le fichier connexion.html */
static void servir_formulaire(int cli) {
    FILE *f = fopen("connexion.html", "rb");
    if (!f) {
        const char *err = "<h1>connexion.html introuvable</h1>";
        repondre(cli, "500 Internal Server Error", "text/html", err, strlen(err));
        return;
    }
    fseek(f, 0, SEEK_END);
    long taille = ftell(f);
    rewind(f);
    char *buf = malloc(taille + 1);
    if (!buf) { fclose(f); return; }
    size_t lu = fread(buf, 1, taille, f);
    fclose(f);
    repondre(cli, "200 OK", "text/html", buf, lu);
    free(buf);
}

int main(int argc, char *argv[]) {
    if (argc < 3) {
        printf("Usage : %s <mon_adresse> <fichier_routage> [-e]\n", argv[0]);
        return 1;
    }
    int erreur = (argc > 3 && strcmp(argv[3], "-e") == 0);
    srand(time(NULL));
    signal(SIGPIPE, SIG_IGN);

    Emetteur e;
    if (emetteur_init(&e, atoi(argv[1]), argv[2], erreur) < 0) return 1;
    if (erreur) printf("Mode injection d'erreur activé (1re transmission de chaque segment)\n");

    /* Mini-serveur HTTP : socket TCP, port 8080 */
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int opt = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(PORT_HTTP);
    if (bind(srv, (struct sockaddr *)&addr, sizeof(addr)) < 0) { perror("bind"); exit(1); }
    if (listen(srv, 5) < 0) { perror("listen"); exit(1); }
    printf("Serveur HTTP en attente : ouvre http://localhost:%d/ dans le navigateur\n", PORT_HTTP);

    while (1) {
        int cli = accept(srv, NULL, NULL);
        if (cli < 0) { perror("accept"); continue; }
        /* Chrome ouvre des connexions à l'avance qui n'envoient rien : on n'attend pas plus de 0,5 s */
        struct timeval delai = { 0, 500000 };
        setsockopt(cli, SOL_SOCKET, SO_RCVTIMEO, &delai, sizeof(delai));

        char req[4096];
        int len = 0;
        while (len < (int)sizeof(req) - 1) {
            int n = recv(cli, req + len, sizeof(req) - 1 - len, 0);
            if (n <= 0) break;
            len += n;
            req[len] = '\0';
            if (strstr(req, "\r\n\r\n")) break;
        }
        if (len == 0) { close(cli); continue; }
        req[len] = '\0';

        char methode[8], chemin[1024];
        if (sscanf(req, "%7s %1023s", methode, chemin) != 2) { close(cli); continue; }

        if (strcmp(methode, "GET") != 0) {
            repondre(cli, "405 Method Not Allowed", "text/plain", "GET uniquement", 14);
        } else if (strcmp(chemin, "/") == 0 || strcmp(chemin, "/connexion.html") == 0) {
            printf("\n[HTTP] GET %s : envoi de connexion.html\n", chemin);
            servir_formulaire(cli);
        } else if (strncmp(chemin, "/connexion?", 11) == 0) {
            printf("\n[HTTP] GET %s\n", chemin);
            traiter_connexion(cli, &e, chemin + 11);
        } else {
            repondre(cli, "404 Not Found", "text/plain", "Page introuvable", 16);
        }
        close(cli);
    }
}