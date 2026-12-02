# PULSE — Guide de l'utilisateur

*English: [USER_GUIDE.md](USER_GUIDE.md).*

PULSE est un lecteur de musique fait de **modules** empilés dans une seule fenêtre : le lecteur en haut, puis l'égaliseur, la liste de lecture, la bibliothèque
et quelques extras que vous affichez à la demande. Il fonctionne hors ligne ; rien n'est envoyé nulle part tant que vous n'activez pas la recherche en ligne
(voir [Vie privée](#vie-privée)).

- [Installer](#installer) · [Premier lancement](#premier-lancement) · [Écouter de la musique](#écouter-de-la-musique) · [Les modules](#les-modules)
- [La bibliothèque](#la-bibliothèque) · [Les skins](#les-skins) · [Votre bureau](#votre-bureau) · [Clavier](#clavier) · [Accessibilité](#accessibilité)
- [Où sont vos données](#où-sont-vos-données) · [Dépannage](#dépannage)

## Installer

| Système | Paquet | Remarques |
|---|---|---|
| Windows 11 | `Pulse-<version>-windows-x64-setup.exe` | S'installe pour vous seul, sans droits d'administrateur. **L'installeur n'est pas signé** : SmartScreen peut avertir, choisissez *Informations complémentaires* puis *Exécuter quand même*. Relancez-le par-dessus une ancienne version pour mettre à jour (réglages et bibliothèque conservés). |
| Windows 11 | `Pulse-windows-x64-portable-<id>.zip` | À dézipper n'importe où (une clé USB convient). Tout ce que PULSE enregistre va dans un dossier `data` à côté de `pulse.exe`. Supprimez le fichier `pulse.portable` pour utiliser votre profil Windows à la place. |
| Fedora | `pulse-player-<version>.rpm` | `sudo dnf install ./pulse-player-*.rpm` |
| Tout Linux | Flatpak `org.pulseplayer.Pulse` | `flatpak run org.pulseplayer.Pulse`. Votre dossier Musique lui est visible ; pour un autre dossier, ajoutez-le par le sélecteur de dossier de PULSE. |

Pour désinstaller : *Applications installées* (Windows) ou `sudo dnf remove pulse-player` / `flatpak uninstall org.pulseplayer.Pulse`.
Vos réglages et votre bibliothèque sont **conservés** volontairement ; les dossiers sont listés dans [Où sont vos données](#où-sont-vos-données).

## Premier lancement

PULSE s'ouvre avec le lecteur seul. Déposez des fichiers ou un dossier de musique dessus, ou utilisez **Fichier ▸ Ouvrir des fichiers…** (`Ctrl+O`) /
**Ouvrir un dossier…** (`Ctrl+Maj+F`). La langue suit celle du système ; changez-la dans **Options ▸ Langue**.

## Écouter de la musique

- **Lecture, pause, arrêt, précédent, suivant** avec les boutons ou `X`, `C`, `V`, `Z`, `B`. Les flèches reculent ou avancent de 5 secondes (`←` `→`) et règlent le volume (`↑` `↓`) ; `M` coupe le son.
- **Se déplacer** dans le morceau en cliquant ou en faisant glisser le curseur de position. Le curseur de balance est à côté du volume.
- **Lecture aléatoire** (`S`) et **répétition** (`R` : désactivée, toute la liste, une piste). Les pistes d'un album s'enchaînent **sans coupure**.
- Le compteur affiche le temps écoulé ; **Ctrl+T** (ou *Options ▸ Afficher le temps restant*) passe au temps restant.
- **Formats :** MP3, MP2, FLAC, Ogg Vorbis, Opus, Speex, WAV, AIFF, AAC / M4A / M4B, ALAC, AC3, WMA, APE, WavPack, Musepack, TTA, audio Matroska, CAF, AU, DSF et DFF.
  **Listes de lecture :** M3U, M3U8, PLS.
- **Sortie audio :** *Options ▸ Sortie audio* choisit le périphérique, même pendant la lecture.
- **Visualisation :** *Affichage ▸ Visualisation* montre le spectre, un oscilloscope ou rien. *Options ▸ Spectre* règle le nombre de barres, la taille de la FFT et le lissage.

## Les modules

Affichez ou masquez chacun par le menu **Affichage** ou avec `Alt` + une lettre. Le bouton **⌃** du bandeau d'un module **l'enroule** (et le déroule) ; faites glisser le bandeau
pour changer l'ordre de la pile (ou allez au bandeau avec Tab puis `Alt+↑` / `Alt+↓`).

| Module | Raccourci | Ce qu'il fait |
|---|---|---|
| Égaliseur | `Alt+G` | 10 bandes et un préampli, des préréglages (Rock, Jazz, Classique, Bass boost…), les vôtres, un préampli *Auto* qui évite la saturation |
| Liste de lecture | `Alt+E` | La file. Double-clic sur une piste pour la lire ; *Ajouter* (fichiers ou dossier), *Retirer* (`Suppr`), *Liste* pour trier, inverser, mélanger ou **enregistrer** la liste |
| Bibliothèque | `Alt+L` | Vos dossiers de musique, avec recherche (voir plus bas) |
| Pochette | `Alt+A` | La pochette de la piste en cours |
| Paroles | `Alt+Y` | Paroles lues dans les tags du fichier ou dans un fichier `.lrc` / `.txt` de même nom à côté ; les paroles synchronisées suivent la musique |
| Grande horloge | `Alt+B` | Une grande horloge du temps écoulé ou restant |
| Forme d'onde | `Alt+W` | La forme du morceau ; un clic y saute à l'endroit voulu |

**Mini-lecteur** (`Ctrl+Maj+M`) : une petite barre avec le transport, le volume et la position. **Affichage ▸ Fenêtres séparées** (Windows et X11 seulement, pas Wayland)
transforme les modules en fenêtres libres qui s'aimantent entre elles et aux bords de l'écran. PULSE retient ce qui est affiché, l'ordre et les tailles.

## La bibliothèque

Ouvrez le module **Bibliothèque**, appuyez sur **Ajouter un dossier…** et choisissez où est votre musique. PULSE lit les tags en arrière-plan ; vous pouvez continuer à écouter.

- La **recherche** est instantanée et ignore majuscules et accents : tapez un morceau de titre, d'artiste ou d'album.
- **Sources** à gauche : toute la musique, par artiste, par album, et des **vues intelligentes** — ajouts récents, plus écoutées, dernière écoute, jamais écoutées, historique.
- **Lire** remplace la liste de lecture par les pistes sélectionnées (ou toute la liste affichée si rien n'est sélectionné) ; **Ajouter à la playlist** les ajoute à la fin.
- **Doublons** liste les pistes qui ont même titre, même artiste et même durée. **Fichiers manquants** liste les pistes dont le fichier a disparu ; **Oublier** les retire de la bibliothèque.
- *Options ▸ Surveiller les dossiers de la bibliothèque* tient la bibliothèque à jour quand des fichiers apparaissent, changent ou disparaissent. **Réanalyser** le fait à la main.
- Retirer un dossier de la bibliothèque **ne touche jamais aux fichiers** de votre disque.

## Les skins

**Affichage ▸ Skins…** liste les skins : *Glass Dark* (par défaut), *Neon*, *Light* et *Retro*. Cliquez sur l'un pour l'appliquer aussitôt. Vous pouvez créer les vôtres : un skin est un dossier
(ou un fichier `.pulseskin`) de simples données, jamais du code — voir [SKINS.md](SKINS.md) (en anglais). *Ouvrir le dossier des skins* dans la boîte indique où mettre les vôtres.

## Votre bureau

- **Icône de la zone de notification** (*Options ▸ Zone de notification*) : un clic montre ou cache PULSE, un clic du milieu lance / met en pause ; vous pouvez faire que **fermer la fenêtre garde PULSE dans l'icône**.
- **Touches multimédia et panneau média du bureau** : MPRIS sous Linux (KDE, GNOME), les commandes multimédia du système sous Windows, avec titre, artiste et pochette.
  Les *raccourcis clavier globaux* propres à PULSE ne sont pas encore disponibles.
- **Notification à chaque changement de piste** (*Options ▸ Zone de notification*), désactivée par défaut.
- **Un seul PULSE :** ouvrir un fichier pendant que PULSE tourne l'envoie à la fenêtre déjà ouverte. Depuis un terminal : `pulse morceau.flac`, `pulse --enqueue album/` pour ajouter au lieu de remplacer,
  `pulse --new-instance` pour lancer une seconde copie.
- **Types de fichiers :** PULSE apparaît dans *Ouvrir avec* pour les fichiers audio et les listes (Windows : aussi dans *Applications par défaut* ; Windows ne laisse pas un programme se désigner lui-même par défaut).
  Sous Linux, le gestionnaire de fichiers propose aussi *Ajouter à la liste de lecture de PULSE*.

## Clavier

`F1` affiche cette liste dans PULSE.

| | |
|---|---|
| Ouvrir / ajouter des fichiers | `Ctrl+O` / `Ctrl+Maj+O` |
| Ouvrir / ajouter un dossier | `Ctrl+Maj+F` / `Ctrl+Maj+D` |
| Enregistrer la liste de lecture | `Ctrl+S` |
| Précédent / lecture / pause / arrêt / suivant | `Z` / `X` / `C` / `V` / `B` |
| Reculer / avancer de 5 s | `←` / `→` |
| Volume + / − / muet | `↑` / `↓` / `M` |
| Aléatoire / répétition | `S` / `R` |
| Temps restant | `Ctrl+T` |
| Égaliseur, liste, bibliothèque, pochette, paroles, grande horloge, forme d'onde | `Alt+G` `Alt+E` `Alt+L` `Alt+A` `Alt+Y` `Alt+B` `Alt+W` |
| Mini-lecteur | `Ctrl+Maj+M` |
| Réduire / agrandir | `Ctrl+M` / `F11` |
| Raccourcis clavier | `F1` |
| Quitter | `Ctrl+Q` |
| Contrôle suivant / précédent | `Tab` / `Maj+Tab` |
| Ouvrir un menu | `Alt` + la lettre soulignée (Fichier, Lecture, Options, Affichage, Aide : `Alt+F`, `T`, `O`, `I`, `D`) |
| Déplacer un module vers le haut / le bas | `Alt+↑` / `Alt+↓` |
| Déplacer une fenêtre (fenêtres séparées) | `Alt+flèches` (avec `Maj` : cette fenêtre seule) |

## Accessibilité

- **Tout se fait au clavier** : `Tab` visite chaque contrôle dans l'ordre de lecture, avec un anneau de focus visible ; les curseurs répondent aux flèches, `Pg↑` / `Pg↓`, `Début` et `Fin`.
- **Affichage ▸ Réduire les animations** arrête les glissements, les fondus et le titre qui défile. **Affichage ▸ Réduire la transparence** donne à la fenêtre un fond opaque.
- **Options ▸ Taille de l'interface** (100 % à 200 %, appliquée au prochain démarrage) agrandit ensemble texte, icônes et contrôles. Le facteur d'échelle du système est suivi de lui-même.
- Les quatre skins gardent leur texte lisible sur leur fond (vérifié par les tests). Les contrôles portent un nom et un état pour les lecteurs d'écran ; un passage complet avec Orca ou Narrateur
  reste à faire (voir les limites connues).

## Vie privée

Pas de télémétrie, pas de compte, pas de vérification de mise à jour. La **seule** utilisation du réseau est *Options ▸ Recherche en ligne*, **désactivée tant que vous ne l'activez pas** et expliquée avant de commencer :
elle cherche les paroles (LRCLIB) et les pochettes (MusicBrainz et Cover Art Archive) des pistes qui n'en ont pas, en envoyant les **tags** titre, artiste et album
(jamais un nom de fichier) et en gardant la réponse sur votre ordinateur. PULSE n'écrit jamais dans vos fichiers de musique.

## Où sont vos données

| | Linux | Windows | Portable |
|---|---|---|---|
| Réglages | `~/.config/PULSE/pulse.ini` | `%APPDATA%\PULSE\pulse.ini` | `data\pulse.ini` |
| Bibliothèque | `~/.local/share/pulse/library.db` | `%LOCALAPPDATA%\PULSE\library.db` | `data\library.db` |
| Vos skins | `~/.local/share/pulse/skins` | `%APPDATA%\PULSE\skins` | `data\skins` |
| Pochettes et réponses en ligne (effaçables) | `~/.cache/pulse` | `%LOCALAPPDATA%\PULSE` | `data\covers`, `data\online` |

Dans le Flatpak, tout est sous `~/.var/app/org.pulseplayer.Pulse/`. Pour repartir de zéro, fermez PULSE et renommez ces dossiers.

## Dépannage

| Problème | À essayer |
|---|---|
| Windows dit que l'installeur vient d'un éditeur inconnu | Normal : il n'est pas signé. *Informations complémentaires* ▸ *Exécuter quand même*. |
| Un fichier ne se lit pas | Il est peut-être abîmé ou d'un format non pris en charge ; PULSE le saute et dit pourquoi. Le FFmpeg de Fedora (`ffmpeg-free`) suffit pour tous les formats listés. |
| Pas de son / mauvais périphérique | *Options ▸ Sortie audio*. |
| Le fond n'est pas flouté | KDE : activez l'effet *Flou de l'arrière-plan* ; Windows : il faut Windows 11 22H2 ou plus récent. Il disparaît aussi avec *Réduire la transparence*. |
| Fenêtres séparées, position de la fenêtre mémorisée | Impossible sous Wayland (c'est le compositeur qui décide) ; la taille est mémorisée. |
| La bibliothèque ne trouve pas un dossier dans le Flatpak | Ajoutez-le par le sélecteur de dossier (il obtient alors l'accès) ; les autres dossiers sont invisibles pour le bac à sable. |
| Un skin est grisé | La raison est écrite sous son nom. |
| L'icône de la zone de notification manque | Certains bureaux (GNOME) demandent une extension pour afficher ces icônes. |

Signaler un problème ou demander une fonction : <https://github.com/patboudrum/Pulse/issues>. Indiquez votre système, comment vous avez installé PULSE et ce que vous avez fait.
