# MicroRadio

Lecteur de webradio minimaliste pour Windows, qui vit dans la zone de notification
(à côté de l'horloge). Un clic pour écouter, un clic pour arrêter.

- Un seul fichier `MicroRadio.exe` d'environ 1,5 Mo, sans installation ni dépendance.
- Portable : aucune trace dans le registre ni ailleurs dans le système, tout reste dans son dossier.
- Formats : MP3, AAC, Ogg (Vorbis, Opus, FLAC), HLS (`.m3u8`), listes `.pls` / `.m3u`.
- Titre en cours dans l'infobulle, historique des 10 dernières chansons, recherche YouTube d'un clic.
- Vidéos YouTube en son seul (avec `yt-dlp.exe`, téléchargeable depuis le menu).
- Reconnexion automatique après une coupure réseau ou une mise en veille, suit le changement de sortie audio (casque branché…).

*English version: [README.md](README.md).*

## Installation

1. Placez `MicroRadio.exe` dans un dossier **où vous pouvez écrire** (par exemple
   `C:\Users\<vous>\Applications\MicroRadio`, ou une clé USB), pas dans
   `C:\Program Files` : MicroRadio enregistre **tout** à côté de l'exe (voir
   « Aucune trace dans le système »).
2. Lancez-le. Au premier lancement, `MicroRadio.ini` est créé avec trois radios FIP et
   la lecture démarre.

Windows 10 ou 11 (64 bits) est nécessaire. Une seule instance tourne à la fois.

Pour le lancer à l'ouverture de session : placez un raccourci vers l'exe dans le dossier
ouvert par `Win+R` → `shell:startup` (ce raccourci, que vous créez vous-même, est alors
hors du dossier de MicroRadio).

## Utilisation

