# CosmosEx Remote 1.12 (version d'essai)

> Cette version ajoute la haute résolution du TT (1280×960), qui doit encore être essayée sur un vrai TT avec son écran spécial.
> Pour un usage courant, la [version conseillée](https://github.com/Atarinside/CosmosEx-Remote/releases/latest) est la 1.10.

(c) 2026 - Atarinside.com. Sous licence GNU GPL v2 ou ultérieure.

*English version: [README.md](README.md)*

CosmosEx Remote est un serveur VNC pour les Atari ST, STE, Mega STE et TT équipés d'un CosmosEx. Il permet d'afficher
l'écran de l'Atari sur un PC, un Mac ou un téléphone relié au même réseau local, et de prendre la main avec la souris et le
clavier. N'importe quel client VNC convient.

<p align="center">
<img src="screenshots/tt.png" width="49%" alt="Bureau d'un Atari TT vu dans un client VNC">
<img src="screenshots/megaste.png" width="49%" alt="Bureau d'un Atari Mega STE vu dans un client VNC">
</p>
<p align="center"><i>Ce que l'on voit sur le PC : le bureau d'un vrai Atari TT, à gauche, et celui d'un vrai Mega STE, à droite.</i></p>

- **Un seul programme pour toutes les machines** : `CEREMOTE.PRG` détecte le modèle d'Atari au lancement et charge le moteur
  correspondant, 68030 pour le TT ou 68000 pour les ST, STE et Mega STE.
- **Programme résident** : le bureau, les programmes GEM et de nombreux programmes TOS en plein écran restent visibles et
  utilisables à distance.
- **Clavier complet**, accents compris.
- **Collage de texte** du PC vers l'Atari.
- **Redémarrage à distance** de l'Atari.
- **Mot de passe** facultatif.
- **Aucune installation sur le CosmosEx**. `CE_STING` n'est pas nécessaire.

## ⚠️ Réseau local uniquement

**Aucun mot de passe n'est défini à l'installation** : toute personne connectée à votre réseau peut voir l'écran de l'Atari et
en prendre le contrôle. Vous pouvez ajouter un mot de passe (voir plus bas), mais l'image et les touches circulent toujours
en clair. Ne rendez jamais l'Atari accessible depuis Internet en ouvrant les ports de votre box, même avec un mot de passe.

## Matériel nécessaire

- Un Atari ST, STF, Mega ST, STE, Mega STE ou TT030, sous TOS.
- Un CosmosEx branché sur le port **ACSI** et relié au réseau.
- Un client VNC sur l'autre appareil, par exemple TigerVNC ou RealVNC Viewer.

Le Falcon, les cartes accélératrices et les CosmosEx branchés en SCSI ne sont pas pris en charge.

### Versions du CosmosEx

- **Matériel testé** : deux CosmosEx v2 en mode ACSI, équipés d'un Raspberry Pi 3 B+ sous Raspbian 9. Leur logiciel a été
  compilé à partir des sources officielles d'août 2019, avec une correction de l'affichage des fichiers
  ([n° 213](https://github.com/atarijookie/ce-atari/pull/213)) qui ne concerne pas le réseau.
- **Logiciel conseillé** : la dernière version, celle d'août 2019. La partie réseau n'a pas changé depuis février 2017.
  Les versions antérieures n'ont pas été testées.

Pour connaître votre version, ouvrez la page web du CosmosEx, puis *Config* et *Update software*.

## Installation

1. Téléchargez `CEREMOTE.PRG` depuis la page [Releases](https://github.com/Atarinside/CosmosEx-Remote/releases).
2. Copiez `CEREMOTE.PRG` sur l'Atari.
3. Faites un essai en double-cliquant dessus. Le programme indique qu'il est installé et affiche l'adresse à taper dans le
   client VNC. Appuyez sur une touche pour revenir au bureau.
4. Pour le lancer à chaque démarrage, copiez-le dans le dossier `AUTO` du disque de démarrage, **après** les autres programmes.

Si l'Atari et le CosmosEx sont allumés en même temps, le CosmosEx n'est pas prêt tout de suite. Le programme l'attend 15 secondes
au maximum, puis le démarrage de l'Atari se poursuit normalement.

Les messages s'affichent en français sur un TOS français, et en anglais sur les autres.

Pour désinstaller le programme, retirez-le du dossier `AUTO` et redémarrez.

## Connexion

Dans le client VNC, tapez l'adresse affichée par le programme. Pour la revoir, relancez `CEREMOTE.PRG` sur l'Atari.
C'est l'adresse IP du CosmosEx, que l'on trouve aussi dans son outil de configuration.

    ADRESSE_IP

Trois ports sont disponibles : 5900 (par défaut), 5901 et 5902, mais une seule connexion est possible à la fois.
Si une connexion est déjà en cours ou si la fenêtre est figée, passez par un autre port : la nouvelle connexion remplace
l'ancienne.

    ADRESSE_IP:5901

## Mot de passe

Le mot de passe est facultatif. Pour en définir un :

1. Créez un fichier texte nommé `CEREMOTE.INF`, qui contient cette seule ligne :

       PASSWORD=monsecret

2. Placez ce fichier au bon endroit :
   - si `CEREMOTE.PRG` se lance au démarrage : dans le dossier `AUTO`, à côté du `.PRG` (`C:\AUTO\CEREMOTE.INF`) ;
   - si vous le lancez à la main : dans le même dossier que le `.PRG`.
3. Redémarrez l'Atari : le fichier n'est lu qu'au lancement du programme.

Pour supprimer le mot de passe, effacez ce fichier et redémarrez.

- Le mot de passe comporte 8 caractères au maximum, une limite du VNC standard. Les caractères suivants sont ignorés.
  Utilisez uniquement des lettres et des chiffres, sans accents.
- Après un mauvais mot de passe, la connexion est refusée au bout de 2 secondes.
- Si le fichier existe mais ne contient pas de ligne `PASSWORD=`, le programme ne s'installe pas. Ainsi, une faute de
  frappe ne risque pas de laisser l'Atari sans protection.
- Le mot de passe est écrit en clair dans ce fichier : n'y mettez pas celui de votre messagerie ou de votre banque.

Pour vérifier qu'un mot de passe est actif, consultez l'état du serveur, décrit plus bas.

## Coller du texte depuis le PC

1. Copiez le texte sur le PC, comme d'habitude.
2. Dans la fenêtre VNC, appuyez sur **Maj+Inser** ou sur **Ctrl+Alt+V**.

Le texte s'écrit alors tout seul sur l'Atari, comme s'il était tapé au clavier, à raison d'environ 25 caractères par seconde.
Il est limité à 4000 caractères. Pour arrêter la saisie, appuyez sur une touche.

La copie de l'Atari vers le PC n'est pas prévue. Pour échanger des fichiers, passez par le dossier partagé du CosmosEx.

## Touches absentes du clavier Atari

| Touche du PC | Équivalent sur l'Atari | Effet habituel dans un éditeur de texte |
|---|---|---|
| Fin | Maj+flèche droite | Aller à la fin de la ligne |
| Ctrl+Fin | Maj+Home | Aller à la fin du texte |
| Page précédente | Maj+flèche haut | Remonter d'une page |
| Page suivante | Maj+flèche bas | Descendre d'une page |

La touche Origine du PC correspond à la touche Home de l'Atari : elle renvoie en général au début du texte. Pour revenir au début
de la ligne, faites Maj+flèche gauche. Le résultat peut varier d'un programme à l'autre.

## Redémarrer l'Atari à distance

Dans le client VNC, cliquez sur l'icône ou l'option de menu **Ctrl+Alt+Suppr**. L'Atari redémarre immédiatement, sans demander
de confirmation, et la connexion est coupée. Reconnectez-vous une fois le démarrage terminé.

Cette commande permet aussi de sortir d'un programme bloqué, à condition que le serveur VNC réponde encore. Évitez-la pendant une
copie de fichiers : la copie serait interrompue et le fichier en cours pourrait être incomplet.

## Consulter l'état du serveur

Une fois le serveur installé, lancez `CEREMOTE.PRG` une seconde fois en double-cliquant dessus. Il ne se réinstalle pas : il
affiche l'état du serveur et l'adresse à taper dans le client VNC.

<p align="center"><img src="screenshots/status_fr.png" alt="Écran d'état de CosmosEx Remote"></p>

- **P** met le serveur en pause : la connexion est coupée et plus personne ne peut se connecter. Une nouvelle pression sur P le
  remet en marche. Cela se fait sur l'Atari lui-même, puisque l'accès à distance est coupé.
- **A** actualise l'écran, qui ne se rafraîchit pas automatiquement.
- Toute autre touche ferme cet écran, sans arrêter le serveur.

Si vous signalez un problème, joignez le fichier `CEREMOTE.LOG`, enregistré au même moment dans le dossier courant : il contient des
chiffres techniques utiles pour comprendre ce qui s'est passé. Ni votre adresse ni votre mot de passe n'y figurent.

## Vitesse

Ces mesures ont été faites sur de vraies machines, en Wi-Fi :

| | TT030 | Mega STE à 16 MHz |
|---|---|---|
| Affichage complet du bureau | 0,8 s | 0,6 s |
| Délai entre un mouvement de souris et l'image (médiane) | 47 ms | 68 ms |
| Processeur utilisé quand rien ne bouge | 6 % | 8 % |
| Processeur utilisé quand la souris bouge sans arrêt | 17 % | 20 % |

## Limites

| | TT030 | ST, STE et Mega STE |
|---|---|---|
| Taille de l'image | 640×480, ou 1280×960 en TT haute | 640×400 |
| Résolutions affichées | Toutes : ST basse, moyenne et haute, TT basse, moyenne et haute (\*) | Toutes : ST basse, moyenne et haute |
| Jeux et démos en plein écran | L'image reste affichée, sauf si le programme coupe toutes les interruptions ou déplace leur table | L'image se fige si le programme prend à la fois l'interruption d'écran et l'horloge à 200 Hz, ce qui est fréquent |
| Défilement horizontal fin | Non reproduit | Non reproduit sur STE et Mega STE : décalage de 15 points au maximum |
| Mémoire occupée | Environ 340 Ko | Environ 130 Ko |

(\*) La TT haute demande l'écran spécial d'Atari. Elle n'a été testée que sur émulateur : si vous avez cet écran, dites-nous ce que
ça donne dans l'onglet *Issues*.

Si l'image se fige, l'affichage reprend dès que l'on quitte le programme.

Sur toutes les machines :

- le son n'est pas transmis ;
- les changements de couleurs en cours d'image, comme les dégradés ou l'affichage de plus de 16 couleurs sur ST, ne sont
  pas reproduits ;
- dans un programme qui gère lui-même la souris, le pointeur de l'Atari et celui du PC peuvent être décalés. Ils restent
  alignés dans GEM ;
- le programme n'a été testé que sous TOS, pas sous MiNT ni MagiC.

### Pendant la lecture de musique par le CosmosEx

Si vous fermez le client VNC pendant qu'un morceau est en cours, par exemple avec
[CosmosEx Media Player](https://github.com/Atarinside/CosmosEx-Media-Player), le port utilisé reste occupé jusqu'à la fin du morceau.
Reconnectez-vous alors sur le port 5901, ou sur le port 5902 si nécessaire. Arrêter la musique libère tous les ports.

Le problème vient du CosmosEx, qui transmet ses connexions ouvertes au lecteur audio. Une correction a été proposée à son auteur
([n° 216](https://github.com/atarijookie/ce-atari/pull/216)).

## Tests effectués

- **Sur un vrai TT030 (TOS 3.06) et un vrai Mega STE** : bureau, souris, 164 touches du clavier, collage de texte, connexions
  et coupures répétées, programmes en plein écran et copies de fichiers pendant une session.
- **Avec RealVNC Viewer, sur ces deux machines** : affichage, souris, clavier, mot de passe et redémarrage par Ctrl+Alt+Suppr.
  Le collage de texte et la touche Fin ont été vérifiés sur le TT.
- **Sur émulateur** (Hatari avec EmuTOS et le véritable code réseau du CosmosEx) : ST avec 512 Ko de mémoire, STE, Mega STE et
  TT, dans toutes les résolutions. L'image reçue a été comparée point par point à l'original. Le mot de passe a aussi été
  testé avec TigerVNC, et le redémarrage avec un programme bloqué.
- **Pas encore testé sur de vraies machines** : ST, STF, Mega ST et STE, ainsi que la haute résolution du TT. Vos retours sont les bienvenus dans l'onglet *Issues*.

## Compilation

Sous Linux ou WSL, installez les paquets `gcc` et `gcc-m68k-linux-gnu` (noms Debian et Ubuntu), puis lancez :

    ./build.sh

Le programme obtenu est `build/CEREMOTE.PRG`. Avec gcc 13.3 et binutils 2.42, il est identique à celui du dossier `bin/`.
Pour comprendre ou modifier le programme, lisez [DEVELOPER.md](DEVELOPER.md) (en anglais) : fonctionnement, pièges, essais.

| Fichier | Rôle |
|---|---|
| `src/boot.S` | Reconnaissance de la machine et choix du moteur |
| `src/start.S`, `src/main.c` | Moteur du TT (68030) : installation et interruption |
| `src/start_st.S`, `src/main_st.c` | Moteur des ST, STE et Mega STE (68000) : installation et interruptions |
| `src/common.S`, `src/p2c.S` | Outils en assembleur communs aux deux moteurs |
| `src/slice.c` | Travail fait à chaque image de l'écran : chercher ce qui a changé, préparer l'envoi |
| `src/session.c` | Ports, connexions, envoi et réception |
| `src/net.c` | Dialogue avec le module réseau du CosmosEx, par le port ACSI |
| `src/protocol.c` | Messages du protocole VNC (RFB 3.3 à 3.8) |
| `src/auth.c` | Mot de passe |
| `src/video.c` | Lecture de l'écran, partie commune |
| `src/video_tt.c`, `src/video_st.c` | Résolutions, palette et recherche des changements, pour chaque moteur |
| `src/image.c` | Construction d'une image à envoyer |
| `src/colors.c`, `src/outbuf.c` | Format des couleurs, tampon d'envoi |
| `src/hextile.c` | Codage Hextile |
| `src/zrle_tt.c`, `src/zrle_st.c`, `src/conv_st.S` | Codage ZRLE sans compression, pour chaque moteur |
| `src/input.c` | Souris, clavier et collage de texte |
| `src/status.c` | Écran d'état et messages |
| `src/os.c` | Appels du système |
| `tools/elf2prg.c` | Conversion du fichier compilé en programme TOS |
| `tests/` | Programmes d'essai, décrits dans `DEVELOPER.md` |

## Remerciements

- [Jookie](https://github.com/atarijookie), créateur du CosmosEx et de son protocole réseau
  ([ce-atari](https://github.com/atarijookie/ce-atari)).
- Les auteurs de [Hatari](https://hatari.tuxfamily.org) et d'[EmuTOS](https://emutos.sourceforge.io), utilisés pour les tests.

VNC est une marque déposée de RealVNC Ltd. Ce projet n'est lié ni à RealVNC, ni à l'auteur du CosmosEx.
