# PROMPT — Développement de l'application desktop « PULSE »

> À coller tel quel dans l'agent de « vibe coding » (Roo Code, Cursor, Claude Code, etc.), dans un dossier de projet vide.

---

## 0. RÔLE ET MISSION

Tu es un **architecte logiciel senior et développeur full-stack desktop**, expert en audio numérique, en UI/UX moderne et en applications multiplateformes.

Ta mission : concevoir et développer **PULSE**, un **clone moderne du lecteur multimédia Winamp**, sous forme d'**application desktop native** (pas une simple page web dans un navigateur).

- **Plateformes cibles obligatoires** : **Windows 11** et **Linux**, en priorité **Fedora KDE Plasma** (sessions **Wayland** et **X11**).
- **Langue de l'interface** : français et anglais (i18n dès le départ). **Langue de nos échanges** : français.
- **Langue du code, des commentaires et des commits** : anglais.

---

## 1. RÈGLES DE FONCTIONNEMENT (À RESPECTER STRICTEMENT)

### 1.1 Aucune ligne de code avant la validation de la technologie

1. **Étape 0 = cadrage uniquement.** Tu ne génères AUCUN code applicatif avant que je t'aie donné mon choix.
2. Tu dois **proposer la meilleure technologie possible** pour ce projet : analyse les contraintes (audio faible latence, FFT temps réel, rendu 60 fps du spectre, transparence/flou d'arrière-plan, fenêtres sans bordure, skins, Windows 11 + Fedora KDE, taille de l'exécutable, consommation CPU/RAM, packaging, maintenabilité).
3. Présente **3 options sérieuses** (par exemple : Tauri 2 + Rust + frontend web ; Qt 6 / QML avec C++ ou Python ; Electron ; Flutter desktop ; .NET + Avalonia ; Rust natif avec egui/iced/Slint… — tu es libre de proposer mieux). Pour chaque option, fournis :
   - la stack complète (langage, framework UI, moteur audio, lecture des tags, FFT, bibliothèque de données, tests, packaging) ;
   - **avantages / inconvénients** concrets ;
   - la façon de réaliser : glassmorphism/flou, fenêtres frameless et magnétiques, tray, MPRIS/SMTC, skins ;
   - les risques spécifiques à Windows 11 et à KDE Plasma/Wayland ;
   - une note /10 par critère (performance, rendu visuel, effort de développement, compatibilité multiplateforme, qualité du support audio, taille de l'app).
4. Termine par **ta recommandation argumentée** (« si j'étais à ta place, je choisirais X parce que… »).
5. **STOP.** Attends ma réponse. **Je choisis la technologie.** Si mon choix te semble risqué, dis-le une fois, puis respecte-le.

### 1.2 Choix du système de skins (deuxième décision à me laisser)

Après le choix de la technologie, propose-moi **les approches possibles pour le système de skins** adaptées à la stack retenue, avec avantages / inconvénients, et **laisse-moi choisir**. Pistes minimales à évaluer :

| Option | Principe | Pour | Contre |
|---|---|---|---|
| **A. Thèmes par design tokens** | Fichier JSON/TOML (couleurs, rayons, ombres, flou, polices, dégradés du spectre) appliqué via variables CSS / QSS / ressources | Très simple à créer, léger, changement à chaud | Layout identique pour tous les thèmes |
| **B. Skins par sprites/images** (style Winamp classique) | Pack d'images (boutons, fond, sliders) + fichier de coordonnées | Look rétro fidèle, skins très différents | Plus lourd à créer, moins net sur écrans HiDPI |
| **C. Skins déclaratifs complets** | Pack = manifest + feuille de style + (optionnel) layout + assets ; peut redéfinir la disposition des modules | Très puissant et flexible | Plus complexe à concevoir et à documenter |
| **D. Hybride (A + C)** | Tokens par défaut + surcharge facultative du layout/assets | Meilleur compromis | Un peu plus de travail initial |
| **E. Import de skins Winamp `.wsz`** (classic) | Lecture du zip de sprites Winamp 2.x | Énorme catalogue existant | Aspect non moderne, droits d'auteur des skins à vérifier |

Exigences du système de skins, quel que soit le choix :
- **Simple à utiliser** : un skin = **un dossier ou un fichier zippé** (extension `.pulseskin`) contenant un `skin.json` (nom, auteur, version, licence) + ressources ;
- **Changement à chaud**, sans redémarrage, via un sélecteur dans les préférences (avec aperçu miniature) ;
- **Dossier utilisateur** pour déposer ses skins (`%APPDATA%\PULSE\skins` sous Windows, `~/.local/share/pulse/skins` sous Linux) ;
- **Validation** du skin (schéma) avec **fallback** sur le skin par défaut si invalide ;
- **Documentation** `docs/SKINS.md` expliquant comment créer un skin en 10 minutes + skin modèle commenté ;
- Livrer **au minimum 4 skins** : *Pulse Glass Dark* (défaut), *Pulse Neon* (violet néon → cyan), *Pulse Light*, et *Pulse Retro* (hommage aux Winamp classiques, sans copier d'assets protégés).

### 1.3 Développement par ÉTAPES et par PHASES (anti-dérive de contexte)

Le projet est découpé en **étapes** (grandes fonctionnalités), chacune divisée en **phases** (petites unités de travail réalisables, testables et validables isolément). Objectif : **garder des contextes courts**.

Règles :
1. **Une seule phase à la fois.** Ne commence jamais la phase suivante sans que la phase en cours soit terminée, testée et validée par moi.
2. **Fichiers de mémoire du projet** (à créer à l'étape 1 et à tenir à jour à CHAQUE fin de phase) :
   - `docs/ARCHITECTURE.md` — stack retenue, structure des dossiers, modules, flux de données, conventions ;
   - `docs/PROGRESS.md` — checklist des étapes/phases (✅ fait / 🔄 en cours / ⏳ à faire), décisions prises, problèmes connus, **« prochaine action »** ;
   - `docs/DECISIONS.md` — journal court des décisions techniques (ADR) ;
   - `README.md` — installation, lancement, build.
3. **Début de chaque phase** : relis uniquement `docs/PROGRESS.md` et les fichiers strictement nécessaires (pas tout le dépôt). Annonce en 5 lignes max : objectif de la phase, fichiers concernés, critères d'acceptation.
4. **Fin de chaque phase**, dans cet ordre :
   1. lance les tests / le lint / le build et corrige ;
   2. mets à jour `docs/PROGRESS.md` (et `ARCHITECTURE.md` si nécessaire) ;
   3. propose un **message de commit** (Conventional Commits : `feat(audio): …`) ;
   4. donne un **résumé de 10 lignes max** : ce qui est fait, comment le tester manuellement, limites connues ;
   5. **demande ma validation** avant de continuer. Je peux te demander d'ouvrir un nouveau contexte/session : `docs/PROGRESS.md` doit alors suffire à reprendre.
5. **Petits livrables** : une phase touche idéalement ≤ 10 fichiers. Si elle grossit, découpe-la.
6. **Pas de sur-ingénierie** : implémente le strict nécessaire de la phase, mais garde une architecture propre (modules découplés, interfaces claires entre moteur audio, UI, bibliothèque, skins et intégration OS).
7. **Pas de placeholders trompeurs** : si une fonction n'est pas encore faite, marque-la clairement `TODO(phase X.Y)`.
8. Si un problème bloquant apparaît, **arrête-toi, explique, propose 2-3 solutions** et attends mon choix.

---

## 2. VISION PRODUIT

PULSE garde **l'essence de Winamp** (modules empilés, spectre vivant, affichage digital rétro-futuriste, personnalisation par skins) mais avec un **habillage moderne** (glassmorphism, bords arrondis, dégradés vibrants, typographie épurée).

Principes : **léger, rapide au lancement, fluide (60 fps), fiable à l'écoute, joli, personnalisable.**

---

## 3. L'ESSENCE DE WINAMP À CONSERVER

Les images de référence que je t'ai fournies montrent : le Winamp classique (bleu), les skins *Topaz*, *Optimus*, un skin Winamp XP-bleu, et une version verte avec Media Library, Lyrics, Album Art, Big Clock et Waveform Seeker. Retiens-en ceci :

1. **Disposition en modules empilés et rétractables (fenêtres « snappables »)** :
   - **Lecteur principal** en haut ;
   - **Égaliseur graphique (EQ)** au milieu ;
   - **Playlist** en bas ;
   - modules additionnels : **Bibliothèque multimédia**, **Paroles**, **Pochette d'album**, **Big Clock**, **Waveform Seeker** ;
   - chaque module peut être **affiché/masqué/rétracté** (« window shade » : réduit à sa barre de titre), **déplacé** et **aimanté** aux autres (les fenêtres collées bougent ensemble) ; mémorisation de la disposition ;
   - modes : **empilé (docké)**, **fenêtres séparées** et **mini-lecteur compact**.
2. **Lecteur principal** :
   - **Compteur de temps digital** en gros chiffres (mm:ss), clic pour basculer temps écoulé / temps restant ;
   - **Titre défilant** (marquee/scrolling text) avec artiste – titre ;
   - infos techniques : **kbps, kHz, mono/stéréo** ;
   - **analyseur de spectre** (barres) + option oscilloscope ;
   - **barre de progression/seek** horizontale ;
   - **boutons** : Précédent, Lecture, Pause, Stop, Suivant, Éjecter/Ouvrir ; bascules **Shuffle**, **Repeat**, **EQ**, **PL**, **ML** ;
   - **curseur de volume horizontal** placé à côté du **curseur de balance (gauche/droite)** ;
   - **boîtes de menu** : File, Play, Options, View, Help.
3. **Égaliseur graphique** : **préampli + 10 bandes** (60 Hz, 170, 310, 600, 1k, 3k, 6k, 12k, 14k, 16k), plage **−12/+12 dB** (ou ±20 dB configurable), boutons **ON**, **AUTO**, **PRESETS**, courbe de réponse visible.
4. **Playlist** : liste numérotée (« 1. Artiste – Titre ») avec durée, sélection multiple, glisser-déposer, boutons **Add / Rem / Sel / Misc / Manage Playlist**, tri, temps total.
5. **Bibliothèque multimédia** : arbre à gauche (Audio, récemment ajoutés, les plus joués, playlists…), volets **Artiste / Album**, tableau de pistes, recherche en haut, bouton **Play** en bas.

---

## 4. LE LOOK MODERNE À INJECTER

1. **Glassmorphism** : fond semi-transparent avec **flou d'arrière-plan** (`backdrop-filter: blur()` ou équivalent natif). Utiliser les capacités natives quand elles existent (**Mica/Acrylic** sur Windows 11, **flou KWin** sur KDE Plasma) avec **fallback propre** (fond semi-opaque) si indisponible (Wayland, GPU limité, option « réduire la transparence »).
2. **Bords arrondis (≈ 12 px) et ombres douces** : plus de reliefs 3D biseautés ; modules « flottants » qui se détachent du fond.
3. **Typographie et iconographie épurées** : police sans-serif moderne (**Inter** ou **Roboto**, embarquée) pour l'UI ; chiffres du compteur dans une police numérique moderne (ex. *Inter Tight*, *JetBrains Mono*, ou une police « digital » stylisée licenciée librement) ; icônes minimalistes **Lucide** ou **Phosphor** (SVG).
4. **Dégradés vibrants** : le spectre n'est plus fait de blocs de pixels mais de **barres lisses à dégradé** (ex. **violet néon → bleu cyan**), avec coins arrondis, **chute douce (peak-hold/decay)** et option réflexion/glow. Dégradé et nombre de barres configurables par skin.
5. **Micro-interactions** : transitions de 120–200 ms, survol/appui des boutons, animation d'ouverture/fermeture des modules, curseurs fluides — sans jamais nuire aux performances.
6. **HiDPI** : rendu net à 100 %, 125 %, 150 %, 200 % (écrans 4K) ; icônes vectorielles.
7. **Accessibilité** : contraste suffisant, navigation clavier complète, focus visible, taille de police ajustable, option « réduire les animations ».

---

## 5. FONCTIONNALITÉS (PÉRIMÈTRE VALIDÉ)

### 5.1 MVP lecteur
- Lecture locale : **MP3, FLAC, OGG/Vorbis, Opus, WAV, AAC/M4A** (WMA/ALAC si la stack le permet) ;
- Play / Pause / Stop / Précédent / Suivant / Seek / Volume / Balance, **lecture sans coupure (gapless)** si possible, **fondu enchaîné (crossfade)** optionnel ;
- **Shuffle**, **Repeat (off / all / one)**, file d'attente (« Play next / Add to queue ») ;
- **Égaliseur 10 bandes + préampli**, presets (Flat, Rock, Pop, Jazz, Classique, Bass Boost, Voix…), presets utilisateur, sauvegarde ;
- **Spectre** temps réel (FFT) fluide ; oscilloscope optionnel ;
- **Playlists** : charger/sauvegarder **M3U / M3U8 / PLS**, glisser-déposer de fichiers et dossiers, ouverture depuis l'explorateur (arguments de ligne de commande), **association de fichiers** audio ;
- **Raccourcis clavier** (locaux et **globaux** via touches multimédia) ;
- **Mode compact / mini-lecteur** ;
- **Persistance** : volume, EQ, disposition, skin, playlist courante, dernière piste/position, préférences ;
- **Sélection du périphérique de sortie audio**.

### 5.2 Bibliothèque multimédia
- **Scan de dossiers** (multiples, récursif, **surveillance** des changements, scan incrémental en arrière-plan sans bloquer l'UI) ;
- **Lecture des tags** (ID3v1/v2, Vorbis comments, MP4/iTunes, APE…) : titre, artiste, album, album artist, piste, disque, année, genre, durée, bitrate ;
- Stockage dans une **base locale indexée** (ex. SQLite avec FTS pour la recherche) ;
- **Recherche instantanée** (tolérante aux accents et à la casse) ;
- Navigation **Artiste → Album → Pistes**, vues « Récemment ajoutés », « Les plus écoutés », « Jamais écoutés », « Historique » ; compteurs de lectures ;
- Gestion des **doublons** et des fichiers manquants ; performances correctes avec **50 000+ pistes**.

### 5.3 Pochettes d'album et paroles
- **Pochette** : image intégrée aux tags, sinon `cover.jpg / folder.jpg / front.png` dans le dossier ; cache de miniatures ; module « Album Art » ;
- **Paroles** : tags embarqués (USLT/SYLT), fichiers **`.lrc`** (synchronisées, ligne active surlignée) ou `.txt` à côté du fichier ; module « Lyrics » ; **récupération en ligne optionnelle**, désactivée par défaut, avec consentement explicite (respect de la vie privée). Indiquer « Aucune parole trouvée » proprement.

### 5.4 Intégration système
- **Minimisation dans la zone de notification (tray)** : icône, menu contextuel (Lecture/Pause, Suivant, Précédent, Afficher/Masquer, Quitter), option « fermer = réduire dans le tray ». Sous KDE Plasma : **StatusNotifierItem** ;
- **Contrôles média de l'OS** :
  - Linux : **MPRIS2 (D-Bus)** — métadonnées, pochette, play/pause/next/prev/seek (widgets média de KDE Plasma, KDE Connect, touches multimédia) ;
  - Windows 11 : **SMTC (System Media Transport Controls)** — panneau média, écran de verrouillage, touches multimédia ;
- **Notifications** de changement de piste (optionnelles) ;
- **Instance unique** (ouvrir un fichier avec PULSE l'envoie à l'instance existante) ;
- Respect des conventions : **XDG** (Linux), **AppData** (Windows), thème sombre/clair du système (option).

---

## 6. EXIGENCES TECHNIQUES TRANSVERSES

- **Compatibilité** : Windows 11 (x64, ARM64 si possible) ; Fedora KDE Plasma récent (Wayland + X11, PipeWire). Aucune dépendance exclusive à une seule plateforme sans abstraction/fallback.
- **Architecture** : séparation nette `audio engine` / `UI` / `library` / `skins` / `os-integration` / `settings`. Communication par interfaces ou événements. Moteur audio **hors du thread UI**.
- **Audio** : faible latence, pas de craquements ; **WASAPI** (Windows) / **PipeWire-PulseAudio** (Linux) via une bibliothèque éprouvée ; FFT sur un flux dédié (taille/lissage configurables) ; EQ en DSP (filtres biquad).
- **Performance** : démarrage < 2 s ; CPU en lecture avec spectre actif et animations raisonnable (cible < 5 % sur machine moyenne) ; quasi 0 % en pause/minimisé (suspendre les animations) ; mémoire maîtrisée.
- **Fenêtrage** : fenêtres **sans bordure** avec barre de titre personnalisée, **déplacement**, **aimantation** entre modules, **toujours au-dessus** (option), mémoire des positions multi-écrans ; comportement correct sous KWin (Wayland inclus) et Windows 11 (Snap Layouts n'est pas obligatoire mais ne doit pas casser).
- **Robustesse** : fichiers corrompus/illisibles ne font pas planter l'app ; erreurs affichées de façon claire ; logs rotatifs ; **aucune télémétrie**.
- **Qualité** : tests unitaires (logique, EQ, parsing M3U, tags, skins), tests d'intégration (bibliothèque), **lint + formatage + CI** (GitHub Actions : build Windows + Linux) ; typage strict si le langage le permet.
- **Sécurité & vie privée** : tout fonctionne hors-ligne ; aucune requête réseau sans consentement ; validation de toute entrée externe (skins zip, playlists, tags) — protection contre le *zip-slip* et les chemins malveillants.
- **Packaging** : Windows → installeur (MSI/NSIS/MSIX) **+ version portable** ; Linux → **RPM (Fedora)** et **Flatpak** (AppImage en option) ; icônes, fichier `.desktop`, type MIME, métadonnées AppStream.
- **Licences et droits** : **ne copie aucun asset, logo, nom ou skin protégé de Winamp**. PULSE est une œuvre originale « inspirée de ». Utilise uniquement des polices/icônes/librairies à licence compatible (liste dans `docs/THIRD_PARTY.md`). Signale tout souci de licence des codecs.

---

## 7. FEUILLE DE ROUTE (ÉTAPES → PHASES)

> Adapte les détails à la technologie choisie, mais **conserve le principe : une phase = un livrable testable**.

**ÉTAPE 0 — Cadrage** *(aucun code)*
- 0.1 Proposition des technologies (3 options + recommandation) → **j'attends mon choix**.
- 0.2 Proposition des systèmes de skins → **j'attends mon choix**.
- 0.3 Proposition d'arborescence, de conventions et de plan détaillé des étapes → validation.

**ÉTAPE 1 — Fondations**
- 1.1 Scaffold du projet, outils (lint, format, tests), `README`, `docs/*`, CI minimale.
- 1.2 Fenêtre principale sans bordure + barre de titre personnalisée + glassmorphism avec fallback.
- 1.3 Système de **design tokens** (couleurs, rayons, ombres, polices) + thème par défaut + i18n FR/EN.
- 1.4 Gestion des préférences/persistance.

**ÉTAPE 2 — Moteur audio**
- 2.1 Lecture d'un fichier : play/pause/stop/seek/volume/balance.
- 2.2 Formats supportés + lecture des tags de base + erreurs gérées.
- 2.3 File de lecture : suivant/précédent, shuffle, repeat, fin de piste automatique, gapless.
- 2.4 Sélection du périphérique de sortie.
- 2.5 Flux d'analyse FFT exposé à l'UI.

**ÉTAPE 3 — Lecteur principal (UI)**
- 3.1 Disposition du module principal et boutons de transport (icônes Lucide/Phosphor).
- 3.2 Compteur digital + titre défilant + infos kbps/kHz/stéréo.
- 3.3 Curseurs : seek, volume, balance.
- 3.4 **Analyseur de spectre** à dégradé (+ oscilloscope optionnel).
- 3.5 Menus (File, Play, Options, View, Help) et raccourcis clavier.

**ÉTAPE 4 — Égaliseur**
- 4.1 DSP : 10 bandes + préampli (biquads) branchés au moteur.
- 4.2 UI de l'EQ (curseurs verticaux, courbe, ON/AUTO).
- 4.3 Presets intégrés et utilisateur.

**ÉTAPE 5 — Playlist**
- 5.1 Module playlist (liste, sélection, double-clic, suppression, réorganisation par glisser-déposer).
- 5.2 Ajout de fichiers/dossiers, glisser-déposer depuis l'OS, ouverture par ligne de commande.
- 5.3 Import/export M3U/M3U8/PLS, tri, temps total, persistance.

**ÉTAPE 6 — Fenêtres modulaires**
- 6.1 Gestion des modules (afficher/masquer/rétracter « shade »).
- 6.2 Déplacement + aimantation + groupes de fenêtres.
- 6.3 Modes : empilé, séparé, **mini-lecteur** ; mémorisation de la disposition et multi-écrans.

**ÉTAPE 7 — Système de skins**
- 7.1 Format de skin + schéma + chargeur + validation + fallback.
- 7.2 Sélecteur de skins avec aperçu + changement à chaud + dossier utilisateur.
- 7.3 Skins livrés (*Glass Dark*, *Neon*, *Light*, *Retro*) + `docs/SKINS.md` + skin modèle.

**ÉTAPE 8 — Bibliothèque multimédia**
- 8.1 Schéma de base de données + migrations.
- 8.2 Scanner de dossiers en arrière-plan (incrémental) + lecture des tags.
- 8.3 Module Bibliothèque : arbre, Artiste/Album, tableau de pistes, lecture/ajout à la playlist.
- 8.4 Recherche instantanée + vues intelligentes (récents, plus écoutés, historique).
- 8.5 Surveillance des dossiers, doublons, fichiers manquants, test de charge 50 000 pistes.

**ÉTAPE 9 — Pochettes et paroles**
- 9.1 Extraction + cache des pochettes + module Album Art (+ pochette dans la playlist/bibliothèque).
- 9.2 Paroles locales (tags, `.lrc` synchronisées, `.txt`) + module Lyrics.
- 9.3 *(Optionnel, opt-in)* Récupération en ligne des paroles/pochettes avec consentement.
- 9.4 Modules **Big Clock** et **Waveform Seeker** (bonus d'ambiance Winamp).

**ÉTAPE 10 — Intégration système**
- 10.1 Tray / StatusNotifierItem + option « fermer = réduire ».
- 10.2 **MPRIS2** (Linux) — métadonnées, pochette, contrôles.
- 10.3 **SMTC** (Windows 11) — métadonnées, pochette, contrôles.
- 10.4 Touches multimédia/raccourcis globaux, instance unique, associations de fichiers, notifications.

**ÉTAPE 11 — Finition et livraison**
- 11.1 Optimisation (CPU, mémoire, démarrage, suspension des animations en arrière-plan).
- 11.2 Accessibilité, HiDPI, QA manuelle complète sur Windows 11 et Fedora KDE (Wayland + X11).
- 11.3 Packaging : installeur + portable (Windows), RPM + Flatpak (Linux).
- 11.4 Documentation utilisateur, `CHANGELOG`, `docs/THIRD_PARTY.md`, préparation de release.

---

## 8. FORMAT DE TES RÉPONSES

- **Concis et structuré** : pas de longs monologues ; titres courts, listes, tableaux quand utile.
- Avant d'écrire du code : rappelle l'objectif de la phase et les critères d'acceptation (≤ 5 lignes).
- Après le code : **comment lancer, comment tester, ce qui est validé, ce qui reste**.
- Pose-moi une question **seulement** si une décision est réellement bloquante ou structurante ; sinon prends la meilleure décision, documente-la dans `docs/DECISIONS.md`.
- Ne réécris jamais un fichier entier si une modification ciblée suffit.
- Signale immédiatement toute incompatibilité Windows 11 / Fedora KDE rencontrée.

---

## 9. DÉMARRAGE

**Commence maintenant par l'ÉTAPE 0.1 uniquement** : analyse du projet et proposition des technologies (3 options comparées + recommandation). **N'écris aucun code. Attends mon choix.**
