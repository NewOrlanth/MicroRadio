# MicroRadio — Idées d'amélioration

Liste des améliorations restant à faire. Une idée réalisée passe dans [FEATURES.md](FEATURES.md).

## Fonctions

- [ ] **Touches multimédia et panneau média de Windows (SMTC)** : Lecture/Pause au clavier, titre en cours affiché dans le panneau média de Windows. Le plus visible, mais demande un peu de WinRT. Vérifier d'abord que Windows n'en garde aucune trace (règle : rien dans le système).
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

## Écartées

- **Réglage du volume dans l'application** : pas voulu. Le son est joué à 80 %, ensuite on utilise le mélangeur de Windows.
- **Lancer au démarrage de Windows** depuis le menu : il faudrait écrire dans le registre (clé `Run`) ou créer un raccourci dans le dossier Démarrage, contraire à la règle « aucune trace dans le système ». Le LISEZMOI explique comment créer soi-même le raccourci.
