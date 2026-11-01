# MicroRadio — Idées d'amélioration

Liste des améliorations restant à faire. Une idée réalisée passe dans [FEATURES.md](FEATURES.md).

## Fonctions

- [ ] **Touches multimédia et panneau média de Windows (SMTC)** : Lecture/Pause au clavier, titre en cours affiché dans le panneau média de Windows. Le plus visible, mais demande un peu de WinRT.
- [ ] **Lancer au démarrage de Windows** : option à cocher dans le menu (clé `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`).
- [ ] **« Modifier les radios… »** dans le menu : ouvrir `MicroRadio.ini`, puis le recharger sans redémarrer l'application.
- [ ] **Copier le titre** dans le presse-papiers, en plus de la recherche YouTube (titre en cours et historique).
- [ ] **Minuterie de mise en veille** : arrêt automatique dans 30, 60 ou 90 min.
- [ ] **Mise à jour automatique de yt-dlp** (`yt-dlp -U`, par exemple une fois par semaine ou après un échec) : YouTube change souvent et casse les anciennes versions.
- [ ] **Reprise d'une vidéo coupée** : après une vraie coupure réseau (pas une micro-coupure), une vidéo normale repart du début. Reprendre à la position atteinte.

## Détails

- [ ] **Chansons absentes d'iTunes** : un morceau très rare, inconnu d'iTunes, n'entre pas dans l'historique. Piste : une seconde base (MusicBrainz, Deezer) en repli.
- [ ] **Désactiver la vérification iTunes** : option dans l'INI pour ceux qui ne veulent pas envoyer les titres écoutés à Apple.
- [ ] **Publicité sur RFM et Rire et Chansons** : leurs serveurs de flux peuvent insérer de la pub (serveurs dynamiques, pas d'alternative sans pub trouvée). Chante France et SomaFM passent par des serveurs Icecast simples.

- [ ] **Icônes et DPI** : le manifeste déclare PerMonitorV2, mais les icônes sont chargées une seule fois avec `GetSystemMetrics(SM_CXSMICON)`. Floues sur un second écran avec une autre mise à l'échelle. Utiliser `LoadIconWithScaleDown` avec `GetSystemMetricsForDpi`, et les recharger sur `WM_DPICHANGED`.
- [ ] **Plus de 10 radios** : passer à un sous-menu au-delà d'un certain nombre, au lieu de la limite `kMaxStations`.
- [ ] **Titre FIP en avance sur le son** : le titre de l'API peut changer quelques secondes avant le morceau entendu. Le décaler de la latence du flux.
- [ ] **Trou d'environ 2 s au changement de sortie audio** : conséquence du tampon de 2 s, qu'il faut remplir à nouveau. Piste : démarrer la nouvelle sortie dès qu'une partie du tampon est remplie.

## Projet

- [ ] **Tests unitaires de `ResolvePlaylist`** : il faudrait séparer l'analyse du texte (.pls / .m3u) du téléchargement.
- [ ] **Vérifier yt-dlp.exe téléchargé** avec le fichier `SHA2-256SUMS` publié à côté, au lieu du seul en-tête « MZ ».
- [ ] **README** : installation, configuration de l'INI, compilation (MSYS2, FFmpeg 9.0.2).
- [ ] **Récupération de FFmpeg** : `third_party/` n'est pas versionné. Ajouter le téléchargement des sources dans `build_ffmpeg.sh`.

## Écartées

- **Réglage du volume dans l'application** : pas voulu. Le volume est mis à 80 % au lancement, ensuite on utilise le mélangeur de Windows.
