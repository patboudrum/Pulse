# QA manuelle — PULSE (phase 11.2)

Liste à parcourir **à la main** sur chaque environnement avant une version : **Windows 11**, **Fedora KDE Wayland**, **Fedora KDE X11**
(session « Plasma (X11) »). Cocher, noter la date et l'environnement, écrire sous la case ce qui ne va pas.
Ce qui a déjà été vérifié par la machine de développement (hors écran, Linux) est indiqué par **[auto]** : à confirmer en vrai, pas à refaire en détail.

Préparation : un dossier de 5-10 morceaux de formats variés (MP3, FLAC, Ogg, Opus, M4A, WAV) avec et sans pochette, dont un avec paroles
synchronisées (`.lrc`) ; un profil neuf (`%APPDATA%\PULSE` / `~/.config/PULSE` renommé) pour le premier lancement, puis le vôtre.

## 1. Lancement et lecture
- [ ] Premier lancement sans préférences : fenêtre en < 2 s, lecteur seul, aucun message d'erreur. **[auto]** (0,5 s ici)
- [ ] Ouvrir des fichiers, un dossier, glisser-déposer : la lecture démarre, titre / artiste / durée / pochette justes.
- [ ] Lecture / pause / arrêt / précédent / suivant / recherche dans la piste / volume / balance, à la souris **et** aux touches (Z X C V B, flèches).
- [ ] Enchaînement sans coupure entre deux pistes d'un même album ; shuffle ; répéter (désactivé / liste / une piste).
- [ ] Fin de liste : le lecteur s'arrête proprement. Fichier illisible dans la liste : sauté, une erreur lisible.
- [ ] Changer de sortie audio pendant la lecture (Options ▸ Sortie audio) ; débrancher un casque / une sortie Bluetooth.
- [ ] **Pause de plus de 5 s puis reprise** : le son repart sans claquement (le périphérique se repose, ADR-0049). *Windows surtout.*

## 2. Modules
- [ ] Égaliseur, liste de lecture, bibliothèque, pochette, paroles, grande horloge, forme d'onde : afficher / masquer / enrouler (menu Affichage et Alt+G E L A Y B W).
- [ ] Glisser un module pour changer l'ordre de la pile ; **Alt+↑ / Alt+↓** sur son bandeau (Tab jusqu'au nom du module) fait de même.
- [ ] Fenêtres séparées *(Windows et X11 ; pas sous Wayland)* : les fenêtres s'accrochent entre elles et aux bords de l'écran, se déplacent en groupe (Maj : seule) ; **Alt+flèches** sur un bandeau ou sur le titre du lecteur déplacent la fenêtre de 16 px.
- [ ] Mini-lecteur et retour ; fermer et rouvrir l'appli : tailles, positions, modules visibles, ordre, liste de lecture retrouvés.
- [ ] Bibliothèque : ajouter un dossier, recherche, vues intelligentes, doublons, fichiers manquants ; ajouter / retirer un fichier dans le dossier pendant que PULSE tourne.
- [ ] Skins : les quatre skins livrés + un skin utilisateur ; changement à chaud ; skin cassé = repli sur Glass Dark avec message.

