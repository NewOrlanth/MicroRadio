# MicroRadio — Fonctions réalisées

Les idées encore à faire sont dans [TODO.md](TODO.md).

## En cours (après la 1.0)

- **Aucune trace dans le système** : plus rien dans le registre. La dernière radio, l'affichage des vidéos et l'historique sont dans la section `[MicroRadio]` de `MicroRadio.ini`, réécrite à la fin du fichier sans toucher au reste. Le son est joué à 80 % sans toucher au volume de Windows, et Windows n'enregistre pas le volume de l'appli (`AUDCLNT_STREAMFLAGS_NOPERSIST`). yt-dlp est téléchargé par FFmpeg (pas de cache Internet de Windows), lancé avec `--no-cache-dir --ignore-config` et son dossier temporaire à côté de l'exe, supprimé ensuite ; s'il est interrompu, il est tué avec ses processus enfants (job Windows). Plus de bulles de notification (Windows inscrivait l'appli dans le registre et copiait son icône dans `%TEMP%`) : les messages ponctuels passent une minute dans l'infobulle, et une radio qui ne démarre pas y est signalée « Lecture impossible ». Seule reste la trace que l'Explorateur garde de toute icône de la zone de notification, et celles que Windows garde de tout exe lancé.
- Historique des titres conservé entre deux lancements (section `[MicroRadio]` de l'INI). Dans le menu, l'heure seule pour un titre du jour, sinon la date et l'heure (ex. `30/10 18:00`).
- `MetadataField` accepte plusieurs chemins séparés par `|`, joints par « - » (ex. `song.artist|song.title`).
- Seules les chansons vont dans l'historique, quelle que soit la radio, sans réglage : pas les slogans, émissions, jingles, pubs ni sketchs. Il faut « Artiste - Titre », et que la recherche iTunes connaisse ce titre de cet artiste. Si iTunes ne répond pas, tout titre avec un artiste est accepté. Le titre reste affiché dans l'infobulle et le menu.
- **Vidéos YouTube** (son seulement, direct en continu ou vidéo normale), grâce à `yt-dlp.exe` posé à côté de l'exe :
  - sous-menu « Vidéos YouTube » entre « Derniers titres » et les radios : la vidéo dont le lien est dans le presse-papiers (titre affiché, trouvé dès la copie via oEmbed), puis les 5 dernières vidéos écoutées ;
  - une vidéo écoutée est ajoutée en tête des sections `[Video1]`…`[Video5]` de l'INI (5 au maximum, le reste du fichier est gardé tel quel) ;
  - une vidéo normale s'arrête à la fin (infobulle « terminée ») ; un direct se reconnecte comme une radio ;
  - le titre de la vidéo va tel quel dans l'historique ;
  - case à cocher « Afficher les vidéos YouTube » dans le menu (mémorisée) ;
  - sans yt-dlp, le sous-menu propose de le télécharger (dernière version officielle, GitHub) d'un clic ;
  - un lien YouTube marche aussi comme `Url=` d'une radio (ex. `https://www.youtube.com/@LofiGirl/live`).
- Corrections : plus de plantage en copiant un lien `youtu.be` sans vidéo ; la fin d'une vidéo n'est plus coupée (les 2 s du tampon sont jouées) ; une radio nommée `[VideoGames]` n'est plus prise pour une vidéo ; les commentaires placés parmi les vidéos de l'INI sont gardés ; historique rangé par heure, même si iTunes répond dans le désordre, et un titre n'est plus redaté après une reconnexion.
- yt-dlp.exe téléchargé n'est gardé que si son empreinte SHA-256 est celle publiée avec la version (`SHA2-256SUMS`). Lancé, il n'hérite que de son propre tube de sortie.
- L'infobulle n'indique la lecture qu'une fois le son audible (tampon plein), plus pendant le pré-chargement. Une radio que l'on ne peut plus convertir est reconnectée au lieu de rester muette.
- L'INI garde son encodage quand on y ajoute une vidéo (UTF-16 ou UTF-8 avec BOM) ; un INI en Windows-1252 passe en UTF-8.
- Tests unitaires (`JsonGet`, liens YouTube, sommes de yt-dlp, listes .pls / .m3u, lecture et écriture de l'INI, dont la section `[MicroRadio]`) : `./build/build_tests.sh`.
- Documentation : [LISEZMOI.md](LISEZMOI.md) (français) et [README.md](README.md) (anglais) : installation, utilisation, INI, YouTube, données et confidentialité, compilation.
- `build_ffmpeg.sh` télécharge les sources de FFmpeg 9.0.2 (ffmpeg.org, empreinte SHA-256 vérifiée) si `third_party/ffmpeg-src` n'existe pas.
- INI rempli avec 6 radios testées : FIP, SomaFM Groove Salad, SomaFM Lush, RFM, Rire et Chansons, Chante France (titres via l'API du site pour FIP, RFM et Rire et Chansons).

## Version 1.0 (31/10/2026)

### Lecture
- Lecteur de webradio dans la zone de notification : FFmpeg (réseau + décodage) vers WASAPI.
- Formats : MP3, AAC, Ogg (Vorbis, Opus, FLAC), HLS (.m3u8), listes .pls / .m3u.
- Reconnexion automatique en cas de coupure (après 2 s, puis 5 s, puis toutes les 10 s).
- Reconnexion immédiate au réveil de la mise en veille.
- Suit le changement de sortie audio par défaut (casque branché, choix dans Windows).
- Tampon audio de 2 s contre les irrégularités du réseau.
- Volume à 80 % au lancement, puis celui du mélangeur de Windows (conservé lors des reconnexions et des changements de radio).

### Interface
- Clic gauche : marche / arrêt (deux icônes, allumée / éteinte).
- Infobulle : nom de la radio, état (connexion, reconnexion avec l'erreur) et titre en cours.
- Clic droit :
  - titre en cours, en gras : lance une recherche YouTube ;
  - sous-menu « Derniers titres » : les 10 derniers, avec l'heure de passage, clic = recherche YouTube ;
  - choix de la radio s'il y en a plusieurs.
- Bulle d'avertissement si une radio ne démarre pas du tout.
- Changer de radio ou arrêter ne bloque jamais l'icône.
- Une seule instance à la fois ; l'icône revient si l'Explorateur redémarre.

### Configuration
- `MicroRadio.ini` à côté de l'exe, créé avec des radios FIP s'il n'existe pas.
- Jusqu'à 10 radios : `Name`, `Url`, `MetadataUrl`, `MetadataField`.
- Titre lu dans le flux (ICY, Ogg, ID3) ou dans une API JSON (ex. API Radio France pour FIP).
- La dernière radio écoutée reprend au lancement (enregistrée dans `HKCU\Software\MicroRadio`).
- INI accepté en UTF-8, UTF-16 ou Windows-1252.

### Projet
- Dépôt git, version taguée `v1.0`.
- Exe autonome et statique (~1,5 Mo), compilé avec MSYS2 UCRT64 et un FFmpeg minimal.
