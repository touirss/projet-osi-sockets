# Projet : architecture OSI par sockets (C)

Projet du module **Réseaux Informatiques**, réalisé par TOU IRSS Douae.

Une maquette du modèle OSI en langage C : chaque couche est une fonction, et un message traverse les sept couches à l'aide de sockets TCP (encapsulation, bits, CRC, routage, segmentation, session, page web).

## Structure

Chaque dossier est autonome : il contient tout le code de l'étape et reprend la précédente en ajoutant une couche.

| Dossier | Contenu |
|---|---|
| `etape1/` | Client/serveur TCP, couche physique (bits), injection d'erreur |
| `etape2/` | CRC, G(x) = x^7 + x + 1 |
| `etape3/` | Trame de 7 octets |
| `etape4/` | Routage et routeur |
| `etape5/` | Segmentation, acquittement, retransmission |
| `etape6/` | Page web (HTTP, port 8080), annuaire, présentation, session |

## Prérequis

Linux ou WSL (Ubuntu) avec `gcc` : `sudo apt install build-essential`

## Compilation et lancement (étape 6, version complète)

```bash
cd etape6
gcc -Wall -o serveur serveur.c couches.c
gcc -Wall -o routeur routeur.c couches.c
gcc -Wall -o client client.c couches.c
```

Lancer chaque programme dans un terminal, dans cet ordre :

```bash
./serveur 3                    # hôte B (adresse 3)
./routeur 2 routage_R.txt      # routeur (adresse 2)
./client 1 routage_A.txt       # hôte A (adresse 1) + serveur HTTP
```

Puis ouvrir **http://localhost:8080/** dans le navigateur et remplir le formulaire.

## Options

- `./client 1 routage_A.txt -e` : injecte une erreur sur un bit de chaque trame (le CRC la détecte et le segment est retransmis).
- Noms connus dans l'annuaire : `SERVEUR` (adresse 3), `TERMINAL5` (route absente chez le routeur), `TERMINAL7` (route absente chez l'hôte A).

Les étapes 1 à 5 se compilent de la même façon, avec les fichiers de leur dossier.

## Format de la trame (7 octets)

| Adresse source | Adresse destination | Données (4 octets, avec bourrage) | CRC |
|---|---|---|---|
| 1 octet | 1 octet | 4 octets | 1 octet |
