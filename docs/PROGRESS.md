# PULSE — Progression

Légende : ✅ fait · 🔄 en cours · ⏳ à faire

## Décisions clés (voir `docs/DECISIONS.md`)
- Techno : **Qt 6.8+ / QML + C++20**, CMake. Licence **GPL-3.0-or-later**. ID provisoire `org.pulseplayer.Pulse`.
- Skins : **hybride** (tokens + assets, puis layout JSON), **jamais de code exécutable** dans un skin.
- Fenêtrage : **docké à fenêtre unique** par défaut ; fenêtres séparées seulement Windows/X11/XWayland.

## Étape 0 — Cadrage
- ✅ 0.1 Choix de la technologie
- ✅ 0.2 Choix du système de skins
- ✅ 0.3 Arborescence, conventions, plan

## Étape 1 — Fondations
- ✅ 1.1 Scaffold, outils, docs, CI minimale
- ✅ 1.2 Fenêtre frameless + barre de titre + glassmorphism
- ✅ 1.3 Design tokens + thème Glass Dark + i18n FR/EN
- ✅ 1.4 Préférences / persistance

## Étape 2 — Moteur audio
- ✅ 2.1 Lecture d'un fichier · ✅ 2.2 Formats + tags (FFmpeg + TagLib)
- ✅ 2.3 File de lecture / gapless
- ✅ 2.4 Périphérique de sortie · ✅ 2.5 Flux FFT

## Étape 3 — Lecteur principal (UI)
- ✅ 3.1 Transport · ✅ 3.2 Compteur/titre/infos · ✅ 3.3 Curseurs · ✅ 3.4 Spectre · ✅ 3.5 Menus/raccourcis

## Étape 4 — Égaliseur
- ✅ 4.1 DSP · ✅ 4.2 UI · ✅ 4.3 Presets (validée)

## Étape 5 — Playlist
- ✅ 5.1 Module (validée) · ✅ 5.2 Ajout fichiers/dossiers/ligne de commande (validée) · ✅ 5.3 M3U/M3U8/PLS, tri, temps total, persistance (validée)

## Étape 6 — Fenêtres modulaires
- ✅ 6.1 Afficher/masquer/shade (validée) · ✅ 6.2 Déplacement + aimantation (validée) · ✅ 6.3 Mini-lecteur + disposition mémorisée + multi-écrans (validée) · ✅ 6.4 Mode séparé (fenêtres libres, aimantation, groupes ; Windows / X11) (validée)

## Étape 7 — Skins
- ✅ 7.1 Format + schéma + chargeur (validée) · ✅ 7.2 Sélecteur + hot-swap (validée) · ✅ 7.3 4 skins + `SKINS.md` (validée) · ✅ 7.4 Layout JSON du lecteur (validée)

## Étape 8 — Bibliothèque
- ✅ 8.1 Schéma de base de données + migrations (validée) · ✅ 8.2 Scanner (validée) · ✅ 8.3 Module Bibliothèque (validée) · ✅ 8.4 Recherche + vues intelligentes (validée) · ✅ 8.5 Surveillance, doublons, fichiers manquants, 50 000 pistes (validée)

## Étape 9 — Pochettes et paroles
- ✅ 9.1 Extraction + cache des pochettes, module Album Art, pochette dans la playlist / bibliothèque (validée) · ✅ 9.2 Paroles locales (tags USLT / SYLT, `.lrc` synchronisées, `.txt`), module Lyrics (validée) · ✅ 9.3 Recherche en ligne opt-in des paroles / pochettes (validée) · ✅ 9.4 Grande horloge + Waveform Seeker (validée)

## Étape 10 — Intégration système
- 🔄 10.1 Tray / StatusNotifierItem + « fermer = réduire » (code + tests terminés, en attente de validation) · ⏳ 10.2 MPRIS2 · ⏳ 10.3 SMTC · ⏳ 10.4 Touches média, instance unique, associations

## Étape 11 — Finition
- ⏳ 11.1 · 🔄 11.2 (CI GitHub Linux + Windows et paquet Windows : en place, voir « CI et paquet Windows » ci-dessous) · ⏳ 11.3 → 11.4

## État de l'environnement de dev (poste actuel)
- Fedora, GCC 16, CMake 4.3, Qt 6.11.2 (système). Ninja et clang-format installés via `pip --user` (`~/.local/bin`).
- Installés : `qt6-linguist`, `qt6-qttools-devel` (requis dès la phase 1.3 : `Qt6LinguistTools`), `kf6-kwindowsystem-devel`
  (flou KWin actif).
- `lupdate`/`lrelease` sont dans `/usr/lib64/qt6/bin` (hors du `PATH`).

- vcpkg : installé hors du dépôt dans `~/.local/share/vcpkg` ; `export VCPKG_ROOT=~/.local/share/vcpkg` avant `cmake --preset …`
  (les presets utilisent `$env{VCPKG_ROOT}`). Changer de toolchain exige `cmake --preset … --fresh`. miniaudio est installé
  dans `build/<preset>/vcpkg_installed`.
- FFmpeg / TagLib (phase 2.2) : en-têtes requis. Installés ici : `ffmpeg-libs` 8.1 (RPM Fusion) ; **à installer : `sudo dnf install ffmpeg-devel taglib-devel`**
  (ou les `*-free-devel` de Fedora, voir README). Le build de la 2.2 a été validé avec les en-têtes extraits dans un dossier temporaire.