| Action | Effet |
|---|---|
| **Clic gauche** sur l'icône | Marche / arrêt (icône orange : lecture, grise : arrêt) |
| **Survol** | Nom de la radio, état (connexion, reconnexion et l'erreur) et titre en cours |
| **Clic droit** | Menu (voir ci-dessous) |

Le menu du clic droit contient :

- **le titre en cours**, en gras : ouvre une recherche YouTube de ce titre dans le navigateur ;
- **Derniers titres** : les 10 dernières chansons, avec leur heure de passage (l'heure seule
  pour aujourd'hui, sinon `jj/mm hh:mm`) ; un clic lance aussi une recherche YouTube ;
- **Vidéos YouTube** : voir plus bas ;
- **la liste des radios**, s'il y en a plusieurs ; la radio choisie est retenue pour le prochain lancement ;
- **Afficher les vidéos YouTube** : masque ou affiche le sous-menu des vidéos ;
- **Quitter**.

Le son est joué à 80 % de son niveau, sans toucher au volume de Windows. Pour régler le
volume, utilisez le mélangeur de Windows ; MicroRadio ne lui demande pas de mémoriser ce
réglage, qui revient donc à 100 % au lancement suivant.

Si une radio ne démarre pas du tout, l'infobulle l'indique (« Lecture impossible »,
avec l'erreur). Après une coupure, MicroRadio se reconnecte seul (après 2 s, puis 5 s,
puis toutes les 10 s), et tout de suite au réveil de la mise en veille.

MicroRadio n'affiche jamais de notification Windows (bulle) : les messages ponctuels
(INI créé, yt-dlp installé, erreur d'enregistrement) apparaissent pendant une minute dans
l'infobulle de l'icône.

## Configuration : `MicroRadio.ini`

Le fichier est à côté de l'exe. Modifiez-le avec un éditeur de texte, puis relancez
MicroRadio. Il est accepté en UTF-8, UTF-16 ou Windows-1252.

Une section par radio, **10 au maximum**, dans l'ordre du menu. Le nom de la section
est libre, sauf `[Video1]`, `[Video2]`… réservés aux vidéos YouTube, et `[MicroRadio]`,
où MicroRadio retient la dernière radio choisie, l'affichage du sous-menu des vidéos et
les 10 derniers titres. Ces sections sont réécrites par MicroRadio, toujours à la fin du
fichier ; le reste du fichier n'est jamais modifié.

```ini
[Radio1]
Name=FIP
Url=https://icecast.radiofrance.fr/fip-hifi.aac
MetadataUrl=https://api.radiofrance.fr/livemeta/live/7/transistor_musical_player
MetadataField=now.secondLine

[SomaFM]
Name=SomaFM Groove Salad
Url=https://ice6.somafm.com/groovesalad-256-mp3
```

| Clé | Rôle |
|---|---|
| `Url` | **Obligatoire.** Adresse du flux (MP3, AAC, Ogg, HLS) ou d'une liste `.pls` / `.m3u`. Un lien YouTube marche aussi (ex. `https://www.youtube.com/@LofiGirl/live`). |
| `Name` | Nom affiché. Vide : le nom envoyé par la radio, sinon le nom du serveur. |
| `MetadataUrl` | Optionnel. API JSON qui donne le titre en cours, pour les radios qui ne l'envoient pas dans le flux. |
| `MetadataField` | Chemin du titre dans la réponse JSON (voir ci-dessous). |

Une ligne qui commence par `;` ou `#` est un commentaire.

### Titre en cours

Sans `MetadataUrl`, le titre est lu dans le flux lui-même (métadonnées ICY des serveurs
Icecast/Shoutcast, commentaires Ogg, ID3 du HLS).

Certaines radios n'y mettent rien d'utile (un slogan, un code interne). On indique alors
une API JSON et le chemin du titre dans sa réponse :

- les noms de champs sont séparés par des points : `now.secondLine` ;
- un nombre désigne un élément de tableau, à partir de 0 : `0.playlist.0.song.title` ;
- plusieurs chemins séparés par `|` sont joints par « - » : `song.artist|song.title`
  donne « Artiste - Titre ».

L'API est interrogée toutes les 15 s, ou au rythme indiqué par son champ `delayToRefresh`
s'il existe (API Radio France). Le fichier `MicroRadio.ini` créé au premier lancement
l'utilise pour ses trois stations FIP, et donne en commentaire les flux et numéros d'API des
autres stations FIP.

## Historique des titres

Seules les **chansons** entrent dans l'historique, pas les slogans, jingles, émissions ou
publicités. Un titre est retenu s'il a la forme « Artiste - Titre » (ou avec `•`, `–`, `—`)
et que la recherche iTunes connaît ce titre de cet artiste. Si iTunes ne répond pas, tout
titre avec un artiste est accepté. Pour une vidéo YouTube, le titre de la vidéo est gardé
tel quel.

Les titres refusés restent affichés dans l'infobulle et en tête du menu.

## Vidéos YouTube

MicroRadio lit le son des vidéos YouTube (vidéo normale ou direct) grâce à
[yt-dlp](https://github.com/yt-dlp/yt-dlp), à placer à côté de l'exe sous le nom
`yt-dlp.exe`.

- **Sans yt-dlp**, le sous-menu « Vidéos YouTube » propose de le télécharger d'un clic :
  la dernière version officielle est prise sur GitHub, et gardée seulement si son
  empreinte SHA-256 est celle publiée avec la version.
- **Copiez un lien YouTube** dans le presse-papiers : il apparaît en tête du sous-menu,
  avec le titre de la vidéo. Un clic lance l'écoute.
- Les **5 dernières vidéos** écoutées restent dans le sous-menu. Elles sont enregistrées
  dans les sections `[Video1]`…`[Video5]` de l'INI, sans toucher au reste du fichier.
- Une vidéo normale s'arrête à la fin (« terminée » dans l'infobulle) ; un direct se
  reconnecte comme une radio.

YouTube change souvent : si les vidéos ne se lisent plus, supprimez `yt-dlp.exe` et
retéléchargez-le depuis le menu.

## Aucune trace dans le système

MicroRadio n'écrit **rien** dans le registre ni ailleurs dans le système : tout reste
dans son dossier.

| Fichier, à côté de l'exe | Contenu |
|---|---|
| `MicroRadio.ini` | Les radios, les 5 dernières vidéos et, dans la section `[MicroRadio]`, la dernière radio choisie, l'affichage du sous-menu des vidéos et les 10 derniers titres |
| `yt-dlp.exe` | Si vous l'avez installé |
| `MicroRadio.tmp\` | Pendant qu'une vidéo démarre seulement : dossier de travail de yt-dlp, supprimé ensuite |

Pour y arriver :

- le volume de Windows n'est jamais modifié, et Windows n'enregistre pas le volume de
  MicroRadio dans le mélangeur ;
- les téléchargements (yt-dlp, titres) ne passent pas par le cache Internet de Windows ;
- yt-dlp est lancé sans cache (`--no-cache-dir`), sans lire de fichier de configuration
  (`--ignore-config`), avec son dossier temporaire à côté de l'exe ; s'il est interrompu,
  il est arrêté avec ses processus enfants, puis son dossier est supprimé ;
- aucune notification (bulle) : Windows inscrirait l'appli dans le registre
  (`NotifyIconGeneratedAumid`) et copierait son icône dans `%TEMP%`.

Ce que Windows enregistre de lui-même, comme pour tout programme, et que MicroRadio ne
peut pas empêcher :

- l'**Explorateur** retient chaque icône apparue dans la zone de notification (registre,
  `HKCU\Control Panel\NotifyIconSettings`), pour les paramètres de la barre des tâches ;
- les traces d'exécution habituelles d'un exe (Prefetch, assistant de compatibilité,
  statistiques de lancement de l'Explorateur, nom de l'appli dans `MuiCache`…) ;
- les caches partagés de Windows lors des connexions HTTPS (vérification des certificats).

Connexions réseau faites par MicroRadio, en plus du flux écouté :

- **`MetadataUrl`** de la radio, si elle est renseignée ;
- **iTunes (Apple)** : chaque titre « Artiste - Titre » est envoyé à la recherche iTunes,
  pour savoir si c'est une chanson ;
- **YouTube (oEmbed)** : quand un lien YouTube est copié (et que yt-dlp est présent),
  pour afficher le titre de la vidéo ;
- **GitHub** : seulement quand vous demandez le téléchargement de yt-dlp ;
- **yt-dlp** contacte YouTube pour chaque vidéo écoutée.

## Désinstallation

Quittez MicroRadio et supprimez son dossier : c'est tout.

Les versions précédentes gardaient leurs réglages dans le registre. Pour les effacer :

```bat
reg delete HKCU\Software\MicroRadio /f
```

## Compilation

MicroRadio se compile avec [MSYS2](https://www.msys2.org/) (environnement **UCRT64**) et
une version minimale de FFmpeg, liée en statique.

1. Installez MSYS2 dans `C:\msys64`, puis, dans le terminal **MSYS2 UCRT64** :

   ```sh
   pacman -S --needed make diffutils curl tar xz \
       mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-pkgconf
   ```

2. Compilez FFmpeg (une seule fois, quelques minutes) :

   ```sh
   ./build/build_ffmpeg.sh
   ```

   Le script télécharge les sources de FFmpeg 9.0.2 depuis ffmpeg.org, vérifie leur
   empreinte SHA-256, les extrait dans `third_party/ffmpeg-src`, puis installe la
   bibliothèque dans `third_party/ffmpeg`. Le dossier `third_party/` n'est pas versionné.

3. Compilez MicroRadio :

   ```sh
   ./build/build.sh
   ```

   ou, depuis Windows, double-cliquez sur `build\build.bat`. Le résultat est
   `dist/MicroRadio.exe`.

4. Lancez les tests unitaires (JSON, liens YouTube, listes `.pls` / `.m3u`, INI) :

   ```sh
   ./build/build_tests.sh
   ```

### Organisation du code

| Fichier | Rôle |
|---|---|
| `src/main.cpp` | Fenêtre cachée, icône, menus, historique |
| `src/player.cpp` | Lecture dans un thread (FFmpeg → WASAPI), reconnexion, titre |
| `src/audio_out.cpp` | Sortie audio WASAPI, tampon de 2 s, suivi de la sortie par défaut |
| `src/config.cpp` | Lecture et écriture de `MicroRadio.ini` (radios, vidéos, état) |
| `src/youtube.cpp` | Liens YouTube, yt-dlp, titre oEmbed, téléchargement de yt-dlp |
| `src/song_check.cpp` | Tri des chansons via la recherche iTunes |
| `src/json_path.cpp` | Lecture d'une valeur JSON par son chemin |
| `src/playlist.cpp` | Téléchargement de texte, listes `.pls` / `.m3u` |
| `src/tray.cpp` | Icône de la zone de notification et son infobulle |
| `src/util.h` | Conversions de texte UTF-8 / UTF-16 |
| `src/no_exceptions.cpp` | Remplace la gestion des exceptions de libstdc++ (exe plus petit) |
| `tools/unit_test.cpp` | Tests unitaires |
| `tools/player_test.cpp`, `tools/probe.c` | Tests manuels d'un flux en console |
| `tools/make_icons.py` | Génère les icônes `src/icons/*.ico` |

Les fonctions réalisées sont listées dans [FEATURES.md](FEATURES.md), les idées à venir
dans [TODO.md](TODO.md).

## Composants tiers

- [FFmpeg](https://ffmpeg.org/) 9.0.2, sous licence LGPL 2.1 ou ultérieure, compilé sans
  composant GPL et lié en statique. Ses sources et la façon de le recompiler sont données
  ci-dessus (`build/build_ffmpeg.sh`).
- [yt-dlp](https://github.com/yt-dlp/yt-dlp), non fourni : téléchargé à la demande, sous
  licence Unlicense.

## Licence

MicroRadio est distribué sous licence MIT : voir [LICENSE](LICENSE).