## 3. Clavier et accessibilité (11.2)
- [ ] **Tab / Maj+Tab** parcourt toute la fenêtre dans l'ordre de lecture (boutons de titre, horloge, visualisation, volume, balance, transport, puis chaque module) ; **l'anneau de focus se voit** sur chaque arrêt, dans les 4 skins. **[auto]** (parcours de la chaîne de focus, anneau regardé sur le bandeau)
- [ ] Les menus s'ouvrent avec Alt + la lettre soulignée (en français **Alt+F, T, O, I, D** : Fichier, Lecture, Options, Affichage, Aide ; en anglais F, P, O, V, H) ; ↑ ↓ Entrée Échap les parcourent. Les lettres du français ont été choisies pour ne pas recouvrir Alt+G E L A Y B W des modules. **[auto]** (test QML) — *Gauche / droite ne passent pas d'un menu à l'autre : limite connue.*
- [ ] Espace / Entrée activent le bouton ou la case qui a le focus ; ↑ ↓ ← → et Pg↑ Pg↓ Début Fin règlent un curseur ; ↑ ↓ déplacent le curseur dans les listes, Entrée joue la ligne.
- [ ] F1 : la liste des raccourcis, avec la section « Navigation au clavier ». Échap ferme chaque boîte de dialogue ; le focus y revient ensuite.
- [ ] **Affichage ▸ Réduire les animations** : plus de glissement des modules, plus de fondu des menus / boîtes, **le titre long ne défile plus** (coupé par « … »). Le spectre continue (c'est le contenu).
- [ ] **Affichage ▸ Réduire la transparence** : fond opaque lisible sur un fond d'écran clair **et** sur un sombre.
- [ ] **Options ▸ Taille de l'interface** 125 / 150 / 175 / 200 % puis **relancer** : tout grossit ensemble (texte, icônes, formes), net, rien n'est coupé ; revenir à 100 %. Sur un écran 1080p à 200 %, la pile complète ne tient plus (attendu : masquer ou détacher des modules).
- [ ] Lecteur d'écran *(Orca sous Linux, Narrateur sous Windows)* : chaque commande est annoncée avec son nom et son état (lecture aléatoire, répéter, égaliseur activé, volume…) ; les lignes de la liste annoncent « n. titre ». **Jamais essayé : tout est à découvrir.**
- [ ] Contraste : lire les 4 skins sur un écran réel, à 100 % de luminosité et dans une pièce claire. **[auto]** pour les chiffres (`test_skincontrast`).

## 4. HiDPI
- [ ] 100 %, 125 %, 150 %, 200 % du **système** (Windows : Paramètres ▸ Affichage ; KDE : Affichage et écran) : icônes, texte, curseurs, bordures nets, pas de flou ni de ligne d'un pixel qui disparaît. **[auto]** rendu à 125 / 150 / 200 % par l'interface (même chemin Qt) : net.
- [ ] **Deux écrans de densités différentes** : glisser la fenêtre de l'un à l'autre, elle reste nette et garde sa taille logique.
- [ ] Spectre, oscilloscope, forme d'onde, pochettes : nets à 200 %.

## 5. Système
- [ ] Icône de zone de notification : clic, menu, « fermer = réduire dans l'icône » ; la musique continue.
- [ ] **KDE / GNOME** : touches média (lecture / pause / suivant / précédent), le widget média du panneau (MPRIS) : titre, pochette, barre de progression, volume.
- [ ] **Windows** : touches média et panneau média (SMTC) : titre, artiste, pochette, commandes.
- [ ] Un seul PULSE : lancer un fichier une seconde fois l'ajoute / le joue dans la fenêtre déjà ouverte et la montre ; « Ouvrir avec PULSE » depuis le gestionnaire de fichiers.
- [ ] *Linux* : les types de fichiers audio proposent PULSE ; l'action « Ajouter à la liste PULSE ».
- [ ] Notification au changement de piste (Options ▸ Zone de notification), fenêtre en arrière-plan.
- [ ] Mise en veille / réveil pendant la lecture et pendant une pause : le lecteur reprend.
- [ ] Fermer : le processus disparaît (pas de `pulse` fantôme dans le gestionnaire de tâches).

## 6. Particularités par environnement
| | Windows 11 | KDE Wayland | KDE X11 |
|---|---|---|---|
| Flou de fond | Mica / acrylique (DWM) | flou KWin si l'effet est actif | flou KWin |
| Fenêtres séparées | oui | **non** (modules empilés seulement) | oui |
| Position de la fenêtre mémorisée | oui | **non** (la taille seulement) | oui |
| Déplacement clavier de la fenêtre du lecteur (empilé) | Alt+Espace ▸ Déplacer (à vérifier) | Alt+F7 | Alt+F7 |

- [ ] Le flou suit « réduire la transparence » et disparaît proprement quand l'effet du compositeur est coupé.
- [ ] Wayland : l'icône et le nom de l'appli dans la barre des tâches (`org.pulseplayer.Pulse`).
- [ ] Windows : SmartScreen à l'ouverture du paquet non signé (attendu), `%APPDATA%\PULSE` créé, disques réseau / externes dans la bibliothèque.

## 7. Paquets (11.3)
**Installeur Windows** (`Pulse-windows-x64-setup`) — le CI vérifie déjà : installation silencieuse, fichiers, raccourci, clés de registre, démarrage, désinstallation propre. **[auto, CI]** À voir à la main :
- [ ] Double clic sur l'installeur : avertissement SmartScreen (attendu, non signé), choix *pour moi seul / pour tous*, langue de l'assistant (anglais / français), tâches *types de fichiers* (cochée) et *icône du bureau* (décochée), « Lancer PULSE » à la fin.
- [ ] Le raccourci du menu Démarrer s'appelle PULSE, porte l'icône ; **épinglé à la barre des tâches, le bouton de la fenêtre ouverte se confond avec lui** (même identité, `org.pulseplayer.Pulse`) ; la fenêtre du lecteur et le panneau média de Windows montrent « PULSE » et l'icône.
- [ ] *Paramètres ▸ Applications ▸ Applications par défaut* : PULSE est proposé pour `.mp3`, `.flac`, `.m3u`… ; clic droit sur un fichier audio ▸ *Ouvrir avec* ▸ PULSE ouvre le fichier dans l'instance déjà lancée ; le verbe « Ajouter à la liste de lecture de PULSE » l'ajoute sans remplacer.
- [ ] Réinstaller par-dessus (même version, puis une version plus récente) : réglages, bibliothèque et liste de lecture conservés ; PULSE ouvert est fermé proprement puis relancé par l'installeur.
- [ ] *Applications installées ▸ PULSE ▸ Désinstaller* : tout disparaît (dossier, raccourcis, types de fichiers) ; `%APPDATA%\PULSE` et `%LOCALAPPDATA%\PULSE` restent (c'est voulu).
**Copie portable** (`Pulse-windows-x64-portable`) :
- [ ] Dézipper sur une clé USB, lancer `pulse.exe` : un dossier `data` apparaît à côté (`pulse.ini`, `library.db`, `covers`) ; **rien** dans `%APPDATA%\PULSE` ni `%LOCALAPPDATA%\PULSE` ; déplacer le dossier entier ailleurs : tout est retrouvé.
- [ ] Supprimer `pulse.portable` : le profil de l'utilisateur est utilisé de nouveau.
**RPM** (`packaging/rpm/build-rpm.sh`, Fedora KDE) :
- [ ] `sudo dnf install dist/rpm/pulse-player-*.rpm` tire `qt6-qtdeclarative`, `qt6-qtsvg` ; PULSE apparaît dans le lanceur avec son icône ; *Ouvrir avec* sur un `.flac` ; `sudo dnf remove pulse-player` retire tout.
- [ ] Discover (ou GNOME Logiciels) affiche la fiche : nom, résumé, description, licence.
**Flatpak** (`packaging/flatpak/`) :
- [ ] `flatpak run org.pulseplayer.Pulse` : fenêtre, son (PipeWire), pochettes, bibliothèque sur `~/Music` ; une **deuxième** exécution transmet ses fichiers à la première (instance unique dans le bac à sable).
- [ ] Icône de la zone de notification, touches multimédia / widget média de Plasma (MPRIS), notification de changement de piste : tous visibles depuis le bac à sable.
- [ ] Un dossier ailleurs que dans `~/Music` : ajouté par le sélecteur de fichiers, il se lit ; au lancement suivant la bibliothèque le retrouve-t-elle ? (limite connue : sans `--filesystem`, non garanti ; voir `flatpak override`).

## Journal
| Date | Environnement | Version | Résultat |
|---|---|---|---|
| | | | |