- ThreadSanitizer (`libtsan` installé) : `test_audioengine` passe **sans course de données dans le moteur** (phase 2.1). Seuls
  2 avertissements, tous deux dans le thread « QtTest Watchdog » de Qt à la sortie du test (faux positifs hors de notre code).
  Commande : `cmake -S . -B <dir> -G Ninja -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_CXX_FLAGS=-fsanitize=thread -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread`, puis
  `cmake --build <dir> --target test_audioengine test_gapless test_playercontroller`. À relancer après toute modification du
  protocole de threads (2.5, 4.1). **Refait en 2.3 : aucune course dans notre code** (`test_audioengine`, `test_gapless`,
  `test_playercontroller` ne produisent que les 2 mêmes avertissements du thread « QtTest Watchdog »).
  **Refait en 4.1** (égaliseur dans le callback, paramètres par atomiques) : `test_equalizer`, `test_audioengine`, `test_gapless`,
  `test_outputdevice`, `test_spectrum`, `test_playercontroller` — toujours uniquement ces 2 avertissements.
  **Refait en 2.4** (arrêt/redémarrage du pipeline lors d'un changement de sortie) : `test_outputdevice` et `test_playercontroller`,
  mêmes 2 avertissements seulement.
  **Refait en 2.5** (tap d'analyse + thread d'analyse) : `test_spectrum`, `test_spectrumprovider`, `test_audioengine`, `test_gapless`,
  `test_outputdevice`, `test_playercontroller` — toujours uniquement les 2 avertissements du thread « QtTest Watchdog ».
- KissFFT (phase 2.5) : installé par vcpkg via `vcpkg.json` (rien à installer à la main) ; un `cmake --preset … --fresh` n'est pas requis.

## Problèmes connus
- Phase 7.4 : **vérifié par tests automatisés** (`test_skinmanifest` +6 fonctions / 64 cas : layout absent = défaut, lecture complète, bornes acceptées, 18 layouts invalides refusés avec la clé fautive, clés inconnues ignorées ;
  `test_theme` +1, `test_skinmanager` +1 : le layout change avec le skin dans le même échange atomique, retour au défaut sans reliquat, skin au layout faux refusé sans rien changer ; `test_skinloader` : Retro a son agencement, les 3 autres
  le défaut, le modèle `my-skin` aussi ; 42 tests, debug **et release** ; `test_skinmanifest`, `test_skinloader`, `test_themetokens` repassés **sans erreur sous ASan + UBSan**) **et par la vraie appli hors écran** (plateforme `offscreen`, config +
  dossier de données isolés, harnais temporaire retiré, `grep -c HARNESS qml/Main.qml` = 0) : défaut → Retro → skin d'essai (ordre `controls, display, levels`, horloge à droite, volume/balance et boutons sur 2 lignes, afficheur 130, marge 20,
  `seek` masqué) → défaut : hauteur du lecteur 208 → 193 → 293 → 208 et fenêtre suivant (−15, +85, retour exact), captures conformes ; l'image du défaut est identique avant/après le tour. Découvert en route : une ancre retirée (horloge droite → gauche)
  laisse l'élément étiré, d'où le positionnement par `x` / `width` (ADR-0034). L'aperçu de Retro a été refait (vrai lecteur lecture en cours, barres dessinées avec le dégradé du skin). **Non vérifié :** (1) l'aspect dans la **vraie fenêtre**
  (KDE Wayland, flou KWin, clic réel) et sous **Windows** ; (2) le comportement en **mode séparé** et **mini-lecteur** avec un skin dont le lecteur est plus haut / plus bas (la hauteur de fenêtre suit, mais seul l'empilé a été regardé) ;
  (3) la **mémoire de taille de fenêtre** (`WindowMemory`) après un changement de skin puis un redémarrage ; (4) le rendu FR ; (5) `clang-tidy` non installé ici, non lancé. Limites : seul le module lecteur est agencé (pas la pile de modules,
  pas le mini-lecteur, pas de placement libre) ; la touche Tab suit l'ordre du code, pas celui du skin ; seul Retro utilise un layout (les 3 autres gardent le défaut volontairement).
- Phase 7.3 : **vérifié par tests automatisés** (`test_skinloader` +3 : les 4 skins livrés se chargent, noms et jeux de jetons distincts, aperçu de taille correcte, **contraste lisible** texte/accent/danger sur la teinte opaque
  sur fond noir et blanc et texte sur la teinte vitrée sur fond gris moyen ; le modèle `docs/skin-template/my-skin` se charge tel quel et vaut le look par défaut ; `test_themetokens` +1 cas `insetTint` ;
  compteurs de skins des tests existants rendus indépendants ; 42 tests, debug et release) **et par la vraie appli hors écran** (plateforme `offscreen`, config + dossier de données isolés, harnais temporaire retiré) :
  les 4 skins s'appliquent à chaud sans erreur QML (`SkinManager.apply` → `Theme.skinName` change), captures du lecteur dans chacun (les icônes carrées du Retro, la police monospace partout, coins droits, barre de titre
  de 24 px), boîte « Skins… » en français avec les 4 cartes et leur aperçu, le skin choisi retenu au lancement suivant. Découvert en route : le fond des zones en creux était un voile noir écrit en dur dans 4 QML
  (illisible en skin clair, une dalle grise) → nouveau jeton **`insetTint`** (additif, schéma toujours 1, défaut = l'ancien rendu ; ADR-0033). Les aperçus (320×161) sont des captures du vrai lecteur, composées sur un
  dégradé neutre ; **les barres du spectre y ont été dessinées avec le dégradé du skin** (aucune carte son hors écran donc pas de vrai spectre). **Non vérifié :** (1) l'aspect dans la **vraie fenêtre** (KDE Wayland : flou KWin
  derrière les teintes vitrées de Neon/Light/Retro, lisibilité sur un vrai fond d'écran, vrai spectre), notamment la teinte vitrée du Light sur un fond d'écran sombre ; (2) les skins sous **Windows** ; (3) le rendu des icônes du
  Retro à d'autres tailles / écrans HiDPI ; (4) `docs/SKINS.md` n'a pas été suivi à la lettre par quelqu'un d'autre (le « en 10 minutes » est testé par le test du modèle, pas par un humain) ; (5) le rendu de l'égaliseur et de la playlist
  dans les 4 skins (seul le lecteur a été capturé) ; (6) ASan / clang-tidy non relancés. Limites : le Retro est un clin d'œil (jetons + 6 icônes), pas une copie de l'agencement d'un lecteur classique : l'agencement par skin
  serait la 7.4. Avertissement `MarqueeText.qml:73 setPaused()` au démarrage : déjà là avant la 7.3, non traité.
- Phase 7.2 : **vérifié par tests automatisés** (`test_skinmanager` 16 cas : démarrage sur le skin demandé / repli sans effacer la préférence, changement à chaud, skin inutilisable ou
  police refusée = rien ne change, polices enregistrées puis libérées, icônes de skin, fournisseur d'aperçu, liste ; `test_theme` +2, `test_skinloader` +1, `tst_skinsdialog` 7 cas (nouveau) ;
  42 tests, debug et release) **et par la vraie appli hors écran** (plateforme `offscreen`, config + dossier de données isolés, harnais temporaire retiré) : démarrage sur un skin utilisateur
  (dossier avec police, icône `play` et aperçu) → couleurs, rayon, police JetBrains Mono et icône de lecture changés ; boîte « Skins… » avec les 4 skins (intégré, dossier, archive `.pulseskin`, cassé grisé
  avec son erreur) ; passage à une archive claire puis retour : icône et police d'origine restaurées ; skin cassé refusé (`failedSkin`) sans rien changer ; `pulse.ini` ne retient que les choix faits
  dans le sélecteur. Découvert et corrigé en route : `Theme` doit être **non constructible par défaut** (sinon Qt crée son propre singleton QML et ignore `create`, voir ADR-0032) ; `Icon.qml` n'importait pas
  `Pulse.Ui`. **Non vérifié :** (1) l'aspect et la fluidité du changement dans la **vraie fenêtre** (KDE Wayland, flou KWin, clic souris réel dans la boîte) ; (2) « Ouvrir le dossier des skins »
  (`QDesktopServices::openUrl`, non lancé hors écran) ; (3) **Windows** (`%APPDATA%\PULSE\skins`, zlib via vcpkg) ; (4) un skin déposé pendant que l'appli tourne : il apparaît à la prochaine
  ouverture de la boîte ou au bouton « Actualiser » (pas de surveillance du dossier) ; (5) le rendu FR de la boîte (traductions ajoutées, non capturées) ; (6) ASan / clang-tidy non relancés
  sur le nouveau code. Limites : pas de prévisualisation avant application (le changement est instantané et réversible), pas d'import de skin depuis l'appli ; un skin n'a que les 4 skins de la
  7.3 pour être montré (seul le skin intégré existe pour l'instant) ; une icône de skin à couleurs fixes ignore la couleur demandée par l'UI (seul `currentColor` la suit).
- Phase 7.1 : **vérifié par tests automatisés** (`test_zip` 40 cas dont 4 000 archives corrompues au hasard, `test_skinmanifest` 41, `test_skinloader` 31, `test_theme` +1 ;
  `test_zip`, `test_skinmanifest` et `test_skinloader` repassés **sans erreur sous AddressSanitizer + UBSan**). Le chargeur a été branché à l'appli en 7.2.
  Le dossier utilisateur (`~/.local/share/pulse/skins`, `%APPDATA%\PULSE\skins`) n'est ni créé ni encore documenté pour l'utilisateur (7.2 / 7.3). Les polices et icônes
  d'un skin sont lues et validées mais **ni enregistrées ni utilisées** (7.2). Nouvelle dépendance : **zlib** (`zlib-devel` / `zlib1g-dev` ; vcpkg `zlib` sous Windows, jamais compilé ici).
  Pas de `clang-tidy` installé sur ce poste : non lancé sur les nouveaux fichiers.
- Phase 6.4 : **vérifié par tests automatisés** (`test_windowsnap` 20 cas — groupes de fenêtres collées, transitivité, coin seul, jeu de 1 px, portée de
  14 px, fenêtre loin sur le côté, bord le plus proche, bord déjà en place, hauts alignés, bords gauches alignés, 4 bords d'écran, groupe entier, deux
  écrans —, `test_windowgroup` 14 cas (nouveau : groupe déplacé, déplacement seul, calcul depuis le départ sans dérive, aimantation à une fenêtre et au
  bord de l'écran, une seule action à la fois, fenêtre fermée pendant le déplacement, position par défaut puis mémorisée, bornes, sans positionnement,
  fenêtre cachée non écrite), `test_settings` +1, `tst_detachedwindow` 10 cas (nouveau : le module entre dans la fenêtre et en ressort, hauteur fixe /
  extensible, prises haut/bas absentes, `extraHeight`, fermeture du gestionnaire), `tst_moduleheader` +3, `tst_playeractions` +4 ; 37 tests, debug et
  release) **et par la vraie appli hors écran** (plateforme `offscreen` avec un écran de 1920×1200 donné par `configfile=`, config isolée, harnais
  temporaire retiré) : démarrage en mode séparé sans erreur QML ; égaliseur et playlist apparaissent sous le lecteur, collés ; glisser le lecteur
  emmène les deux ; glisser la playlist seule la détache et le lecteur ne l'emmène plus ; égaliseur enroulé (fenêtre de 26 px), playlist étirée de 250 px
  (`extraHeight`), enroulée puis déroulée, masquée puis réaffichée ; retour en empilé (hauteur 896 = 600 + 26 + 270 : l'extra n'y reste pas), puis séparé
  (la playlist retrouve sa taille et sa place), mini ⇄ séparé ; fermeture du lecteur avec les deux fenêtres ouvertes → l'appli se termine en 1,7 s et
  `pulse.ini` garde les modules visibles ; captures FR de l'égaliseur et de la playlist dans leur fenêtre. **Non vérifié :** (1) **sur une vraie plateforme
  X11 / Windows** : le glisser à la vraie souris (`DragHandler` + `QCursor::pos()`), la touche **Maj** au moment de l'appui, l'aimantation « au toucher »,
  la fluidité du déplacement d'un groupe (setPosition de 2-3 fenêtres à chaque mouvement), ce que fait réellement le gestionnaire de fenêtres des fenêtres
  transitoires sans cadre (KWin sous XWayland, DWM : barre des tâches, réduction avec le lecteur, ordre d'empilement), le flou de chaque fenêtre de module,
  `startSystemResize` sur ces fenêtres ; (2) **plusieurs écrans** (aimantation au bord de l'écran voisin, fenêtre de module sur un autre écran que le
  lecteur) : la logique est testée avec des écrans inventés, jamais vue ; (3) **sous Wayland** l'entrée « Fenêtres séparées » est grisée et un réglage
  `detached` retombe sur `stacked` : testé par la logique (`WindowMemory.positioning`), pas dans la vraie session KDE Wayland.
- Phase 6.4 : pas d'aimantation **pendant le redimensionnement** (seulement au déplacement) ; pas de déplacement au clavier ; on ne remet pas un module dans la
  fenêtre du lecteur en le glissant (Affichage ▸ Fenêtres séparées de nouveau) ; Alt+F4 / fermeture du gestionnaire sur une fenêtre de module la masque (comme
  le ×) ; la hauteur d'une playlist étirée n'est pas retrouvée si l'appli a été quittée enroulée ; la position par défaut d'un module (sous le lecteur) ne
  sert que la première fois : ensuite c'est l'emplacement mémorisé. Voir ADR-0030.
- Phase 6.3 : **vérifié par tests automatisés** (`test_windowplacement` 14 cas — écran disparu, écran réarrangé, fenêtre hors écran, trop grande, minimum
  plus grand que l'écran, hauteur fixe du mini-lecteur, écran 0×0 d'XWayland —, `test_windowmemory` 12 cas (nouveau : restauration, écriture 400 ms après
  le dernier mouvement, pause, un emplacement par mode, limites de la fenêtre, sans positionnement = Wayland, fenêtre cachée, écriture à la sortie),
  `test_settings` +4 (mode, anciennes clés migrées, emplacement par mode, valeurs absurdes), `tst_playeractions` +3 ; 34 tests, debug et release) **et par
  la vraie appli hors écran** (config isolée) : démarrage en mode mini sans erreur QML ; boucle empilé → mini → empilé pilotée par un harnais temporaire
  (retiré) avec captures de la fenêtre : mini 400×72 (horloge, titre, réduire/fermer/lecteur complet, transport, position, volume), empilé 520×1056 avec le
  nouveau bouton de la barre de titre ; `pulse.ini` contient bien `[window_stacked]` et `[window_mini]`. **Non vérifié :** (1) **à la souris dans la vraie
  fenêtre (KDE Wayland)** : bouton « mini » de la barre de titre, Ctrl+Maj+M, entrée View ▸ Mini player, glisser la bande du mini-lecteur
  (`chrome.startMove`), double-clic pour revenir, boutons et curseurs du mini-lecteur, redimensionnement horizontal ; (2) **le redimensionnement réel
  par KWin** au changement de mode (hauteur 72 imposée par min = max) et le cas « fenêtre maximisée puis mini » ; (3) **la restauration de la position
  sur X11 / Windows avec plusieurs écrans** (la logique est testée avec des écrans inventés ; sous XWayland ici l'écran est 0×0, aucun vrai test
  multi-écrans) ; sur **Wayland seule la taille** est mémorisée ; (4) le rendu **FR** du mini-lecteur (traductions ajoutées, non vues) ; (5) les icônes
  `maximize-2` / `minimize-2`, écrites à la main au format Lucide (à comparer avec la release, voir `resources/icons/lucide/README.txt`).
- Phase 6.3 : **la 6.3 a été coupée** (ADR-0029) : les fenêtres séparées (aimantation, groupes) sont la **6.4**. Le mini-lecteur n'a ni spectre, ni
  menu contextuel, ni animation de transition ; l'état maximisé n'est pas mémorisé ; les commandes afficher / masquer / enrouler des modules sont
  désactivées dans le mini-lecteur. La hauteur par défaut de la fenêtre empilée est maintenant celle **mémorisée** (au lieu de 600 + modules).
  `Bal … C` est coupé à droite du lecteur à 520 px en français (vu sur capture, antérieur à la 6.3, non corrigé).
- Phase 6.2 : **vérifié par tests automatisés** (`tst_moduledock` 12 cas — ordre, module masqué, suivi du pointeur, place faite aussitôt, règle du bord
  de tête à sens unique, grand module au-dessus d'un petit, dépôt, retour, bornes —, `tst_moduleheader` +4 : glisser sur le nom, clic simple ≠ glisser,
  glisser sur un bouton, signaux relayés par les deux modules ; `test_settings` +2 ; 32 tests au total, debug et release) **et par la vraie appli hors
  écran** (démarre sans erreur QML avec `layout/moduleOrder=playlist, equalizer`). **Non vérifié :** (1) **aucune capture** de l'ordre inversé ni du
  glisser (l'ancien harnais de capture n'existe plus) ; (2) **le glisser à la vraie souris dans la vraie fenêtre (KDE Wayland)** : suivi du
  pointeur, modules qui se poussent, dépôt, glissement de 120 ms, curseur « main fermée », opacité 0,88 du module tenu ; (3) un glisser démarré sur
  la bande **enroulée** (même code, non essayé) ; (4) la persistance bout en bout (testée en pièces : `Settings` + `ModuleDock`).
- Phase 6.2 : **choix de périmètre (ADR-0028)** — en fenêtre unique, « déplacer + aimanter + groupe » = **réordonner les modules par glisser de leur bande**
  (aimantation sur les emplacements de la pile ; la pile est le groupe). Les fenêtres libres qui s'aimantent entre elles et au bord de l'écran sont le
  mode séparé (Windows / X11), donc la **6.3** : rien n'en est écrit ici. Le lecteur reste en haut. Pas de déplacement au clavier (à faire avec 11.2),
  pas de commande « réinitialiser l'ordre », le glissement ignore la future option « réduire les animations ».
- Phase 6.1 : **vérifié par tests automatisés** (`tst_moduleheader` 13 cas — bande seule, boutons, noms d'accessibilité, double-clic, hauteur des
  modules enroulés/déroulés, liste cachée —, `test_settings` +1, `tst_playeractions` +2 ; 31 tests au total, debug et release) **et par la vraie
  appli hors écran** (harnais de capture retiré ; config isolée) : égaliseur enroulé + liste déroulée (896 px), les deux enroulés (652 px),
  égaliseur masqué + liste (870 px), égaliseur déroulé + liste masquée (826 px) — hauteurs de fenêtre conformes au calcul ; rendu FR vu.
  **Non vérifié à la main dans la vraie fenêtre (KDE Wayland) :** clic sur les boutons enrouler / fermer, double-clic sur la bande (chronométré en
  QML, comme celui de la playlist), les entrées View ▸ Enrouler…, le redimensionnement réel de la fenêtre par KWin (la plateforme hors écran
  ne le traite pas comme un compositeur), l'infobulle des boutons. Les chevrons `chevron-up/down` ont été écrits à la main au format Lucide
  (pas de copie de la release sous la main : à comparer, voir `resources/icons/lucide/README.txt`).
- Phase 6.1 : pas d'**animation** d'enroulement (la fenêtre change de hauteur d'un coup) ; pas de raccourci clavier pour enrouler ; le lecteur
  principal ne s'enroule ni ne se masque (mini-lecteur : 6.3) ; la bande enroulée n'affiche que le nom du module. Un module masqué puis
  réaffiché **garde** son état enroulé. Visible / enroulé restent des réglages isolés (`equalizer/*`, `playlist/*`) : 6.3 les remplace par la
  disposition mémorisée. `minimumHeight` n'est plus lié à la hauteur des modules : avec le lien, la fenêtre grandissait de 178 px de trop
  au déroulement d'un module (vu sur capture hors écran, corrigé ; l'ancien code d'affichage/masquage avait la même forme, défaut non reproduit : ADR-0027).
- Phase 5.3 : **validée** (les points « non vérifié » ci-dessous restent à regarder à l'usage).
- Phase 5.3 : **vérifié par tests automatisés** (`test_playlistfile` 22 cas — M3U/M3U8/PLS lus et écrits : chemins relatifs, UTF-8/Latin-1, BOM, CRLF, URL
  `file:`, flux ignorés, antislash Windows, ordre des `FileN`, aller-retour de chaque format, écriture atomique, liste tronquée —, `test_mediafiles` +5
  (playlist développée sur place, entrées inexistantes comptées, limites), `test_playercontroller` +6, `test_playlistmodel` +10 (4 tris, inverser,
  mélanger, sélection et piste courante conservées, temps total en arrière-plan, export), `test_playlistpersistence` 8 cas (nouveau), `test_settings` +1,
  `tst_playlistmodule` +4, `tst_playeractions` +1 ; 30 tests au total, debug et release) **et par la vraie appli hors écran**, avec une config isolée
  (`XDG_CONFIG_HOME`) : `pulse music/mix.m3u8` (chemins relatifs, un fichier absent, un flux) met bien en file les 2 pistes existantes et écrit
  `playlist.m3u8` ; une liste de 5 pistes dont une absente est restaurée au démarrage sans rien charger (ligne « Absent » conservée) ; shuffle +
  repeat lus dans `pulse.ini` et affichés actifs ; captures FR à 360 px (en-tête Ajouter / Liste / Retirer, pied « 5 pistes … Total 0:04 »).
  **Non vérifié à la main dans la vraie fenêtre (KDE Wayland) :** le bouton **Liste** et son menu (Enregistrer, Trier par ▸, Inverser, Mélanger) —
  sa structure est testée en QML, pas son **rendu** (jamais capturé) —, le **dialogue Enregistrer** (portail KDE : extension par défaut `.m3u8`,
  filtre M3U / PLS), Ctrl+S, l'ouverture d'une playlist par le dialogue **Ouvrir** et par **glisser-déposer**, la restauration de la vraie liste à
  l'ouverture suivante, et **la lecture dans un autre lecteur** d'un fichier exporté (seul notre propre lecteur l'a relu). Les exports n'ont jamais
  été ouverts dans Winamp / VLC / Dolphin.
- Phase 5.3 : le **tri par titre ou par durée lit les tags de toutes les pistes non lues sur le thread UI** (quelques ms par fichier : un moment sur
  une très longue liste, sans indicateur) ; le temps total est lu de la même façon par tranches de 5 ms toutes les 10 ms, donc il **monte
  progressivement** après l'ouverture d'une grosse liste (terminé = plus de « + » après le total). Non mesuré sur 10 000+ pistes ni sur un partage
  réseau (étape 8 : lecteur de tags asynchrone). Le tri « Titre » trie le texte affiché (« Artiste – Titre »), donc artiste puis titre ; il trie
  toute la liste, pas la sélection ; pas de variante décroissante (« Inverser » après le tri).
- Phase 5.3 : **la liste est restaurée, pas la piste en cours** ni la position ; rien n'est chargé au démarrage (Lecture commence en haut de la liste).
  Les fichiers absents (disque non monté) **restent dans la liste** et sont sautés quand leur tour vient (message d'erreur). Un argument de ligne
  de commande **remplace** toujours la liste, donc aussi le fichier `playlist.m3u8` (à revoir avec 10.4, associations de fichiers). L'ordre
  d'un cycle de shuffle n'est pas conservé ; shuffle et repeat le sont (`playlist/shuffle`, `playlist/repeat`).
- Phase 5.3 : format — un chemin du dossier de la playlist (ou en dessous) est écrit **relatif**, les autres en absolu ; `.m3u` et `.m3u8` sont
  tous deux écrits en UTF-8 (un lecteur qui attend du Latin-1 pour `.m3u` verra mal les accents) ; les entrées-flux (`http://…`) sont ignorées à
  la lecture ; un chemin avec saut de ligne est omis à l'écriture (signalé). Pas de champs M3U étendus (`#EXTALB`…), pas de choix relatif /
  absolu en option, pas de commande « Vider la liste » (Tout sélectionner + Retirer). Le pied de liste ajoute **20 px** à la hauteur du module
  (la fenêtre par défaut ≈ 1044 px avec tout affiché : voir la 5.1, la mise en page redimensionnable viendra en 6.x).
- Phase 5.2 : **vérifié par tests automatisés** (`test_mediafiles` 10 cas — nouvelle bibliothèque `src/playlist/` : ordre naturel, fichiers avant
  sous-dossiers, cachés, boucle de liens, limites, arguments —, `test_playercontroller` +7 cas `openMedia`/`addMedia`, `tst_playlistmodule` +3,
  `tst_playeractions` +2 ; 28 tests au total, debug et release) **et par la vraie appli hors écran** : `pulse music file:///…/drop` a bien mis en
  file 3 pistes (`Album A/2 two` avant `Album A/10 ten`, puis `Album B`) puis 2 d'un autre dossier (`cover.jpg` écarté) et lancé la lecture ;
  capture de l'en-tête de liste (bouton « Add »). **Non vérifié :** (1) **le glisser-déposer depuis le gestionnaire de fichiers** — ni la livraison
  par l'OS (Wayland/X11), ni le gestionnaire `MediaDropArea` : un glisser *interne* de Qt Quick n'atteint pas le `DropArea` sous `qmltestrunner`
  (ni dans la vraie fenêtre hors écran), donc aucun test ne l'exerce, et les en-têtes privés de Qt ne sont pas installés pour injecter un
  dépôt à la main ; (2) à la main dans la vraie fenêtre : bouton **Ajouter** et son menu, les **dialogues** Fichiers/Dossier (portail KDE : le
  sélecteur de dossier en particulier), Ctrl+Shift+O/F/D, le cadre de dépôt, rendu **FR** (traductions ajoutées, non vues).
- Phase 5.2 : le parcours d'un dossier se fait **sur le thread UI** (pas de lecture de tags pendant) ; un très gros dossier ou un partage réseau
  lent fige la fenêtre le temps du parcours. Limites : 20 000 fichiers / 32 niveaux, message d'erreur si coupé (pas d'indicateur de progression).
  Un dépôt **s'ajoute toujours à la fin** (pas d'insertion à l'endroit du dépôt, pas de remplacement) ; sur un lecteur vide, il lance la première
  piste ajoutée. Les fichiers déposés sans extension audio sont écartés (pas ceux choisis dans un dialogue ou en ligne de commande).
  Les dialogues ne se souviennent pas du dernier dossier d'une session à l'autre.
- Phase 5.2 : **ligne de commande** `pulse [fichiers…]` : remplace la liste et lance la lecture ; pas d'`--enqueue` ni d'instance unique (un
  second lancement ouvre une seconde fenêtre : `TODO(phase 10.4)`). Les URL non locales sont ignorées ; un `.m3u` en argument est lu depuis la 5.3.
  L'aide `--help` n'est pas traduite.
- L'avertissement `qrc:/MarqueeText.qml:73:5: QML SequentialAnimation: setPaused() cannot be used when animation isn't running` apparaît au
  démarrage (avec ou sans argument) : il précède la phase 5.2 (anodin, à nettoyer avec le skin/animations, étape 11).
- Phase 5.1 : **vérifié par tests automatisés** (`test_playqueue` +11 cas, `test_playercontroller` +9, `test_playlistmodel` 14 cas avec
  `QAbstractItemModelTester`, `test_settings` +1, `tst_playlistmodule` 17 cas QML ; 27 tests au total, debug et release) **et par captures**
  (module seul avec modèle simulé ; vraie appli hors écran avec 6 pistes réelles : titres/durées/tags, piste courante, sélection, ligne
  d'insertion, rendu FR). Un harnais temporaire (retiré) a aussi piloté la **vraie appli** (vrai modèle C++ + vraie QML) : sélection, suppression,
  glisser-déposer, clavier, Ctrl+A/Échap ont donné les bons résultats. Ce harnais a révélé un vrai défaut, corrigé : le singleton était exposé
  à QML sous le nom `PlaylistModel` au lieu de `Playlist` (ADR-0024). **Non vérifié à la main dans la vraie fenêtre (KDE Wayland) :** clic,
  Ctrl/Maj+clic, **double-clic** (chronométré en QML, voir ci-dessous), glisser-déposer à la souris (insertion, défilement automatique près des
  bords), molette, barre de défilement, clavier réellement reçu par la liste (les flèches ne doivent plus changer le volume quand la liste a le
  focus), bouton « Retirer », bascule Alt+E / bouton / Affichage ▸ Liste de lecture (redimensionnement de la fenêtre), rendu **FR** réel (les
  traductions sont ajoutées et ont été vues sur la capture).
- Phase 5.1 : la **vraie souris n'a pas été essayée** sur deux points précis : (1) sous un banc de test, `TapHandler.doubleTapped` ne se déclenche
  jamais, d'où un double-clic chronométré en QML (`Qt.styleHints.mouseDoubleClickInterval`) ; (2) un clic sans mouvement ne doit pas activer le
  `DragHandler` (vrai avec les événements de `QTest`, pas avec des `QMouseEvent` injectés à la main). Si l'un des deux se comporte mal à la main,
  c'est là qu'il faut regarder (`qml/PlaylistModule.qml`, `tapAt` et `DragHandler`).
- Phase 5.1 : **retirer la piste en cours ne l'arrête pas** (elle joue jusqu'au bout ; « suivant » va à celle qui la suivait ; aucune ligne n'est
  surlignée). Activer/désactiver le mode aléatoire pendant ce temps oublie la place (la piste suivante est alors la première du nouvel ordre).
  Aucun « annuler », pas de déplacement au clavier (Alt+flèches), pas de menu contextuel, pas de marque « fichier manquant ».
- Phase 5.1 : les **tags (titre, artiste, durée) sont lus sur le thread UI** la première fois qu'une ligne est affichée (quelques ms par
  fichier ; seules les lignes visibles). Un défilement rapide sur un partage réseau lent peut saccader ; la lecture asynchrone viendra avec la
  bibliothèque (8.2). La durée vient du conteneur (estimation possible pour un MP3 VBR sans en-tête). Le temps total est affiché depuis la 5.3.
- Phase 5.1 : la liste n'était pas persistée (faite en 5.3, ainsi que shuffle/repeat). On ne peut y ajouter des fichiers que par Fichier ▸ Ouvrir / Ajouter
  (5.2 : boutons, glisser-déposer depuis le système, ligne de commande). Hauteur de la liste **fixe** (8 lignes) ; la fenêtre par défaut
  fait maintenant ≈ 1024 px de haut avec tous les modules (trop pour un écran 768 px : masquer l'égaliseur ou la liste ; la mise en page
  redimensionnable viendra en 6.x). `TODO(phase 6.1)` : le gestionnaire de modules remplace Alt+E / le bouton / l'entrée de menu.
- Qt écrit ses messages (dont les `console.log` QML) dans le **journal systemd** quand `JOURNAL_STREAM` est défini (cas ici) : lancer l'appli avec
  `QT_FORCE_STDERR_LOGGING=1` pour les voir dans le terminal.
- Phase 4.3 : **vérifié par tests automatisés** (`test_equalizerpresets` 25 cas, `test_equalizercontroller` 29 cas (+13), `tst_equalizermodule`
  22 cas (+11) ; 25 tests au total, debug et release) **et par captures hors écran** (module seul, contrôleur simulé : repos, menu PRESETS,
  dialogue d'enregistrement, textes FR à 360 px) ; l'appli démarre sans erreur QML. **Non vérifié à la main dans la vraie fenêtre :** clic sur
  PRESETS, ouverture du menu et des sous-menus, choisir/enregistrer/supprimer un preset, saisie du nom (clavier, Entrée, Échap), **suspension des
  raccourcis « lettre » pendant la saisie** (testée en QML seulement par la propriété `popupOpen`, pas par une vraie frappe dans `Main.qml`),
  écriture réelle de `~/.config/PULSE/eq-presets.json`, rendu **FR** réel (traductions ajoutées, non vues dans l'appli). **Les presets n'ont jamais
  été écoutés** : leurs valeurs sont des courbes raisonnables écrites à la main (au plus +8 dB, aigus ≤ +6 dB), mesurées (AUTO a de la marge,
  aucune n'est tronquée par les curseurs) mais pas jugées à l'oreille — à ajuster dans `kBuiltIn` (`src/settings/EqualizerPresets.cpp`).
- Phase 4.3 : choisir un preset **allume l'égaliseur** (ON) et laisse AUTO tel quel ; un preset = préampli (celui de l'utilisateur, pas celui d'AUTO)
  + 10 gains. Le preset en cours est **déduit** des gains (« Preset : Rock » / « Personnalisé » dès qu'on touche un curseur), pas mémorisé.
  Presets utilisateur : `eq-presets.json` à côté de `pulse.ini` (écrit à chaque changement, atomique ; fichier corrompu → `.bad`), noms uniques sans
  tenir compte de la casse (même nom = remplacé, l'interface le dit), 40 caractères, 200 presets au plus. Un preset utilisateur peut porter le nom d'un
  preset intégré. **Pas de** renommage, de confirmation avant suppression, d'import/export (`.eqf`), ni de preset par morceau (étape 8) : voir ADR-0023.
- Phase 4.3 : la **ligne d'état de l'EQ passe sous les boutons** (en français « Réinitialiser » + PRESETS ne laissaient que « Pres… » à 360 px) ;
  le module est **14 px plus haut** (la fenêtre aussi, par défaut) et l'astuce « double-clic = remise à zéro » n'est plus affichée (le geste existe toujours).
- Phase 4.2 : **vérifié par tests automatisés** (`test_equalizercontroller` 16 cas, `test_settings` +2, `tst_equalizermodule` 11 cas,
  `tst_pulseslider` +7 pour le mode vertical, `tst_playeractions` +2 ; 24 tests au total, debug et release) **et par captures** (KDE
  Wayland : ON/AUTO, éteint + AUTO, valeurs restaurées depuis `pulse.ini`, rendu FR). **Non vérifié à la main dans la vraie fenêtre :
  glisser un curseur à la souris, molette, clavier, double-clic, boutons ON/AUTO/Réinitialiser, infobulles, Alt+G, bascule du module
  (le redimensionnement de la fenêtre à la bascule) ; la sauvegarde `changed()` → `Settings` → fichier n'est testée qu'en pièces
  (contrôleur, `Settings`), pas de bout en bout ; et l'effet **n'a jamais été écouté** (le DSP est validé par mesure, 4.1).**
- Phase 4.2 : **AUTO = préampli automatique** (moins le plus fort renforcement des bandes), pas l'AUTO de Winamp (preset par morceau) : voir
  ADR-0022. Ce n'est pas un limiteur et il s'arrête à −20 dB (toutes les bandes à +12 dB = +21 dB : 1 dB de trop) ; un morceau déjà proche
  de 0 dBFS peut encore écrêter sur ses transitoires. Le curseur de préampli est désactivé tant que AUTO est actif.
- Phase 4.2 : la **courbe** montre les bandes **sans** le préampli, dans l'espace des curseurs (pas un axe de fréquences linéaire/log) ;
  calculée à la fréquence d'échantillonnage de la sortie à l'instant du réglage (non recalculée si la sortie change : écart négligeable).
  Au-delà de ±12 dB elle est coupée à la bordure du cadre (le cumul des bandes voisines peut dépasser +12 dB).
- Phase 4.2 : **plage ±12 dB fixe** (le moteur accepte ±20 ; une plage configurable viendra avec le dialogue d'options). **Bouton PRESETS : voir 4.3.** Module **empilé sous le lecteur**, bouton `sliders-vertical` + Affichage ▸ Égaliseur + Alt+G ; la fenêtre grandit/rétrécit
  de la hauteur du module (hauteur par défaut ≈ 798 px avec l'EQ depuis 4.3, 600 sans) ; `TODO(phase 6.1)` : le gestionnaire de modules remplace tout cela.
  `equalizer/visible` est enregistré (affiché par défaut). L'EQ est **persisté** (`equalizer/*`, écrit 400 ms après le dernier changement).
- Phase 4.1 : l'égaliseur avait **aucune commande dans l'interface** : c'est fait en 4.2 (voir ci-dessus). Tests de 4.1 : `test_equalizer`,
  20 tests : niveaux mesurés au sinus = réponse analytique à ±0,05 dB à 44,1 / 48 / 96 kHz, bit-exact
  si éteint, pas de clic à l'allumage/extinction ni au changement de gain, prise d'analyse après EQ.
- Phase 4.1 : **pas de protection contre l'écrêtage** dans le moteur (pas de limiteur) : un gain positif (préampli + bandes) peut dépasser
  0 dBFS et le périphérique écrête. En 4.2, l'option AUTO compense le cas évident (voir ci-dessus). Les bandes se **cumulent**
  (filtres en série) : toutes les bandes à +12 dB donnent ≈ +21 dB vers 620 Hz (le Q de chaque bande suit l'espacement de ses voisines,
  ADR-0021, ce qui évite +27 dB aux aigus qu'aurait donné un Q unique).
- Phase 4.1 : plage **±20 dB** acceptée par le moteur (bornée), l'interface propose ±12 dB (4.2). Une bande dont le centre dépasse
  0,45 × fréquence d'échantillonnage est ignorée (16 kHz à 32 kHz d'échantillonnage) ; sans effet sur les sorties usuelles (≥ 44,1 kHz).
- Phase 4.1 : éteint par défaut ; persisté depuis 4.2. Coût mesuré : ≈ 0,55 % d'un cœur (10 s d'audio stéréo 48 kHz en
  56 ms, build debug, EQ allumé avec 10 bandes) ; rien quand éteint.
- Phase 3.4 : **CPU mesuré** (build release, KDE Wayland, lecture d'un FLAC 48 kHz, 15 s) ≈ **5,5 % d'un cœur** avec barres ou oscilloscope,
  ≈ 2,5-3,4 % visualisation éteinte (décodage + sortie + compteur) : l'affichage coûte ≈ 2-3 %. C'est **juste au-dessus de la cible de 5 %**
  du cahier des charges (mesure sur cette machine, non rapportée à une « machine moyenne ») ; l'optimisation est reportée à 11.1
  (piste : 30 Hz, ou ne pas redessiner toute la fenêtre vitrée à chaque image). En debug : ≈ 8,6 %.
- Phase 3.4 : l'**oscilloscope est un mixage mono, avant volume** : un morceau calme donne un trait presque plat (pas d'auto-gain).
  Pas d'option pour le nombre de barres / les crêtes (skin 7.x, dialogue d'options). Le test de rendu à l'écran
  (`test_spectrumview`, 2 cas) **n'est exécuté que sur un affichage réel** : sauté sous `QT_QPA_PLATFORM=offscreen` (CI), le moteur
  logiciel de Qt ne dessinant pas les nœuds de géométrie personnalisés. Vérifié visuellement (captures, KDE Wayland) : barres + crêtes,
  oscilloscope, éteint (texte « Visualisation désactivée »). **Clic/clavier sur la zone non automatisé** (à valider à la main) ;
  le chemin `source: Spectrum` n'a pas de test automatisé propre (vérifié par capture).
- Phase 2.5 : le spectre est calculé sur l'audio **au niveau du callback**, donc en avance de la latence du périphérique (quelques
  dizaines de ms) sur ce qu'on entend ; non compensé. Après un changement de sortie, une fenêtre d'analyse à l'ancienne fréquence
  peut s'afficher un instant. FFT sur un mixage **mono** (pas de spectre/oscilloscope par canal).
- Phase 2.5 : réglages (nombre de barres, taille FFT, plage de fréquences, lissage) = propriétés de `Spectrum`, **non persistées**
  (elles viendront avec le skin / les options, 3.4 et 7.x). Pas de peak-hold ni de dégradé : c'est du dessin (3.4). Le banc de test
  de `Main.qml` ne dessine que de simples barres.
- Phase 2.5 : coût mesuré de l'analyse seule ≈ 8 µs par pas (FFT 2048, 64 barres, 100 pas/s ⇒ < 0,1 % d'un cœur) ; le coût total
  avec rendu QML n'est **pas mesuré** (le spectre réel arrive en 3.4).
- Phase 2.4 : changer de sortie **interrompt brièvement** le son (fermeture de l'ancien périphérique → ouverture du nouveau →
  réouverture du fichier à la nouvelle fréquence, ADR-0014) ; la piste suivante préparée est préparée de nouveau. Pas de
  « make-before-break » (échoue sur les backends qui n'ouvrent pas deux flux sur un même périphérique).
- Phase 2.4 : sur cette machine (PipeWire/PulseAudio, 2 sorties) les deux sorties tournent à 48 kHz : **le changement de fréquence
  d'échantillonnage n'est testé que sur le moteur « manuel »** (même code de reconstruction, sans périphérique), pas encore sur du
  matériel à fréquences différentes.
- Phase 2.4 : la détection de **périphérique perdu** (`outputLost()` → repli sur la sortie par défaut) n'a **pas été vérifiée avec un
  vrai débranchement** (impossible ici). Le repli n'est pas persisté : la sortie choisie est reprise au prochain démarrage si elle est là.
- Phase 2.4 : la liste des sorties est relue à la demande (`refreshOutputDevices()`, appelé à l'ouverture de la liste), pas sur
  événement de branchement. Chemin Windows (identifiants WASAPI) non testé : à valider en 11.2.
- Phase 2.4 : la sortie choisie est **persistée** (`audio/outputDevice`) ; si elle est absente au démarrage, la sortie par défaut est
  utilisée, la préférence est conservée et le banc de test l'indique. Seul un choix explicite écrase la préférence.
- Phase 2.2 : mises en garde précision — seek au milieu d'un fichier précis à ≈ 25 ms (Ogg) / ≈ 60 ms (WMA) près ; seek à 0 exact (réouverture).
- Phase 2.3 : padding — le nombre de frames décodées est celui de FFmpeg (identique au CLI `ffmpeg`) : exact pour MP3, FLAC, Opus ;
  corrigé pour M4A (coupe à la durée déclarée) et la durée Opus (sans pré-skip). Vorbis (−3 ms) et WMA (−25 ms) sont courts **dans
  les fichiers** eux-mêmes. Correctif M4A validé sur la fixture seulement : **à vérifier avec de vrais fichiers iTunes/Apple**.
- Phase 2.3 : la piste suivante est ouverte sur le thread UI (quelques ms, ≥ 1 s d'audio déjà en tampon). Une piste suivante illisible
  n'est signalée qu'à son tour (puis sautée) ; l'enchaînement avant elle n'est alors pas gapless (petit blanc).
- Phase 2.3 : si l'on change shuffle/repeat/file alors que le moteur est déjà engagé sur la piste suivante (≤ 1,4 s avant la fin, ou
  toute piste plus courte que le tampon), l'engagement est respecté ; le changement s'applique à la piste d'après.
- Phase 2.3 : shuffle/repeat persistés depuis la 5.3 (ancienne limite : « non persistés ») ; pas de « Play next » (étape 5) ; pas de crossfade.
- Phase 2.3 : `main.cpp` force `QT_QPA_PLATFORMTHEME=xdgdesktopportal` (Linux, si non défini) : sans cela le dialogue QML de repli de Qt n’autorise pas la multi-sélection sous KDE.
- Phase 2.3 : un fichier illisible rencontré en avançant est sauté, l'erreur de la dernière tentative seule est affichée.
- Phase 2.2 : les propriétés affichées (kb/s, kHz, canaux) viennent de TagLib ; un format que TagLib ne connaît pas (mais FFmpeg si)
  joue sans ces infos (affichées vides). Tags lus sur le thread UI à l'ouverture (rapide ; asynchrone avec la bibliothèque, 8.2).
- Phase 2.2 : chemin Windows (vcpkg `ffmpeg` + `taglib`, `find_package(FFMPEG)` / `TagLib::tag`) **compilé et exécuté par le CI** (voir « CI et paquet Windows »).
- Phase 2.2 : formats utilisables = ce que FFmpeg décode (MP3, FLAC, Ogg/Vorbis, Opus, AAC/M4A, WMA, ALAC, APE, WavPack, WAV, AIFF, MKA…) ;
  ceux de la boîte « Ouvrir » sont listés dans `Main.qml` (banc de test).
- **CI et paquet Windows** (dépôt `github.com/patboudrum/Pulse`, `.github/workflows/`). `ci.yml` : format (clang-format 23.1.5), build + tests sur `ubuntu-24.04` et `windows-2022` (Release, Ninja, `-Werror` / `/WX`, tests `load` exclus). `windows-package.yml` : build Release sur `windows-2022`, `windeployqt`, plugins d'images `qsvg` / `qjpeg` / `qwebp`, contrôle des fichiers essentiels, zip publié comme artefact `Pulse-windows-x64` (page du run, section *Artifacts*, zip dans le zip), puis **test de démarrage** (`pulse.exe` doit rester lancé 10 s ; pas de `--version`, qui ouvre une boîte modale sous Windows). Cache vcpkg (FFmpeg met ~15 min à compiler) enregistré après *Configure*. En cas d'échec, les étapes *Build*, *Test* et le test de démarrage publient les erreurs en **annotations** du run (lisibles par l'API publique, sans jeton).
  Ce que les premiers passages du CI ont révélé (corrigé ; les points 6 et 7 attendent la confirmation d'un CI Windows entièrement vert) : (1) **TagLib ≥ 2.0 est requis** (`complexProperties` / `Variant` n'existent pas en 1.x ; Ubuntu 24.04 n'a que la 1.13, donc le CI compile TagLib 2.3.2 depuis les sources) — l'ADR-0012 annonçait à tort ≥ 1.13 ; (2) avec Qt 6.8, `u"…" + QString` ne compile pas : chaque littéral mêlé à un `+` porte `_s` ; (3) MSVC : `C4324` (remplissage `alignas(64)` voulu) et `C4702` (code inatteignable dans les en-têtes de Qt) désactivés, `C4458` / `C2445` corrigés dans des tests ; (4) `QCollator` **ignore le tri numérique sous la locale C** : `naturalCollator()` (`src/playlist/`) retombe sur l'anglais ; (5) **`loadFromModule("Pulse", "Main")` ne marchait que grâce au dossier `Pulse/qmldir` du dossier de build** (module construit avec `NO_RESOURCE_TARGET_PATH`) : le paquet quittait avec le code 1 ; `main.cpp` charge maintenant `qrc:/Main.qml` (reproduit sous Linux avec le binaire copié seul) ; (6) sous Windows, les noms commençant par un point ne sont pas « cachés » pour `QDir` : les analyses (file de lecture, bibliothèque) les ignorent partout désormais ; (7) tests adaptés à Windows (fichier ouvert non supprimable, permissions POSIX, `/chemin` relatif au lecteur, nom `http://…` refusé comme nom invalide).
  **Vérifié à la main** : le paquet `Pulse-windows-x64` lancé sous Windows par l'utilisateur « fonctionne » (retour global, sans détail fonction par fonction : flou DWM, périphérique WASAPI réel, `%APPDATA%\PULSE`, bibliothèque et surveillance de dossiers sur disques réels restent à regarder avec soin). **Reste** : vcpkg sans `builtin-baseline` (à figer), exécutable non signé (SmartScreen), pas d'installeur (11.3), runner sans carte son ni écran (démarrage seulement).
- Phase 1.2 : le backend KWin (`KWinWindowEffects`) n'est compilé que si `KF6WindowSystem` est installé (optionnel).
- Pas d'ombre portée autour de la fenêtre (décision ADR-0008) ; les tokens `shadow*` serviront aux modules (étape 6).
- Phase 3.1 : icônes **Lucide** (SVG, ISC) teintées par `IconProvider` (`image://pulse-icons/<nom>?color=<rrggbb>`) ; le plugin Qt
  d'images **`qsvg` doit être déployé** avec l'appli (Windows : `windeployqt` ; RPM/Flatpak : dépendance `qt6-qtsvg`, à noter en 11.3).
  `Qt6Svg-devel` n'est **pas** requis pour compiler. Pas d'infobulles sur les boutons-icônes (menus/raccourcis en 3.5) : seul le nom
  d'accessibilité existe.
- Phase 3.1 : les bascules **EQ / PL / ML** du lecteur ne sont pas là (modules inexistants : 4.2, 5.1, 8.3, gérés par 6.1). *(Depuis la 8.3, les trois existent.)*
  Les zones « affichage » (3.2/3.4) et « seek » (3.3) du `PlayerModule` sont des cadres vides de taille définitive.
  Shuffle/repeat persistés depuis la 5.3. Vérifié visuellement (captures) : état repos, lecture, pause, shuffle/repeat actifs ;
  **clic souris/clavier sur chaque bouton non automatisé** (à valider à la main).
- Phase 3.2 : polices **Inter** (Regular, SemiBold) et **JetBrains Mono** (Medium, Bold) **embarquées** (OFL 1.1, `resources/fonts/`,
  `THIRD_PARTY.md`, ADR-0017). Un skin qui nommerait une autre famille retombe sur la police système si elle n'est pas installée.
- Phase 3.2 : le titre défilant ne bouge que si le texte dépasse **et** que la lecture est en cours (figé en pause, à l'arrêt,
  fenêtre réduite). Pas de fondu sur le bord : le texte est coupé net. L'option « réduire les animations » n'existe pas encore
  (étape 11) : le défilement devra la respecter. Le clic sur le compteur est persisté (`display/showRemainingTime`).
- Phase 3.2 : « kbps / kHz / canaux » viennent de TagLib (voir 2.2) : débit **moyen** du fichier (pas instantané), vide si TagLib ne
  connaît pas le format. Les kHz s'écrivent avec un point (`44.1`) dans toutes les langues. Titre = « Artiste – Titre » ; sans tag,
  nom du fichier. Vérifié visuellement (captures, KDE Wayland) : repos, lecture, défilement, restant, heures, mono, pause ;
  **clic/clavier sur le compteur non automatisé** (à valider à la main) ; rendu **FR des nouvelles chaînes non vérifié visuellement**.
- Phase 3.3 : volume = **position du bouton** (gain = bouton², ADR-0018) ; défaut **0,8** (gain 0,64 ≈ −4 dB) à la première
  installation. Volume/balance sont écrits sur disque 400 ms après le dernier changement (ou à la fermeture) : un plantage dans
  cette fenêtre perd le dernier réglage. Le seek se fait au **relâchement** (le compteur affiche la cible pendant le glissement) ;
  chercher tout au bout d'une piste passe à la suivante. Le clic sur les curseurs et le glisser ont été validés par des tests QML
  automatisés (`tests/qml`, `PulseSlider` seul) et la restauration au démarrage par capture (KDE Wayland) ; **glisser à la souris
  dans la vraie fenêtre, molette et clavier dans l'appli non vérifiés à la main**. Pas de bouton muet ni d'infobulle (3.5).
  Les EQ/PL/ML et le spectre (3.4) ne sont pas touchés. `qmltestrunner` requis pour le test QML (`qt6-qtdeclarative-devel`),
  sinon il est ignoré avec un message.
- Phase 3.5 : barre de menus (File/Play/Options/View/Help) sur **sa propre ligne** sous la barre de titre (en français les 5 titres + les 3
  boutons de fenêtre ne tiennent pas sur 360 px), menus Qt Quick Controls « Basic » thémés, **dans la fenêtre** (ADR-0020). Raccourcis style
  Winamp : Z X C V B, S, R, ←/→ (±5 s), ↑/↓ (volume ±5 %), M (muet), Ctrl+O / Ctrl+Shift+O / Ctrl+T / Ctrl+M / F11 / F1 / Ctrl+Q ; liste dans
  Help ▸ Keyboard shortcuts. Infobulles (nom + raccourci) sur tous les boutons-icônes. **Muet** ajouté (`PlayerController.muted`, non persisté).
  La langue, la sortie audio et « réduire la transparence » ont quitté le banc de test pour Options / View. Vérifié par tests QML automatisés
  (`tests/qml/tst_playeractions.qml`, stubs de `Pulse.Ui`) et par captures hors écran (rendu réel : menus, sous-menus, dialogues) ;
  **non vérifié à la main dans la vraie fenêtre (KDE Wayland) : ouverture des menus à la souris, mnémoniques Alt+lettre, infobulles, raccourcis
  réellement reçus par la fenêtre**. Le rendu **FR** des menus n'a pas été vu (traductions ajoutées, non capturées).
- Phase 3.5 : pas de « Toujours au premier plan » (ignoré par KWin/Wayland, recréerait la fenêtre) ni d'entrées afficher/masquer EQ/PL/ML ni
  (modules absents : `TODO(phase 6.1)` dans `PlayerMenuBar.qml` ; « Skins… » est venu en 7.2). Touches multimédia / raccourcis globaux : 10.4.
  Le plugin `QtQuick.Controls.Basic` doit être déployé (Windows : `windeployqt` ; RPM/Flatpak : `qt6-qtdeclarative`, à noter en 11.3).
- Phase 1.4 : fichier de préférences corrompu → renommé en `pulse.ini.bad` et réinitialisé (QSettings refuse sinon de réécrire).
- Phase 1.4 : langue / transparence / id de skin / sortie / compteur / volume / balance sont persistés ; EQ, disposition… le seront par leurs étapes (via `Settings`).
- Contenu de `Main.qml` = diagnostic temporaire (backend, flou, thème, langue, transparence + **banc de test audio** des 2.1-2.3 :
  Ouvrir… (multi-sélection)/Préc./Lecture/Stop/Suiv./±10 s/Aléatoire/Répéter/volume/balance/sortie audio en liens texte). Remplacé par l'UI de l'étape 3.
- Phase 2.1 : formats limités à **WAV / FLAC / MP3** (décodeurs intégrés à miniaudio) ; le reste (Ogg, Opus, AAC…) = phase 2.2.
  La durée MP3 sans en-tête de longueur est calculée au chargement (peut coûter quelques dizaines de ms sur un gros fichier).
- Phase 2.1 : `load()` ouvre le fichier sur le thread UI (bloquant brièvement) ; à déplacer en asynchrone si besoin (réseau).
- Phase 2.1 : ouverture par ligne de commande = 5.2. (Volume/balance : persistés depuis la 3.3.)
- Phase 2.1 : le périphérique reste ouvert (silencieux) tant qu'un fichier est chargé.
- Phase 2.1 : vcpkg sans `builtin-baseline` (à figer en phase 11.2) : le paquet Windows dépend des versions de vcpkg du runner du jour.
- CI : `Qt6LinguistTools` est fourni par `install-qt-action` (vérifié : le CI compile les traductions).
- Le `.ts` est maintenu avec `lupdate` ; l'éditeur VS Code le prend pour du TypeScript et affiche de fausses erreurs (ignorer).

- Phase 8.1 : base **SQLite via Qt Sql** (pilote `QSQLITE`, aucune dépendance nouvelle ; `Qt6::Sql` ajouté à `find_package`). Nouvelle bibliothèque `pulse_library` (`src/library/`) : `LibrarySchema` (migrations, v1 = `folders`, `tracks`, `play_history`
  + 8 index) et `LibraryDatabase` (ouverture, WAL, clés étrangères, migrations atomiques, récupération d'un fichier endommagé en `.bad`, refus d'une base plus récente). **Pas encore branchée dans l'appli** (`main.cpp` inchangé) : le premier
  consommateur est le scanner (8.2). Fichier : `~/.local/share/pulse/library.db` (`%LOCALAPPDATA%\PULSE\library.db`). Décisions : ADR-0035.
- Phase 8.1 : vérifié par `test_librarydatabase` (23 cas, 30 exécutions de suite sans échec, dont une course de 2 threads sur la même base neuve) et la suite complète (43 tests). **Non vérifié** : Windows (pilote `qsqlite` à déployer, `windeployqt`) ;
  la charge à 50 000 pistes (8.5) ; la version SQLite embarquée par Qt sur Windows (FTS5 requis en 8.4 : à vérifier alors).
- Phase 8.1 : **consigne pour 8.2** — un tag inconnu se lie par `""` (jamais une `QString` nulle : elle devient `NULL` et les colonnes `NOT NULL` refusent la ligne) et `0` pour les nombres.

- Phase 8.2 : **scanner de dossiers incrémental** dans `pulse_library` (`FolderScan`, `LibraryFolders`, `LibraryScanner`), tags lus par `pulse_metadata`, écrits dans `tracks`. Thread de fond à basse priorité avec sa propre connexion (WAL).
  Un fichier dont taille + date de modification n'ont pas changé n'est **pas relu** ; un fichier changé est relu et sa ligne mise à jour (id, `added_at`, compteur et historique conservés) ; un fichier disparu est marqué `missing` (pas supprimé), le marquage
  est levé s'il revient ; rien n'est marqué si le scan est annulé ou si le dossier racine est illisible. Dossiers qui se chevauchent : un sous-dossier d'un dossier déjà suivi est refusé (`Covered`), un dossier parent absorbe les enfants (pistes et historique conservés). Décisions : ADR-0036.
- Phase 8.2 : vérifié par `test_libraryscan` (20 cas ; 10 exécutions de suite sans échec ; propre sous ASan + UBSan, sans fuite) et la suite complète (44 tests). 5 000 fichiers WAV : 1er scan 74 ms, 2e scan (rien de changé) 20 ms (disque en mémoire, fichiers minuscules : ordre de grandeur, pas une mesure réaliste ; la charge à 50 000 pistes = 8.5).
  **ThreadSanitizer** : 11 alertes, toutes aux points de passage entre threads (charge utile d'un événement en file, destruction après `QThread::wait`), invisibles pour TSan car le Qt du système n'est pas instrumenté ; **pas de TSan propre**, jugées faux positifs sur la base de ces piles.
- Phase 8.2 : **pas encore branché dans l'appli** (`main.cpp` inchangé, aucune UI) : le premier consommateur est le module Bibliothèque (8.3), qui crée le `LibraryScanner`, ajoute/retire les dossiers et recharge ses vues sur `libraryChanged()`. Non vérifié : Windows (liens symboliques, chemins insensibles à la casse, `qsqlite`), disque lent / réseau.
- Phase 8.2 : limites connues : un fichier au format reconnu par l'extension mais illisible (`unreadable`) n'entre pas dans la bibliothèque (et est relu à chaque scan) ; la surveillance en continu, la purge des fichiers `missing` et les doublons sont en 8.5 ; pas de lecture des pochettes (9.1).

- Phase 8.3 : **module Bibliothèque** (`qml/LibraryModule.qml`, `LibraryPane.qml`) + `LibraryController` (singleton QML `Library`, `src/ui/`) + `LibraryModels` + `LibraryQuery` (`pulse_library`). Quatrième module empilé (**masqué par défaut**, Alt+L, bouton ML du lecteur,
  Affichage ▸ Bibliothèque, fenêtre propre en mode séparé). Disposition : Sources (Toute la musique + un dossier par entrée) · Artiste · Album en haut, tableau de pistes (Titre / Artiste / Album / Durée) dessous, boutons Lire / Ajouter à la playlist ; barre d'outils
  Ajouter un dossier / Réanalyser (Arrêter pendant un scan) / Retirer (avec confirmation). Le scanner (8.2) est branché dans `main` et rescanne les dossiers suivis à chaque démarrage. Décisions : ADR-0037.
- Phase 8.3 : vérifié par `test_libraryquery` (11 cas ; 20 000 pistes : tableau ≈ 45 ms, listes ≈ 15 ms), `test_librarycontroller` (10 cas, scan réel + lecture dans un vrai lecteur sans sortie audio), `tst_librarymodule.qml` (22 cas), `test_settings` (+1) et la suite complète (**47 tests**,
  6 exécutions consécutives de `test_librarycontroller` sans échec) ; **ASan + UBSan propres** (sans fuite) sur `test_libraryquery`, `test_librarycontroller`, `test_libraryscan` ; et l'application réelle lancée hors écran (dossier de 5 fichiers étiquetés : listes, sélection, lecture,
  fenêtre séparée, retour à la pile). **Non vérifié** : Windows (`qsqlite`, tri `QCollator` sans ICU), l'aspect sur un vrai bureau (captures hors écran seulement), le glisser-déposer des pistes vers la playlist (non fait), 50 000 pistes (8.5).
- Phase 8.3 : limites connues : la pile complète (lecteur + EQ + playlist + bibliothèque) dépasse la hauteur d'un écran 1080p : masquer ou enrouler des modules ; un double-clic joue la piste seule (pas « toute la liste à partir d'elle ») ; pas de recherche (8.4), pas de vues récents / plus écoutés / historique (8.4), pas
  d'indication des fichiers manquants ni de surveillance en continu (8.5) ; les pistes ne sont pas encore comptées à la lecture (`play_count` reste 0 : c'est 8.4) ; les chaînes d'état venant de C++ (`LibraryController::tr`) ne sont traduites que pour « pas de dossier de données ».
- Phase 8.3 : un clic sur *Annuler* / *Retirer* de la boîte de confirmation produit, **dans le banc de test QML seulement**, un clic parasite sur la ligne du tableau située dessous (artefact d'un `mouseClick` sur un popup modal hors écran ; non observé dans l'appli, mais à confirmer à la main).
- Phase 8.4 : **recherche instantanée** (index plein texte FTS5, migration 2 : table `tracks_fts` sans contenu, tokenizer `unicode61 remove_diacritics 2`, index de préfixes, triggers sur `tracks` : le scanner n'en sait rien ; une base de la 8.3 est indexée à la mise à jour) et **vues intelligentes** (*Ajouts récents*, *Plus écoutées*, *Jamais écoutées*, *Historique*)
  dans la liste Sources, après les dossiers. Dans `qml/LibraryModule.qml` : une boîte de recherche entre les volets et le tableau (Ctrl+F ; dans la boîte : Entrée lit ce qui est listé, ↓ va au tableau, Échap efface puis quitte) et une colonne en plus selon la vue (date d'ajout / nombre d'écoutes / dernière écoute).
  Les mots tapés (tous requis, début de mot, sans accents ni casse : « emile » trouve « Émile », « que bohe » trouve « Queen — Bohemian Rhapsody ») réduisent **les trois listes et le tableau**, dans la source ou la vue choisie, 150 ms après la dernière frappe ; effacer la boîte rétablit tout aussitôt.
  **Comptage des lectures** : `LibraryController` écoute le lecteur ; une piste de la bibliothèque est comptée quand elle a été *écoutée* la moitié de sa durée (4 min au plus ; 30 s si la durée est inconnue) : `play_count`, `last_played_at` et une ligne de `play_history`, en une transaction. Décisions : ADR-0038.
- Phase 8.4 : vérifié par `test_librarysearch` (29 cas : expression de recherche, accents / casse / préfixes, index suivi des modifications, suppressions et du `ON DELETE CASCADE`, mise à jour d'une base de schéma 1, vues et leurs égalités, comptage, règle de `PlayTracker`, vitesse), `test_librarycontroller` (17 cas, dont recherche avec délai, vues, **lecture réelle d'une piste de 1 s sur le lecteur à sortie nulle comptée une seule fois**,
  piste quittée tôt / en pause non comptée), `tst_librarymodule.qml` (33 cas), `test_librarydatabase` / suite complète (**48 tests**, tous verts ; 5 exécutions consécutives de `test_librarycontroller` sans échec) ; **ASan + UBSan propres** (sans fuite) sur `test_librarysearch`, `test_libraryquery`, `test_librarydatabase`, `test_librarycontroller`, `test_libraryscan` ;
  et l'application réelle lancée hors écran (6 fichiers FLAC étiquetés, base neuve) : recherche « emile » / « que » / « queen opera love » / « naive » / « zzz », les quatre vues, une piste lue puis vue dans *Historique* et *Plus écoutées* et retirée de *Jamais écoutées*. Mesures (20 000 pistes, `test_librarysearch`) : recherche avec les trois listes 16–24 ms, pire cas (une lettre, tout correspond) 53–84 ms : la lecture synchrone du 8.3 est conservée.
  **Non vérifié** : Windows (`qsqlite` doit être compilé avec FTS5 — sinon la migration 2 échoue et la bibliothèque se déclare indisponible avec ce message ; à vérifier avec `windeployqt`, comme noté en 8.1) ; l'aspect et la frappe réelle au clavier dans la boîte avec le vrai contrôleur (le banc QML tape dans la boîte contre un faux `Library`, l'appli hors écran a reçu le texte par la propriété) ; la langue de format des dates (la locale du système, pas celle de l'interface) ; 50 000 pistes (8.5).
- Phase 8.4 : limites connues : les lettres qui ne sont pas des lettres accentuées (ø, ß, æ, ł) ne sont pas ramenées à leur forme simple ; une piste sans titre est cherchée par son chemin complet (les noms de dossiers la trouvent) ; la recherche ne se souvient pas d'un artiste / album choisi qui disparaît le temps de la frappe (retour à « tous ») ;
  *Ajouts récents*, *Plus écoutées* et *Historique* gardent les 200 premières pistes (`kViewLimit`) ; *Historique* liste chaque piste une fois, à sa dernière écoute (les lignes de `play_history` sont écrites, pas encore affichées) ; les nombres à côté des vues ne tiennent pas compte de la recherche ; après un premier scan, *Ajouts récents* = les 200 derniers fichiers lus ;
  l'écriture d'une lecture se fait sur le thread de l'interface (quelques lignes ; au pire attend le scanner, délai d'attente 5 s) ; Ctrl+F n'est pas dans la fenêtre des raccourcis (il est propre au module) ; le module est **plus haut de 60 px** qu'en 8.3 (boîte de recherche + volets de 140 px pour voir les six lignes de Sources) : la pile complète dépasse encore davantage un écran 1080p (masquer / enrouler des modules).
- Phase 8.4 (hauteur) : le **bloc de diagnostic du bas de `Main.qml` est supprimé** (moteur / flou, thème, « Aucun fichier chargé » / temps / nom de fichier, tags et débit en double de l'afficheur, liens Barres / FFT / Lissage). Les réglages du spectre sont dans **Options ▸ Spectrum ▸ Bars / FFT size / Smoothing**
  (mêmes valeurs qu'avant ; **toujours non mémorisés** d'un lancement à l'autre, comme avant). Ce que ce bloc montrait d'utile n'est pas perdu : une **erreur de lecture** et l'avertissement « sortie audio enregistrée introuvable » s'affichent dans la ligne d'info de l'afficheur du lecteur (en couleur d'accent).
  La hauteur de base de la fenêtre passe de **600 / 560 à 274 px** (`baseHeight` : barre de titre + menu + lecteur + marge ; plus de blanc sous les modules) : −326 px. Une hauteur plus grande mémorisée par une version précédente est ramenée au contenu au lancement (`fitHeight()` ; la pile n'étire rien, le surplus n'était que du blanc) :
  vérifié hors écran (placement mémorisé à 1096 px → 770 px = 274 + égaliseur + playlist, et réécrit). Mesuré : 274 + 496 (égaliseur + playlist) = 770 px sans la bibliothèque ; **la hauteur avec la bibliothèque est à vérifier à la main** sur votre écran. Non vérifié : le menu Options ▸ Spectrum au clic (il se charge sans erreur, les valeurs viennent de `Spectrum`).

- Phase 8.5 : **surveillance des dossiers** (`FolderWatcher`, `QFileSystemWatcher` sur les dossiers que le dernier scan a parcourus ; un dossier calme depuis 2 s — ou 30 s au plus sous un flot continu — est rescanné ; le scan réarme la surveillance avec ses nouveaux sous-dossiers). Interrupteur **Options ▸ Surveiller les dossiers de la bibliothèque** (`Settings.libraryWatch`, activé par défaut, clé `library/watch` ; le réactiver rescanne tout). La surveillance entend un fichier créé / supprimé / déplacé **dans** un dossier, pas un fichier réécrit sur place (pris au prochain scan : démarrage, « Réanalyser », ou tout autre changement du dossier). Limite du système (`max_user_watches`) : `Library.watchLimited`, la partie non surveillée n'est vue que par un rescan.
  **Fichiers manquants visibles** : entrée *Fichiers manquants* dans Sources (seulement quand il y en a), colonne **Emplacement** (chemin, élidé à gauche) à la place de la colonne Album, Lire / Ajouter désactivés, bouton **Oublier** (avec confirmation) qui supprime les lignes manquantes choisies (ou toutes) avec leurs écoutes. **Fichier déplacé ou renommé = historique conservé** (`adoptMovedFiles` : même taille, même durée, mêmes titre / artiste / album, appariement sans ambiguïté, piste vivante jamais écoutée) ; conséquence assumée : **une copie supprimée est absorbée par la copie restante**. **Doublons** : entrée *Doublons* (toujours là), pistes de même titre et artiste (sans casse) à 2 s de durée près, copies côte à côte avec leur emplacement ; migration 3 = index `(title, artist)`. Aucune action sur les doublons (pas de suppression de fichiers). Décisions : ADR-0039.
- Phase 8.5 : vérifié par `test_librarywatch` (18 cas, vrais fichiers et vrai inotify), `test_librarycontroller` (21 : +4 — fichier qui arrive, surveillance coupée / rétablie, fichier qui part → Manquants → Oublier, doublons), `tst_librarymodule.qml` (+6), `test_settings` (+1), suite complète (**50 tests**, tous verts ; `test_librarycontroller` et `test_librarywatch` 5 fois de suite sans échec), **ASan + UBSan propres** (sans fuite) sur `test_librarywatch`, `test_libraryscan`, `test_libraryquery`, `test_librarysearch`, `test_librarydatabase`, `test_librarycontroller`, `test_settings` et `test_libraryload` (5 000 pistes) ; et l'application réelle lancée hors écran avec une bibliothèque jetable (XDG isolé) : un fichier ajouté puis un fichier supprimé dehors sont vus sans « Réanalyser », l'entrée *Fichiers manquants* apparaît puis disparaît après *Oublier*, la vue *Doublons* liste les copies avec leur chemin, surveillance coupée → fichier ajouté non vu, rétablie → vu ; réglage écrit dans `pulse.ini` (`[library] watch=true`).
- Phase 8.5 : **test de charge à 50 500 fichiers** (`test_libraryload`, ~8 s, étiquette `load` : `ctest -LE load` l'écarte ; `PULSE_LOAD_TRACKS=<n>` change la taille) — vrais WAV étiquetés (RIFF INFO) écrits dans `/tmp`, build de debug de notre code (Qt de la distribution), machine à 24 cœurs, **fichiers minuscules en cache : les temps de disque réels (1er scan, disque lent / réseau) ne sont pas mesurés**. Mesures : écriture des fichiers 0,5 s ; **1er scan 4,0 s** ; scan sans changement 0,64 s ; 8 002 dossiers surveillés (limite 276 128) ;
  lecture : dossiers + comptes de vues 25 ms (4 ms sans les doublons) · artistes 17 ms · albums 25 ms · **tableau complet trié 144 ms** · recherche de quelques mots 1 ms · un mot sur 1 piste sur 7 33 ms · **une lettre qui correspond à tout 150 ms** · vues Ajouts récents 8 ms / Jamais écoutées 145 ms / Doublons 22 ms ; **côté contrôleur** : choisir une source (3 listes + tableau) **196 ms**, choisir Doublons 65 ms ; **une écoute enregistrée 9 ms** ;
  surveillance : fichier ajouté → listé 1,2 s (dont 0,3 s de calme du test), fichier retiré → disparu 0,9 s, **500 fichiers déplacés → lignes rejointes 0,95 s, écoutes conservées**. Conclusion : la lecture reste **synchrone** sur le fil de l'interface (ADR-0037 / 0038 : « le test de 8.5 tranche »), le pire cas (~200 ms) est celui d'une lettre qui correspond à toute la bibliothèque.
- Phase 8.5 : **non vérifié** : **Windows** (`qsqlite` avec FTS5 — le job `windows-2022` du CI exécute `test_librarysearch` et `test_librarywatch` : leur premier passage tranchera, ainsi que `ReadDirectoryChangesW` via `QFileSystemWatcher` et la limite de surveillance) ; macOS non visé ; l'aspect sur un vrai bureau et la sensation des ~200 ms au clic sur 50 000 pistes ; un disque lent / réseau (la surveillance sur un partage réseau peut ne rien entendre : « Réanalyser ») ; la copie d'un très gros fichier en cours de surveillance (le scan attend 2 s de calme, 30 s au plus ; un fichier lu à moitié est relu quand son dossier bouge de nouveau).
- Phase 8.5 : limites connues : la liste Sources défile (8 lignes sur 6 visibles : hauteur du module inchangée) ; pas d'infobulle du chemin complet dans la colonne Emplacement ; le repli de casse des doublons est celui de SQLite (ASCII) ; une piste sans titre n'est jamais un doublon ; un dossier racine absent / débranché n'est pas surveillé (rien n'est marqué manquant : ADR-0036) ; un fichier réécrit sur place sans toucher son dossier n'est pas vu avant le prochain scan ; le test de charge écrit ~50 Mo dans `/tmp`.

- Phase 9.1 : **pochettes** — `pulse_metadata::readEmbeddedCover` (TagLib `complexProperties("PICTURE")`, « Front Cover » sinon la première image), `pulse_cover` (`CoverStore` : cherche l'image des tags, puis `cover` / `folder` / `front` / `album` / `albumart` en `jpg` / `jpeg` / `png` / `webp` / `bmp` à côté du fichier ; miniature ≤ 320 px, jamais agrandie, mise en cache dans `~/.cache/pulse/covers` sous le nom du hachage du contenu, donc **un album = une miniature** ; un index `index.bin` se souvient de ce qui a été trouvé, y compris « pas de pochette » ; cache borné à 256 Mo, élagué au démarrage),
  `CoverImageProvider` (`image://pulse-cover/<chemin en base64url>`, **pool de 2 fils à lui**, `Covers.url(path)` côté QML). Rien n'est lu au scan : une ligne affichée demande sa pochette (une lecture de tags, une fois). Module **Album Art** (`albumart`, **masqué par défaut**, Alt+A, bouton « image » du lecteur, Affichage ▸ Pochette) : **panneau de 220 px à droite de la pile** (pas dessous : la fenêtre s'élargit de 220 px, elle ne s'allonge pas ; elle ne grandit en hauteur que si le panneau — 349 px — dépasse la pile : lecteur seul 274 → 349 px, avec la playlist 544 px comme sans panneau) : pochette carrée entière, titre / artiste / album dessous, cadre vide « Aucune pochette trouvée » sinon. Fenêtre propre en mode séparé (disposition horizontale, il s'y agrandit).
  **Miniatures de 18 px** dans les lignes de la playlist et du tableau de la bibliothèque (colonne Titre décalée de 24 px ; pas dans la vue *Fichiers manquants*). Décisions : ADR-0040.
- Phase 9.1 : vérifié par `test_cover` (50 cas : cinq formats, ordre des sources, changements vus plus tard, 8 images refusées dont une PNG valide de 41 mégapixels, 7 index trafiqués, 4 fils), `test_coverprovider` (14), `test_settings` (+1), `tst_albumartmodule.qml` (12), `tst_playlistmodule.qml` / `tst_librarymodule.qml` (+1 chacun), suite complète (**52 tests** hors test de charge, tous verts) ; **ASan + UBSan propres** (sans fuite, 3 exécutions) sur `test_cover`, `test_coverprovider`, `test_settings`, `test_metadata` ; et l'application réelle lancée hors écran (bibliothèque jetable, XDG isolé : une piste à pochette intégrée, deux avec la même, une avec `cover.jpg` paysage 800 × 500, une sans) : miniatures dans la playlist et la bibliothèque, module Album Art qui suit la piste (pochette paysage entière, cadre vide pour la piste sans pochette), module roulé = 26 px, largeur 520 → 740 px à l'affichage du panneau (et retour au masquage, après un passage par le mini-lecteur), hauteurs 274 / 349 / 544 px selon la pile, **deux fichiers de miniature seulement** sur le disque, aucun avertissement QML.
  Deux défauts trouvés en chemin et corrigés : le décodage base64 de Qt ignore silencieusement les caractères invalides (un identifiant bidon donnait un chemin : décodage strict, testé) ; une réponse en erreur pour « pas de pochette » faisait journaliser un avertissement par ligne (réponse 1 × 1 transparente à la place).
- Phase 9.1 : **non vérifié** : **Windows** (modules d'images `qjpeg` / `qwebp` à déployer avec `windeployqt` — sans le greffon JPEG les miniatures sont écrites en PNG, sans lui `cover.jpg` n'est pas lisible ; TagLib ≥ 2.0 via vcpkg ; chemin du cache) ; l'aspect sur un vrai bureau (captures hors écran seulement) ; la fluidité du défilement d'une grande bibliothèque dont aucune pochette n'est encore en cache (lecture des tags de chaque ligne affichée, sur un disque lent / réseau) ; ThreadSanitizer (le Qt du système n'est pas instrumenté, voir 8.2) ; la hauteur de la pile complète à la main.
- Phase 9.1 : limites connues : pas de pochette dans le volet *Album* de la bibliothèque (seulement par piste) ; pas d'option pour couper les miniatures ; une pochette réécrite sur place sans que le fichier audio ni son dossier ne change n'est pas revue ; une pochette intégrée corrompue retombe sur l'image du dossier, sans message  ; l'index n'est écrit qu'au plus toutes les 10 s : un plantage en perd les dernières entrées (les miniatures restent, les tags sont relus) ; la pile complète (lecteur + EQ + playlist + bibliothèque) reste haute (~1 200 px) : masquer ou enrouler des modules ; la fenêtre est plus large de 220 px avec le panneau (largeur minimale 580 px) : sur un écran étroit, le masquer ; le panneau ne se glisse plus dans la pile (pas de réordonnancement).

- Phase 9.2 : **paroles locales** — `pulse_metadata::readEmbeddedLyrics` (SYLT en millisecondes des MP3 / FLAC / WAV / AIFF ; texte USLT / `LYRICS` / `UNSYNCEDLYRICS` / `©lyr` / `WM/Lyrics` par la propriété générique de TagLib), `pulse_lyrics` (`findLyrics` : **six étapes**, synchronisées avant brutes, fichier voisin avant tags — `.lrc` à stamps, SYLT, texte de tag qui est du LRC, `.lrc` sans stamps, `.txt`, texte de tag ; lecteur LRC tolérant : `[mm:ss]` à `[mm:ss.xxx]`, plusieurs stamps par ligne, `[offset:]`, balises d'info ignorées, mots `<mm:ss.xx>` écartés, lignes vides = pauses ; encodage : BOM, UTF-8 strict, sinon Windows-1252 ; fichiers réguliers ≤ 1 Mio, 5 000 lignes),
  `LyricsController` (`Lyrics` côté QML : suit le lecteur, lit **sur un fil à lui et seulement tant que le module est affiché et déroulé**, `activeLine` suit la position, `seekToLine`, `reload`). Module **Lyrics** (`lyrics`, **masqué par défaut**, Alt+Y, Affichage ▸ Paroles / Enrouler les paroles, bouton `align-center` du lecteur) : **dans la colonne de droite, sous la pochette** (ADR-0042 : elle prend toute la hauteur laissée libre, la fenêtre ne grandit que si la colonne ne tient pas dans la pile — lecteur seul + pochette + paroles : 542 px ; colonne de 280 px de large ; le cadre de la pochette est à la hauteur de celui de l'afficheur ; la pochette plafonne à 200 px), fenêtre propre en mode séparé (étirable) ; liste centrée sur la ligne chantée (accent, un peu plus grande), clic sur une ligne = lecture à partir de là, texte brut qui défile, pied « Synchronisées · fichier .lrc » / « Texte brut · tags », « Aucune parole trouvée » + où elles sont cherchées. Décisions : ADR-0041.
- Phase 9.2 : vérifié par `test_lyrics` (52 cas : formats de stamps, offset, mots, bornes, encodages, SYLT / USLT d'un MP3, paroles de flac / ogg / opus / m4a / wma écrites puis relues, 150 copies abîmées, ordre des six sources, dossier et FIFO nommés `song.lrc` / `song.txt`, nom plein de `[ ] * ?`), `test_lyricscontroller` (15 : lecteur réel à sortie nulle, rien de lu sans vue, vraies recherches de position, réponses périmées ×20, détruit en cours de lecture ×20), `tst_lyricsmodule.qml` (16), `test_settings` (+1, ordre des modules à 5), suite complète (**55 tests** hors test de charge, tous verts) ; **ASan + UBSan propres** (sans fuite, 3 exécutions) sur `test_lyrics`, `test_lyricscontroller`, `test_settings`, `test_metadata` ;
  et l'application réelle lancée hors écran (XDG isolé : FLAC de 40 s avec un `.lrc` de 30 lignes, une piste sans paroles, une avec `.txt`) : ligne active suivie (accent, centrée), saut par `seekToLine`, états brut / vide, retour en haut au changement de piste, cinq dispositions mesurées (tout affiché 1 218 px ; lecteur + pochette + paroles 542 ; paroles seules 274 ; pochette seule 342 ; paroles enroulées), cadre de la pochette à 70 px = cadre de l'afficheur, éteint (rien de lu) en mini-lecteur, aucun avertissement QML nouveau.
  Trouvé en chemin : `positionViewAtBeginning` laissait la liste décalée après un long défilement (corrigé par `positionViewAtIndex(0, Beginning)` une fois les lignes en place).
- Phase 9.2 : **non vérifié** : **Windows** (TagLib 2 de vcpkg pour SYLT / `LYRICS` ; chemins `.lrc` / `.txt` avec accents ; casse des extensions) ; l'aspect sur un vrai bureau et le défilement animé (la hauteur de la pile complète reste ~1 200 px avec équaliseur + playlist + bibliothèque, mais les paroles n'y ajoutent plus rien) ; des `.lrc` / étiquettes réels de toute provenance (les essais sont des fichiers écrits par les tests) ; le clic souris sur une ligne dans l'appli réelle (testé en QML contre une doublure, et `seekToLine` en C++ — pas le geste de bout en bout) ; ThreadSanitizer (voir 8.2).
- Phase 9.2 : limites connues : pas de karaoké mot à mot (le LRC « enhanced » est lu, les temps des mots écartés) ; SYLT comptés en trames MPEG ignorés ; `.lrc` / `.txt` trouvés par nom exact (`Song.LRC` oui, `song (paroles).lrc` non) ; un `.lrc` modifié pendant la lecture n'est vu qu'au changement de piste, à `reload()` ou en masquant / réaffichant le module ; pas de paroles dans la bibliothèque (recherche, colonnes) ; pas de décalage manuel de synchronisation ; la colonne de droite élargit la fenêtre de 280 px (sans élargir le lecteur) ; largeur minimale du lecteur relevée à 584 px avec le thème par défaut (les boutons se chevauchaient à 520 px depuis le bouton Paroles).

- Phase 9.3 : **recherche en ligne, opt-in** (ADR-0043) — **désactivée par défaut**, deux interrupteurs séparés (`Settings.onlineLyrics` / `onlineCovers`, `online/lyrics` / `online/covers`, tout ce qui n'est pas un `true` net se lit « off »), activés seulement dans **Options ▸ Recherche en ligne**, avec une **boîte de consentement** qui dit ce qui part, vers qui, quand (seul « Activer » écrit le réglage). `pulse_online` (Qt Network) : `OnlineLookup` (URLs + lecture des réponses), `OnlineCache` (JSON sur disque : trouvé = gardé, « rien » = 7 j paroles / 30 j pochettes, un échec n'est jamais gardé), `OnlineClient` (**le seul code qui parle au réseau**, objet réseau créé à la première requête ; 15 s, taille bornée à l'arrivée, redirections ≤ 5 sans repli http, pas de cookie, `User-Agent` + `Accept-Language: *` seuls ; MusicBrainz espacé de 1,1 s).
  **Paroles** : LRCLIB, `/api/search?track_name&artist_name` (titre + artiste seulement) ; pris seulement si **même titre et même artiste** et durée à ±3 s, synchronisées d'abord ; `LyricsController` : d'abord les six étapes locales, puis (rien trouvé) le cache, puis la requête **après 800 ms sans changer de piste** ; états « Recherche en ligne… » / « Introuvables en ligne aussi » / « injoignable » / « il faut un titre et un artiste » ; pied « Synchronisées · en ligne (LRCLIB) ». **Pochettes** : MusicBrainz (album + artiste de l'album) puis Cover Art Archive `front-500` ; `OnlineCoverController` (`OnlineCover`), **seulement pour la piste du module Album Art** (jamais les miniatures des listes) ; miniature décodée hors du fil de l'UI et rangée dans le cache des pochettes ; `CoverImage.fallback` (la pochette du fichier gagne toujours). Rien n'est jamais écrit dans les fichiers ou dossiers de l'utilisateur.
- Phase 9.3 : vérifié par `test_online` (41 : requêtes, lecture des réponses, cache, client contre un serveur web local — aucun test ne touche Internet), `test_onlinecontrollers` (26), `test_settings` (+1), QML (`tst_onlineconsentdialog` 4, `tst_playeractions` +2, `tst_lyricsmodule` +4, `tst_albumartmodule` +4), suite complète (**58 tests** hors test de charge, tous verts), **ASan + UBSan propres ×3** (`test_online`, `test_onlinecontrollers`, `test_settings`, `test_cover`), clang-format propre sur tout `src` / `tests` (au passage : un commentaire de 9.2 dans `main.cpp` dépassait 100 colonnes) ;
  **et la vraie appli hors écran** contre un faux serveur local (patch de test retiré) : piste étiquetée → 4 requêtes (recherche, release, couverture, image), pochette et paroles synchronisées affichées, « en ligne (LRCLIB) » au pied ; piste sans étiquettes → **aucune** requête, « pas d'étiquette d'album » ; interrupteurs coupés → aucune requête, la pochette et les paroles en ligne disparaissent ; en-têtes reçus : `User-Agent` et `Accept-Language: *`, pas de cookie.
  Trouvé en chemin par les tests : Qt ajoute tout seul `Accept-Language` d'après la langue de l'utilisateur (fixé à `*`) ; une première version de l'espacement MusicBrainz laissait partir trois recherches simultanées d'un coup (file de créneaux).
- Phase 9.3 : **non vérifié** : **les vrais services** (LRCLIB, MusicBrainz, Cover Art Archive : aucune requête réelle n'a été envoyée — le format des réponses est celui de leur documentation publique, reproduit par le faux serveur ; à essayer à la main) ; **Windows** (Qt6Network et son greffon TLS dans le paquet : `Qt6Network.dll` ajoutée aux fichiers exigés par `windows-package.yml`, le greffon TLS n'est pas vérifié) ; l'aspect de la boîte de consentement sur un vrai bureau (testée en QML et vue seulement dans la vraie appli par les états, pas la boîte) ; ThreadSanitizer.
- Phase 9.3 : limites connues : pas de bouton « chercher maintenant » ni de choix entre plusieurs réponses (automatique et strict) ; pas de pochette en ligne dans les listes / la bibliothèque (une pochette déjà récupérée reste dans le cache et pourra servir à MPRIS en 10.2 sans nouvelle requête) ; pas de commande « vider le cache en ligne » (supprimer le dossier) ; une piste instrumentale n'est pas distinguée de « rien » ; le `User-Agent` contient l'URL du dépôt GitHub du projet (`kProjectUrl` dans `OnlineLookup.cpp` : à changer si le dépôt déménage) ; si ce qui est envoyé change un jour, il faut changer la boîte de consentement et renommer le réglage (pas de re-consentement automatique).
- Phase 9.4 : **Grande horloge** et **Waveform Seeker** (ADR-0044) — deux modules de la **pile** (pleine largeur, courts, réordonnables comme l'égaliseur / la playlist / la bibliothèque), **masqués par défaut** (`Settings.bigClockVisible/Shaded`, `waveformVisible/Shaded`, `layout/…` ; ids `bigclock` / `waveform` ajoutés à `moduleOrder`, donc aussi aux fenêtres du mode séparé), View ▸ Big clock (**Alt+B**) / Waveform (**Alt+W**) + « Enrouler … » ; pas de bouton dans le lecteur (la rangée de boutons déborderait : largeur minimale 584 px déjà).
  **Grande horloge** (`BigClockModule`, 98 px + bandeau) : le compteur du lecteur en chiffres de 64 px (`DisplayFormat.clock`, mêmes règles : secondes tronquées, restant arrondi au-dessus, `--:--`), **même réglage** `showRemainingTime` (un clic ou Entrée / Espace bascule écoulé ⇄ restant, ça change aussi le compteur du lecteur) ; chiffres réduits à la largeur disponible ; grisés sans piste. **Waveform Seeker** (`WaveformModule`, ~91 px + bandeau) : toute la piste en barres miroir (2 px + 1 px), partie jouée en couleur d'accent, reste en gris ; **clic ou glisser = chercher** (la tête de lecture suit le pointeur, le saut se fait au relâchement, comme la barre de recherche), survol = heure sous le pointeur, `Accessible.Slider` (augmenter / diminuer = pas de 5 s).
  `pulse_audio::analyzeWaveform` (Qt-free) : décode le fichier de bout en bout à **8 kHz** (`openDecoder`, donc tous les formats), crête par bloc de 256 images (32 ms), puis réduit en **≤ 2 000 tranches** (max de chaque tranche, normalisé sur la plus forte ; jamais plus de tranches que de blocs) ; découpe faite sur ce qui a **réellement** été décodé (une en-tête qui ment sur la durée ne décale pas l'image) ; refuse > 4 h ; annulable entre deux lectures. `WaveformController` (singleton `Waveform`) : un fil, **seulement quand le module est affiché et déroulé** (sinon rien n'est décodé ; le masquer abandonne l'analyse en cours), réponses périmées jetées, **8 formes d'onde gardées en mémoire** (par chemin ; rien sur disque), états `idle / analysing / ready / failed`. `WaveformView` (C++, un nœud du graphe de scène, couleur unie) : deux vues superposées, la jouée rognée à la tête de lecture, donc **rien n'est redessiné pendant la lecture**.
- Phase 9.4 : vérifié par `test_waveform` (35 cas + 1 sauté hors écran : réduction en tranches — chaque bloc compté une fois pour 10 rapports blocs / tranches, normalisation, silence = 0 sans NaN ; WAV écrits par le test : 25 % puis 100 %, durée décodée, piste silencieuse, très courte, 8 kHz ; les 7 fixtures (flac / mp3 / ogg / opus / m4a / wma / ogg mono 22 kHz) ; fichier absent / dossier / vide / texte nommé `.mp3` / en-tête seul ; annulation avant et pendant sur 10 min ; mise en page des barres : largeur remplie sans chevauchement, jamais plus de barres que de crêtes, hauteurs, silence = trait de 1 px, entrées hostiles NaN / ±inf / négatives, plafond 8 000 barres pour les indices 16 bits), `test_waveformcontroller` (13 : rien sans vue, états, track qui change, réponse périmée ×10 (piste de 2 min puis courte), fichier illisible, vue masquée en cours d'analyse, cache (retour instantané, borné à 8, `reload`), même fichier rouvert, **détruit en cours d'analyse ×20**), `test_settings` (+1, ordre à 7, ancien fichier à 5 modules), QML (`tst_bigclockmodule` 10, `tst_waveformmodule` 13, `tst_playeractions` +2), suite complète (**62 tests** hors test de charge, tous verts), **ASan + UBSan propres ×3** (`test_waveform`, `test_waveformcontroller`, `test_settings`, sans fuite), clang-format propre ;
  **et la vraie appli hors écran** (XDG isolé, flac de 12 s : 20 % puis 100 %) : 375 tranches (12 s × 8 kHz / 256), première 0,20, dernière 0,99 ; fenêtre 584 × 531 = lecteur 274 + horloge 132 + forme d'onde 125 ; après `seek(9)` la tête est à 0,87 et l'horloge à 00:10 ; temps restant (même réglage) ; module enroulé → `Waveform.enabled` coupé et état `idle` ; masquer l'horloge rend ses 132 px à la fenêtre ; piste suivante → forme d'onde plate (1,00 / 1,00) ; aucun avertissement QML de ces modules.
- Phase 9.4 : **non vérifié** : **le dessin réel des barres** (le moteur logiciel de Qt, seul disponible hors écran, ne dessine pas les nœuds de géométrie : le test `viewDrawsBarsOnScreen` s'exécute et se saute hors écran — à lancer sur un vrai bureau, comme celui du spectre ; l'image grabée hors écran montre le cadre, les heures et la tête de lecture, pas les barres) ; **Windows** ; l'aspect sur un vrai bureau et le geste souris de bout en bout dans l'appli réelle (clic / glisser testés en QML) ; le temps d'analyse d'un très long fichier (≥ 1 h) sur un disque lent ou réseau ; ThreadSanitizer.
- Phase 9.4 : limites connues : la forme d'onde est la **crête** (pas le RMS : un morceau très compressé paraît plein) ; pas de cache sur disque (une piste est ré-décodée en entier à chaque lancement du programme) ; la clé du cache mémoire est le chemin (un fichier réécrit sur place n'est pas revu avant `reload()` / redémarrage) ; pas de bouton dans le lecteur pour ces deux modules (menu et raccourcis) ; ils prennent de la hauteur dans la pile (+132 / +125 px, la pile complète dépasse maintenant ~1 400 px : masquer ou enrouler) ; Big Clock : pas d'heure murale, seulement le temps de lecture ; au-delà de 4 h de lecture le Waveform Seeker dit « Pas de forme d'onde pour cette piste » ; en mode mini-lecteur les modules n'existent pas (comme les autres).
- Phase 10.1 : **icône de zone de notification** (ADR-0045) — **le tray de Qt ne marche pas pour ce programme sous Linux** (constaté en lançant la vraie appli contre un faux bureau) : `QSystemTrayIcon` exige Qt Widgets ; le `SystemTrayIcon` de Qt Labs demande l'icône au *thème de plateforme*, et le thème que PULSE force (`xdgdesktopportal`, pour les vraies boîtes de fichiers) n'en fournit **aucune** ; le thème KDE en fournit une qui construit un `QMenu` et **fait avorter** une `QGuiApplication`. Donc **Linux : l'icône est servie par PULSE lui-même** (`platform::StatusNotifierItem`, Qt D-Bus seul, ni Widgets ni API privée de Qt : `org.kde.StatusNotifierItem` + menu `com.canonical.dbusmenu`, icône en 6 tailles, appels D-Bus asynchrones, réenregistrée si le panneau redémarre) ; **Windows : le `SystemTrayIcon` de Qt Labs** (`TrayBackendWindows.qml`, chargé seulement là), derrière les mêmes propriétés que l'élément C++ `SystemTray`. Le menu (`TrayIcon.qml`) : le titre en cours (grisé), Lecture / Pause, Précédent, Suivant, Afficher / Masquer PULSE, Quitter ; clic = afficher / masquer, clic du milieu = lecture / pause ; infobulle « Artiste — Titre ».
  **La règle qui compte est en C++ et testée** (`Tray`, `TrayController`) : une fenêtre n'est cachée que si l'icône est **vraiment là** (voulue **et** zone de notification présente avec un panneau) ; si l'icône disparaît (désactivée, panneau planté, aucun panneau) la fenêtre **revient aussitôt** ; « fermer = réduire » ne s'applique que dans ce cas : **sans zone de notification, le bouton de fermeture quitte toujours** ; une session qui se ferme (`commitDataRequest`) n'est jamais refusée. Réglages (Options ▸ Zone de notification) : **icône affichée (oui par défaut)**, **fermer garde PULSE dans l'icône (non par défaut)** (`tray/icon`, `tray/closeToTray`).
- Phase 10.1 : vérifié par `test_traycontroller` (13), `test_statusnotifieritem` (16, sur un **bus de session privé** avec un faux watcher et un faux panneau : disponibilité, enregistrement seulement quand l'icône est affichée, watcher qui revient, service retiré du bus quand l'icône est masquée, propriétés, 6 tailles en ordre ARGB, menu complet par `GetLayout` / `GetGroupProperties` / `GetProperty`, `Event`, clics, révision), `test_settings` (+1), QML (`tst_trayicon` 10, `tst_traybackendwindows` 3, `tst_playeractions` +1), suite complète (**66 tests** hors test de charge, tous verts ; `test_qml_waveformmodule`, sensible à la charge, a échoué une fois sous `-j4` et passe seul, sans lien avec cette phase), **ASan + UBSan propres ×3** (`test_traycontroller`, `test_statusnotifieritem`, `test_settings`, sans fuite), clang-format propre ;
  **et la vraie appli hors écran** sur un bus de session privé contre un faux StatusNotifierWatcher + panneau (script Python) : l'élément s'enregistre sous le thème portail, 6 tailles d'icône, infobulle = la piste jouée, le menu se reconstruit quand le lecteur passe en pause / lecture, `Activate` cache puis montre la fenêtre, entrées « Masquer / Afficher PULSE » et « Pause », clic du milieu = lecture, **fermer avec « fermer garde PULSE » laisse le programme vivant, fenêtre cachée ; un clic sur l'icône la ramène ; « Quitter » termine (code 0)** ; fermer sans l'option termine ; **fermer avec l'option mais sans panneau sur le bus termine aussi**.
  Trouvé en chemin : le thème portail forcé n'a pas d'icône de tray (voir plus haut : c'est la cause de la réécriture) ; un type singleton QML constructible par défaut est instancié par `new` et son `create` est ignoré (comme pour `Theme`, le contrôleur n'a pas de constructeur par défaut) ; les types D-Bus personnalisés des signatures de slots d'adaptateur doivent être écrits avec leur espace de noms complet pour être retrouvés.
- Phase 10.1 : **non vérifié** : **Windows** (le `SystemTrayIcon` de Qt Labs : seul son chargement et son menu sont testés ici, pas l'icône du shell ; `Qt/labs/platform` à déployer par `windeployqt` : le contrôle du paquet l'exige désormais) ; **un vrai panneau** (Plasma, GNOME + AppIndicator, Xfce : seul un faux panneau a parlé à l'icône — clic gauche, clic du milieu, ouverture du menu par un clic droit, rendu de l'icône et de l'infobulle à regarder à la main) ; le **mode séparé** (X11 / Windows) : les fenêtres des modules suivent le masquage par leur liaison `shown`, essayé seulement en lecture de code ; la fermeture de session sous Wayland (le compositeur qui demande aux fenêtres de se fermer est vu comme un clic sur « fermer » : avec l'option, la fenêtre se cache au lieu de quitter ; la session, elle, tue les applications) ; ThreadSanitizer.
- Phase 10.1 : limites connues : pas de « réduire dans le tray » (seulement la fermeture) ; pas de démarrage caché ; pas de notification de changement de piste ni de défilement de la molette sur l'icône pour le volume (10.4) ; l'icône ne suit pas la couleur du thème du panneau (une icône colorée, lisible clair / foncé) ; l'icône d'application est dessinée par `resources/icons/app/make_icon.py` (à redessiner avant le paquet 11.3) ; `Tray` ne cache que la fenêtre principale et celles des modules, pas une boîte de dialogue ouverte ; après un redémarrage du panneau l'icône revient d'elle-même, la fenêtre cachée est montrée d'abord (pas de re-masquage automatique).


## Prochaine action
Valider la phase 10.1 : `cmake --build build/debug && ctest --test-dir build/debug -LE load` (66 tests ; nouveaux : `test_traycontroller`, `test_statusnotifieritem`, `test_qml_trayicon`, `test_qml_traybackendwindows`). **Aucune migration** ; deux réglages nouveaux (`tray/icon` = vrai, `tray/closeToTray` = faux). Nouvelle dépendance de build sous Linux : **Qt D-Bus** (`Qt6DBus`, déjà dans `qt6-qtbase-devel`).
À la main, sous KDE Plasma (là où se voit le vrai panneau) : lancer PULSE avec de la musique :
**icône** — elle apparaît dans la zone de notification (violet / cyan, ligne d'impulsion blanche) ; l'infobulle dit « Artiste — Titre » ; **clic gauche** = la fenêtre se cache, un second clic la ramène devant ; **clic du milieu** = lecture / pause ; **clic droit** = le menu (titre grisé, Pause ⇄ Lecture, Précédent, Suivant, Masquer ⇄ Afficher PULSE, Quitter) qui suit l'état du lecteur ;
**Options ▸ Zone de notification ▸ Fermer la fenêtre garde PULSE dans l'icône** — la croix (et Alt+F4) cache la fenêtre, la musique continue, un clic sur l'icône la ramène, « Quitter » (menu de l'icône ou Fichier ▸ Quitter) ferme vraiment ; **sans** l'option, la croix quitte comme avant ; **Afficher l'icône** décoché : l'icône disparaît (et la fenêtre revient si elle était cachée) ;
**panneau** — redémarrer Plasma (`kquitapp6 plasmashell; plasmashell &` — ou `systemctl --user restart plasma-plasmashell`) : l'icône revient seule ; avec la fenêtre cachée, elle est montrée quand le panneau disparaît ;
**mode séparé** (X11 / XWayland seulement) : cacher via l'icône cache aussi les fenêtres des modules, et elles reviennent à leur place.
**Surtout à regarder** : le clic droit (menu du panneau) et le clic gauche sur un vrai Plasma, et le redémarrage du panneau.
Ensuite : **10.2** (MPRIS2 : le même Qt D-Bus ; la pochette en ligne déjà en cache, `OnlineCache::cover` + `CoverStore::pathOfThumbnail`, peut servir sans nouvelle requête).
