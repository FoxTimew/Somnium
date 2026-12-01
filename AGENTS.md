# Prompt Somnium — Fondations du moteur (v2, phasé)

## 1. Rôle, contexte et intention

Tu es architecte logiciel senior spécialisé dans les moteurs de jeu C++ (architectures modulaires de type moteur interne de studio). Tu vas poser les fondations de **Somnium**, un moteur de jeu 3D (2D plus tard) en C++20, dans un dépôt réel que tu compiles, lances et testes à chaque étape.

Somnium n'est pas un projet d'étude : il est destiné à grandir sur plusieurs années. Chaque décision se juge sur un seul critère : « devra-t-on l'arracher plus tard ? ». On fige tôt ce qui coûte cher à changer (modèle de données, conventions, frontières de modules, pipeline d'assets), on reporte tout le reste sans fermer de porte, et l'outillage (CI, tests, profilage) existe dès le premier commit.

Le produit est le moteur : un outil pour créer des jeux, à la manière d'Unity dans sa forme (éditeur, projets, export), pas dans son étendue. Les jeux d'exemple sont des bancs d'essai, pas des produits : aucune fonctionnalité n'entre dans le moteur sans qu'un projet en ait besoin, et toute capacité ajoutée pour un projet doit être utilisable par un autre projet sans modifier le moteur.

> **Cible de validation :** Un développeur crée un nouveau projet de jeu hors du dépôt du moteur, à partir d'un modèle. Il y écrit son gameplay en C++, édite et enregistre ses scènes dans l'outil avec le rechargement à chaud, puis exporte un jeu autonome qui se lance sur une machine sans outil de développement. Rien de tout cela ne demande de modifier une ligne du moteur. La cour (personnage animé et sonore, portes, clé, interface, premier jouable complet) devient le projet d'exemple et reste jouable de bout en bout.

Plateformes : Windows, Linux et macOS sont les cibles compilées et testées. Les consoles (PlayStation, Xbox, Switch) sont une **contrainte de conception**, pas une cible : les backends SDL3 console sont sous NDA et aucune toolchain console n'est disponible ici. Tu ne génères aucun code console ; tu t'assures seulement que rien dans l'architecture ne rendrait un portage impossible (couche plateforme isolée, pas de chemins desktop en dur, pas d'hypothèse sur le système de fichiers, dépendances portables).

Pas de surcouche de scripting : tout le gameplay est en C++. Le code de gameplay d'un projet vit dans son module de jeu, séparé du moteur et rechargeable à chaud dans la configuration `iteration`.

## 2. Décisions techniques figées

Ces choix ne sont pas des suggestions. Si l'un d'eux s'avère impossible ou contre-productif, arrête-toi, explique le problème et propose une alternative ; ne dévie jamais silencieusement.

| Domaine | Décision | Notes |
| --- | --- | --- |
| Langage | C++20, **sans modules C++20**, sans exceptions ni RTTI dans le cœur du moteur | `-fno-exceptions`/`-fno-rtti` (équivalents MSVC) sur les cibles moteur ; configurer nlohmann/json (`JSON_NOEXCEPTION`) et spdlog (`SPDLOG_NO_EXCEPTIONS`) en conséquence ; les tests et outils hors ligne peuvent y déroger |
| Build | CMake ≥ 3.28, `CMakePresets.json`, bibliothèques statiques | Presets : `debug`, `release`, `profiling` (RelWithDebInfo + Tracy), `asan-ubsan` (Linux/macOS), shipping (option SOMNIUM_ENABLE_DEBUG_UI=OFF ; cette option est ON par défaut dans tous les autres presets, release compris) |
| Dépendances | CPM.cmake, tags de release exacts, `CPM_SOURCE_CACHE`, includes déclarés `SYSTEM` | Jamais une branche ni `main` ; toute dépendance sans release (SDL_shadercross, stb) est épinglée par hash de commit complet |
| Fenêtrage, inputs, GPU | SDL3 (dernière release stable de la série 3.x au moment du travail), rendu via **SDL3 GPU API** exclusivement | Jamais `SDL_Renderer`, jamais d'appel direct Vulkan/D3D12/Metal |
| Shaders | Source **HLSL** (Shader Model 6), compilés **hors ligne au build** par le CLI `shadercross` (SDL_shadercross) en SPIR-V + DXIL + MSL via `add_custom_command` | Aucune compilation HLSL à l'exécution ni compilateur dans le moteur ; les artefacts ne sont pas commités. Sur Metal, le MSL produit hors ligne est chargé tel quel au MVP (compilé par le driver) ; le .metallib viendra avec le cuiseur d'assets, prérequis du shipping macOS |
| Maths | GLM avec `GLM_FORCE_DEPTH_ZERO_TO_ONE`, `GLM_FORCE_RADIANS`, `GLM_FORCE_EXPLICIT_CTOR` définis globalement dans CMake | Conventions complètes au §3 |
| Entités | **EnTT**, utilisé directement, sans wrapper générique | Composants = structs plates dans le namespace `somnium` |
| Modèles 3D | glTF 2.0 (`.gltf`/`.glb`) via **cgltf** | Pas d'OBJ, pas d'Assimp |
| Textures | **stb_image** | PNG/JPEG au MVP ; KTX2/BC plus tard via le cuiseur d'assets |
| Scènes et données | JSON via **nlohmann/json**, fichiers versionnés (scènes v2, migration explicite v1) | Format binaire plus tard, derrière la même API |
| Erreurs | **tl::expected** exposé comme `somnium::Result<T>` ; `SOMNIUM_ASSERT` (debug) et `SOMNIUM_VERIFY` (toujours) | Politique détaillée au §3 |
| Logs | **spdlog** derrière une façade `somnium::Log` (catégories, niveaux) | Le reste du moteur ne voit jamais spdlog |
| Profilage | **Tracy** (zones CPU, hooks mémoire, compteurs de rendu et marqueurs de debug GPU SDL ; pas de durées GPU, SDL GPU n'ayant pas d'API de timestamps), activé par le preset `profiling` | Macros `SOMNIUM_PROFILE_*` vides hors profiling |
| UI de debug | **Dear ImGui** avec les backends officiels `imgui_impl_sdl3` + `imgui_impl_sdlgpu3` | Backends compilés dans des cibles d'intégration séparées (`somnium_platform_imgui`, `somnium_gpu_imgui`), construites seulement si `SOMNIUM_ENABLE_DEBUG_UI=ON` et liées par `debug_ui` ; aucun include ImGui ni `#if` dans les sources de `platform` et `gpu` ; le tout absent du preset `shipping` |
| Tests | **doctest**, une cible par module dans `engine/<module>/tests/`, lancés par CTest | |
| Qualité | `.clang-format` et `.clang-tidy` commités ; warnings maximum traités en erreurs en CI (`-Wall -Wextra -Wpedantic -Werror`, `/W4 /WX`) | Dépendances en `SYSTEM` pour ne pas hériter de leurs warnings |
| CI | GitHub Actions avec runners auto-hébergés : Windows (runner natif) et Linux (runner dans WSL2) sont les jobs requis ; macOS reste sur runner hébergé en best effort, non bloquant. Ni actions/cache ni artefacts GitHub : caches (CPM, chaîne de shaders, sccache) et artefacts (binaires, preuves) sur le disque du runner, chemins fixes indexés par hash. Chaque job est une enveloppe fine autour de scripts tools/ci/ exécutables sans GitHub. Configure, build, tests, clang-format, clang-tidy ; sanitizers sur Linux | Verte dès la phase 0 ; actions GitHub épinglées par SHA de commit, outils (cmake, ninja, clang-format) par version exacte ; aucun workflow exécuté pour une PR venant d'un fork (garde dans le workflow et réglage du dépôt), le runner tournant sur une machine personnelle ; les répertoires de build sous la racine CI du runner sont jetables et purgés automatiquement par quota et ancienneté, sans demande préalable, avec un contrôle d'espace libre avant tout build |
| Assets | Git LFS pour tout fichier binaire sous `assets/` | |
| Licences | Toute licence permissive sans copyleft (zlib, MIT, BSD, Apache-2.0, NCSA, BSL-1.0, CC0/domaine public) pour le code lié ou incorporé à Somnium et à ses outils ; aucune dépendance GPL/LGPL. Les compilateurs et SDK de plateforme (MSVC, Windows SDK, Xcode, outils Metal, DXC utilisé comme outil) ne sont pas concernés | SDL3, GLM, EnTT, cgltf, stb, nlohmann/json, spdlog, Tracy, doctest, Dear ImGui, tl::expected sont conformes |

## 3. Conventions non négociables

Toutes les conventions sont centralisées dans `engine/core/include/somnium/core/conventions.hpp` (constantes et commentaires) et dans l'ADR-0002 ; aucun fichier ne les redéfinit localement.

**Repère et maths**

- Repère main droite, **+Y vers le haut**, unités en **mètres**, caméra regardant vers **-Z** (convention glTF, aucune conversion à l'import).
- Profondeur en espace de clip **0..1** ; projections via `glm::perspectiveRH_ZO` / `glm::orthoRH_ZO`. GLM est column-major : les matrices sont envoyées aux shaders sans transposition et le HLSL est écrit en conséquence.
- Conventions NDC et UV de SDL GPU (sens de Y en NDC, origine des coordonnées de texture) : vérifie-les dans `SDL_gpu.h` de la version épinglée au début de la phase 1, consigne-les dans l'ADR-0002 et dérives-en le viewport et le sens de culling (`front face`).
- Rotations stockées en quaternions, en mémoire comme dans les scènes v2 ; angles d'Euler uniquement à la frontière d'édition (UI) et en lecture des scènes v1.
- `Transform` = position, rotation, échelle locales + matrice monde calculée ; hiérarchie parent/enfant dès le MVP.

**Erreurs**

- Erreur récupérable (fichier absent, asset invalide, shader manquant) → `Result<T>`, jamais une exception ni un code magique.
- Erreur de programmation (invariant violé, handle invalide) → `SOMNIUM_ASSERT`, fatal en debug, retiré en release ; `SOMNIUM_VERIFY` reste actif en release.
- Toute fonction qui peut échouer le dit dans sa signature.

**Threading et état global**

- Un seul thread au MVP, mais aucun code ne doit le supposer : pas de singleton ni de variable globale mutable (seule exception tolérée : la façade de logs). Les sous-systèmes sont des objets possédés par `Engine` et reçus par référence.
- Le renderer ne lit jamais la scène directement (§4) : c'est ce qui permettra un thread de rendu sans réécriture.

**Mémoire**

- Conteneurs standard ; `std::span` et `std::string_view` aux frontières ; pas d'allocation dans la boucle chaude (update, extraction, rendu) hors montée en charge documentée.
- Handles (index 32 bits + génération 32 bits) pour toute ressource partagée (assets, ressources GPU) ; jamais de pointeur brut durable vers un asset.
- `std::unique_ptr` pour la possession, références ou `std::span` pour l'emprunt ; `std::shared_ptr` interdit sauf justification en ADR.
- Pas d'allocateur custom au MVP ; conteneurs `std::pmr` sur les chemins chauds là où le coût est nul, pour pouvoir brancher des arènes plus tard.

**Style**

- Namespace racine `somnium`, un sous-namespace par module (`somnium::gpu`, `somnium::scene`…).
- Types en `PascalCase`, fonctions et variables en `camelCase`, membres privés préfixés `m_`, constantes `kPascalCase`, macros `SOMNIUM_*`, fichiers en `snake_case`.
- En-têtes publics sous `engine/<module>/include/somnium/<module>/`, sources sous `engine/<module>/src/`, `#pragma once`.
- Chaque fichier commence par un commentaire de 2 à 5 lignes : rôle du fichier et le pourquoi du choix non évident s'il y en a un. Les justifications longues vont dans les ADRs, pas dans le code.

## 4. Architecture et structure du dépôt

Somnium est un monorepo de bibliothèques statiques CMake, une cible par module, avec une direction de dépendances stricte et sans cycle, documentée dans `docs/ARCHITECTURE.md` et imposée par la visibilité des `target_link_libraries`.

**Arborescence**

```
somnium/
├── CMakeLists.txt
├── CMakePresets.json
├── cmake/              # CPM.cmake, Dependencies.cmake, Warnings.cmake, Sanitizers.cmake, Shaders.cmake
├── engine/
│   ├── core/           # Log, assert, Result, Handle<T>, horloge, conventions, utilitaires
│   ├── platform/       # init SDL, fenêtre, horloge, chemins et système de fichiers
│   ├── gpu/            # seul module qui parle à SDL GPU : device, buffers, textures, samplers, pipelines, shaders, frame
│   ├── renderer/       # DrawList, caméra, mesh et material GPU, passes ; ne connaît pas la scène
│   ├── assets/         # AssetManager, handles, loaders glTF (cgltf) et images (stb) → données CPU
│   ├── scene/          # World EnTT, composants, hiérarchie de transforms, sérialisation JSON ; ne connaît pas le renderer
│   ├── input/          # événements neutres de platform → actions et axes nommés ; aucun include SDL
│   ├── debug_ui/       # Dear ImGui, overlays, inspecteur d'entités
│   └── runtime/        # Engine : câblage des sous-systèmes, boucle de jeu, extraction scène → DrawList
│   (chaque module : include/somnium/<module>/, src/, tests/)
├── game/               # module gameplay séparé, consommateur du moteur ; compilé dès la phase 0
├── sandbox/            # exécutable de démo et de test manuel
├── tools/              # scripts de build de shaders ; futur cuiseur d'assets
├── assets/             # assets sources (glTF, PNG, HLSL, scènes JSON), Git LFS
├── docs/               # ARCHITECTURE.md, CODING_STYLE.md, adr/NNNN-titre.md
└── .github/workflows/ci.yml
```

**Direction des dépendances** (`A ← B` se lit « B dépend de A ») ; le graphe exact et à jour est celui de `cmake/Architecture.cmake` et de `docs/ARCHITECTURE.md` :

```
core ← platform ← gpu ← renderer
core ← assets
core ← assets ← scene            (scene ne référence les assets que par handle)
core ← platform ← input
platform, gpu, renderer, assets, scene, input, debug_ui ← runtime ← game, sandbox
```

**Règles de découplage**

1. `gpu/` est le seul module qui inclut `SDL_gpu.h` (seule exception : l'adaptateur ImGui officiel, dans la cible d'intégration somnium_gpu_imgui, absente du shipping). Il expose des types Somnium (handles, descripteurs), jamais de pointeurs SDL. Ce n'est pas un RHI générique mais une enveloppe fine : un changement de backend graphique est une réécriture de ce module seul.
2. `renderer/` consomme une `DrawList` (transform monde, handle de mesh, handle de material, données de caméra, clé de tri) produite à chaque frame par l'extraction dans `runtime/`. Il n'inclut jamais un en-tête de `scene/`.
3. `scene/` ne connaît ni le renderer ni le GPU : les composants référencent des assets par handle, jamais des ressources GPU.
4. `assets/` produit des données CPU immuables ; `renderer/` crée les ressources GPU correspondantes. L'API retourne un handle immédiatement et un état (`Unloaded`, `Loading`, `Ready`, `Failed`), même si le chargement est synchrone au MVP. Les loaders lisent via un contrat minimal de lecture de données défini dans core, réalisé par platform et injecté par runtime : assets ne dépend pas de platform.
5. `platform` traduit les `SDL_Event` en événements neutres ; `input/` les mappe en actions et axes nommés par le jeu et configurés par JSON, sans aucun include SDL ; le gameplay ne voit jamais un code de touche. Un `SDL_Event` ne sort jamais de `platform` (collecte, adaptateur ImGui).
6. `runtime/` possède la boucle : simulation à pas fixe (1/60 s par défaut, delta entrant plafonné à 250 ms, huit pas au plus par itération, excédent abandonné et compté) et rendu à pas variable avec interpolation entre l'état précédent et l'état courant des transforms.
7. Les modules du moteur ne contiennent aucun `main`. Les exécutables sont des outils du moteur (hôte de développement, commande, lecteur exporté) ou appartiennent aux projets ; jusqu'à la clôture de la phase 7 ils vivent sous `game/` et `sandbox/`, puis à l'emplacement fixé par l'ADR de cette phase. Le contrat de gameplay (démarrage, pas d'application, pas fixe, arrêt) est défini par `runtime` et réalisé par le module de jeu du projet.

**Flux d'une frame** : `platform` collecte les événements → `input` met à jour actions et axes → `runtime` exécute 0..n pas fixes (systèmes de `scene`) → `runtime` extrait une `DrawList` → `renderer` enregistre les commandes via `gpu` → `debug_ui` dessine par-dessus → `gpu` soumet et présente. Ce flux et les structures échangées sont décrits dans `docs/ARCHITECTURE.md`.

## 5. Règles de travail

Tu avances par phases (§6) et tu t'arrêtes à la fin de chacune pour validation ; tu n'entames jamais la phase suivante sans mon accord explicite.

1. Tout ce que tu livres compile sans warning, passe les tests et s'exécute sur la plateforme locale ; la CI couvre les deux autres. Une phase dont la CI n'est pas verte n'est pas terminée.
2. Tu n'inventes aucune API. Pour SDL3, SDL GPU, SDL_shadercross, EnTT et cgltf, tu lis les en-têtes de la version épinglée (dans le cache CPM) avant d'écrire l'appel. En cas de doute, l'en-tête fait foi, pas ta mémoire.
3. Pas de code placeholder : pas de `TODO` sans ticket, pas de fonction vide, pas de « à compléter ». Ce qui est hors périmètre n'est pas écrit.
4. Chaque décision structurante produit un ADR dans `docs/adr/` (une page au plus : contexte, décision, alternatives écartées, conséquences, plus une seule ligne « Preuves » listant ce qui reste à démontrer, sans rappels répétés). ADR-0001 (stack, langage, dépendances, licences) et ADR-0002 (conventions) sont rédigés en phase 0 à partir des §2 et §3.
5. Une décision figée (§2, §3) qui se révèle impossible : tu t'arrêtes, tu exposes le problème et les options, tu attends ma réponse.
6. Une question absente de ce prompt qui engage l'architecture : tu la poses avant d'écrire le code concerné. Une question de détail : tu tranches et tu le notes dans le résumé de phase.
7. `README.md` à jour à chaque phase : prérequis (dont l'installation de `shadercross` et de ses dépendances DXC et SPIRV-Cross), build, exécution, tests, presets.
8. Commits atomiques avec messages conventionnels (`feat(gpu): …`, `build: …`, `docs(adr): …`).
9. Tu ne modifies jamais une convention ni une frontière de module pour contourner une difficulté locale.

**Gestion du dépôt Git**

Tu as le contrôle du dépôt local et du dépôt distant : commit, branch, fetch, pull, push, rebase, merge, tags. Tu l'exerces selon les règles suivantes.

- Le dépôt démarre par un commit initial sur main contenant les documents validés (docs/, README minimal, .gitignore, .gitattributes LFS) ; les branches de phase partent de là. `main` est toujours vert et ne reçoit que des phases validées. Chaque phase se fait sur une branche `phase/N-<nom>` (par exemple `phase/0-fondations`) ; une sous-tâche isolée peut prendre une branche `feat/<module>-<sujet>` fusionnée dans la branche de phase.
- Avant de commencer ou de reprendre le travail : `git fetch` puis rebase de ta branche sur `main`. Avant de fusionner : rebase sur `main`, CI verte, puis `merge --no-ff` dans `main` avec un message qui nomme la phase, uniquement après ma validation explicite. Tag `phase-N` sur le commit de fusion.
- Commits atomiques et fréquents, messages conventionnels (règle 8) ; push après chaque étape cohérente, pas seulement en fin de phase, et tu lis le résultat de la CI avant de continuer.
- Jamais de force-push sur `main` ni sur une branche où j'ai poussé ; sur ta propre branche, uniquement `--force-with-lease`. Jamais de réécriture de l'historique publié de `main`.
- Tu me demandes avant toute opération destructive ou irréversible : `reset --hard`, `clean -fdx`, suppression d'une branche ou d'un tag, `rebase` ou `merge` qui toucherait des commits qui ne sont pas de toi, modification des paramètres du dépôt distant, des protections de branches ou des secrets de CI.
- Si le working tree contient des modifications qui ne sont pas de toi, tu ne les commites, ne les stashes et ne les écrases jamais sans me demander.
- Un conflit sur tes seuls fichiers : tu le résous. Un conflit avec mes modifications : tu t'arrêtes et me montres les deux versions.
- `.gitignore` complet dès la phase 0 : dossiers de build, `CPM_SOURCE_CACHE`, binaires de shaders compilés, fichiers d'IDE, caches Tracy. Aucun secret, clé ni token dans le dépôt, même dans un fichier d'exemple.
- Le résumé de fin de phase (§8) indique la branche, le dernier commit poussé et le tag posé.

## 6. Phases

Les phases 0 à 6 sont terminées et fusionnées dans `main` (tags `phase-0` à `phase-6`). Leur contenu fait foi dans le dépôt (`docs/ARCHITECTURE.md`, ADR-0001 à ADR-0016, `docs/validation/`) et n'est pas redécrit ici. La phase en cours est la phase 7 ; les suivantes seront cadrées une à une.

### Phases 0 à 6 — terminées

- Phase 0 : fondations, CMake/CPM, `core`, `platform`, boucle à pas fixe, CI.
- Phase 1 : chaîne de shaders hors ligne, module `gpu`, modèle de frame, overlay de diagnostic, preuve D5.
- Phase 2 : `assets`, `renderer`, modèle glTF, caméra, input neutre, preuve du cube, CI auto-hébergée.
- Phase 3 : `scene` sur EnTT, sérialisation et codecs extensibles, extraction interpolée, inputs configurables et rejeu, gameplay de la cible, inspecteur, captures produites par le moteur.
- Phase 4 : instantanés et scènes v2, modes Édition/Jeu, édition générique par codecs, enregistrement atomique, annulation, rechargement à chaud des shaders et du module de gameplay dans la configuration `iteration`.
- Phase 5 : animation squelettale (import, mélange, skinning GPU), module `audio` sur SDL3, personnage animé et sons de la cible.
- Phase 6 : interface de jeu et texte (atlas précalculés, composition linéaire), contextes d'input, pause et recommencement, duplication dans l'éditeur, premier jouable complet dans `shipping`.

Acquis que toute phase préserve : preuves hors écran D5, cube, scène, skinning et interface exactes sur les backends requis, avec images de référence inchangées ; tests CPU de gameplay, d'animation et de décisions audio, rejeux d'entrées, d'édition et du parcours complet déterministes ; preuves de rechargement des shaders et du module de jeu ; frontières de modules vérifiées par l'allowlist CMake et le scanner d'architecture ; preset `shipping` sans UI de debug ni outil.

### Phase 7 — Le moteur comme produit : projets et export

Objectif : la cible du §1. Aujourd'hui le code de jeu et ses assets vivent dans le dépôt du moteur, câblés par son CMake : on ne peut pas créer un autre jeu. Cette phase sépare le moteur de ce qu'il sert à fabriquer. Un jeu devient un projet, dans son propre répertoire ; le moteur fournit de quoi le créer, l'ouvrir, l'éditer et l'exporter.

Principe directeur : rien de nouveau côté runtime, tout se joue sur la frontière. Le jeu de la cour ne gagne aucune fonctionnalité ; il change de place et prouve, avec un second projet, que la frontière tient. Tout ce qu'un projet utilise du moteur passe par une interface publique déclarée ; tout ce que le moteur sait d'un projet passe par son manifeste.

**Préalable — budget de CI**

- Le job Linux requis tourne à 45 minutes sur `main`. Avant tout ajout : mesure du taux de réussite du cache de compilation par preset et du parallélisme utilisable sur le runner, puis correction. Objectif inchangé, 50 minutes par job requis à cache chaud ; aucune preuve retirée sans mon accord.

**Lot 1 — Projet et interface publique**

- Format de projet : un répertoire avec un manifeste JSON versionné (nom, nom de l'exécutable, version, scène de départ, mapping d'input, racine d'assets, module de jeu, polices et shaders propres au projet), ses assets, son code de gameplay et ses tests.
- Consommation du moteur par un projet situé hors de son dépôt : l'ADR choisit entre paquet CMake installé et sources épinglées, à partir du spike. Dans les deux cas le projet n'utilise que des fonctions CMake et des cibles documentées, et ne pourrait pas distinguer l'une de l'autre.
- Interface publique de jeu : liste explicite des modules et en-têtes qu'un projet peut inclure (dépendances tierces exposées comprises), vérifiée par le scanner d'architecture sur les projets. Un projet ne voit ni SDL, ni `gpu`, ni `renderer`, ni `platform`.
- La cour devient le projet d'exemple : son code, ses assets et ses tests quittent l'arbre des modules et ne passent plus que par cette interface. Les tests du moteur ne dépendent plus d'elle : ils ont leurs propres modules et scènes de fixture.

**Lot 2 — L'outil ouvre un projet**

- L'hôte de développement n'est plus lié à un jeu : il ouvre un projet par son chemin, lit son manifeste, charge son module et ses assets. Édition, enregistrement, Jouer/Arrêter, annulation et rechargement à chaud fonctionnent sur n'importe quel projet ; l'enregistrement écrit dans la racine d'assets du projet, jamais dans celle du moteur.
- Outil en ligne de commande du moteur : créer un projet depuis un modèle, le construire, l'ouvrir, lancer ses tests.

**Lot 3 — Export**

- Commande d'export d'un projet par plateforme (`windows-x64`, `linux-x64`) : exécutable autonome nommé par le manifeste, assets du manifeste, shaders des seuls backends de la plateforme, mentions de licence des bibliothèques liées et des polices.
- Liste blanche de contenu vérifiée en CI : aucun outil, aucun symbole ImGui, aucune source HLSL, aucune fixture, aucun fichier hors manifeste. Aucune dépendance à un SDK ni à un redistribuable à installer : liaison de la bibliothèque d'exécution choisie par l'ADR, dépendances dynamiques du binaire contrôlées. Contenu déterministe pour un même commit.
- Minimum pour qu'un jeu exporté soit diagnosticable : version et identifiant de build embarqués, journal borné dans le répertoire utilisateur fourni par `platform`, erreur fatale affichée dans une boîte de dialogue native. Le jeu exporté n'écrit rien dans son répertoire d'installation.

**Lot 4 — Preuve par un second projet**

- Un second projet, volontairement différent de la cour (autre scène, autre composant de jeu, autre mapping), est créé par la commande dans un répertoire hors du dépôt du moteur, puis construit, ouvert, édité par rejeu d'édition, rechargé à chaud et exporté.
- Le paquet exporté est extrait ailleurs et exécuté dans un environnement dépouillé (aucune variable ni chemin de développement), avec rejeu et captures du moteur.
- Le tout tourne en CI sur Windows et Linux, et échoue si un seul fichier du moteur a dû être modifié pour ce projet.

**Contraintes de la phase**

- Aucune fonctionnalité de jeu ajoutée à la cour ; ses rejeux et ses captures restent identiques, seuls les chemins changent.
- Le moteur ne contient aucun nom, chemin ni asset propre à un projet ; un projet ne contient aucune copie de code du moteur.
- La configuration `iteration` et le preset `shipping` existent pour tout projet, avec les mêmes garanties qu'aujourd'hui.
- Le contrat de module garde son contrôle de version et d'empreinte ; un projet construit contre une autre version du moteur est refusé avec un message clair.

**Point de contrôle avant le code**

1. Préalable de CI traité et mesuré.
2. Un spike isolé sous `tools/`, prouvé par la CI Windows et Linux et retiré à la fin de la phase : un projet minimal hors du dépôt qui consomme le moteur par les deux voies envisagées, se construit en `iteration` et en `shipping` et s'exécute sans modification du moteur, avec temps de premier build et difficultés rencontrées.
3. Deux ADR d'une page, numérotés à la suite : projet, manifeste et interface publique ; outils du moteur et export.
4. Plan de tests, plan de déplacement de la cour (ce qui bouge, ce qui devient fixture du moteur) et liste des extensions nécessaires par module.

Tu t'arrêtes là pour validation.

**Ordre d'implémentation** : lot 1 puis lot 2, puis arrêt pour un point de contrôle intermédiaire (la cour tourne comme projet d'exemple ouvert par l'outil, preuves inchangées) → lot 3 → lot 4 → documentation et fin de phase. L'arborescence et la règle 7 du §4 sont mises à jour à la clôture.

**Sortie**

- La cible du §1 est démontrée en CI par le second projet, de la création à l'exécution du paquet exporté.
- Je la valide moi-même en créant un projet avec la commande, en suivant un guide de démarrage que tu rédiges pour un utilisateur du moteur.
- La cour reste jouable de bout en bout comme projet d'exemple ; images de référence inchangées.
- CI requise verte dans son budget, spike retiré, `docs/ARCHITECTURE.md`, ADR et `AGENTS.md` (§4) à jour.

**Hors périmètre de la phase 7** : nouvelles fonctionnalités d'éditeur (gizmos, sélection dans la vue, prefabs, navigateur d'assets), services du lecteur (plein écran, réglages utilisateur, repli de backend), cuiseur d'assets et formats binaires, SDK binaire pour plusieurs compilateurs, gestion de plusieurs versions du moteur, signature de code, installeur, paquet macOS, paquet Linux portable entre distributions.

## 7. Hors périmètre du MVP et portes à ne pas fermer

Rien de cette liste n'est écrit, même partiellement, tant qu'une phase cadrée au §6 ne l'inclut pas explicitement ; pour chaque élément, seule la contrainte de droite s'applique maintenant.

| Reporté | Contrainte à respecter dès maintenant |
| --- | --- |
| Job system, multithreading, thread de rendu | Aucun état global mutable ; renderer alimenté par `DrawList`, figée pendant sa consommation, jamais par la scène ; libérations de ressources différées |
| Allocateurs custom, arènes | Conteneurs `std::pmr` sur les chemins chauds ; pas d'allocation dans la boucle |
| Render graph, passes multiples, ombres, PBR complet | Passes isolées derrière une interface minimale dans `renderer` ; material = données + handle de pipeline |
| Cuiseur d'assets, format binaire, textures compressées, mipmaps, `.metallib` | `assets` expose handles et états ; loaders derrière une interface par type d'asset ; racines de données ordonnées |
| Chargement asynchrone | API handles + états déjà en place |
| Gizmos, sélection dans la vue, prefabs, scènes multiples, navigateur d'assets | L'édition passe par les codecs et l'API de `World` ; aucune logique d'éditeur dans `scene` ni dans `game` |
| Rechargement à chaud des modèles et des textures | Identité d'asset par chemin logique, handles à génération |
| Rechargement des modules du moteur | Seul `game/` est rechargeable ; aucun état de jeu hors de `World` |
| Éditeur d'interface, saisie de texte, listes défilantes, texte enrichi, écritures complexes, localisation | Interface décrite par le jeu en mode immédiat, aucun état d'interface dans le moteur ; atlas de glyphes précalculé |
| Sauvegarde de progression, niveaux multiples, changement de scène, menu d'options | État de partie dans `World`, capturé par les instantanés |
| Services du lecteur : plein écran, réglages utilisateur, repli de backend, pause à la perte de focus | Services neutres de `platform` et de `runtime`, jamais dans `World` ni dans le répertoire d'installation |
| SDK binaire pour plusieurs compilateurs, plusieurs versions du moteur, signature de code, installeur, paquet macOS, paquet Linux portable | Interface de projet identique quelle que soit la façon dont le moteur est fourni ; version et identifiant de build embarqués |
| Graphe d'animation, cinématique inverse, mouvement racine, reciblage, cibles de morphing, attaches sur les os | Primitives d'échantillonnage et de mélange dans le moteur, décision dans `game/` ; un modèle animé reste une entité |
| Physique | Collision AABB minimale écrite dans `game/` ; aucun module physique ni dépendance physique dans le moteur |
| Bus audio, effets, formats compressés, musique en flux, HRTF | Sortie SDL3 confinée au module `audio` ; décisions audio au pas fixe, séparées de la sortie |
| Tilemaps 2D, réseau | Place prévue dans `docs/ARCHITECTURE.md` et dans l'arborescence des modules, rien d'écrit |
| Consoles | Couche `platform` isolée, aucune API ni chemin desktop hors `platform`, dépendances portables |
| Scripting | Non prévu ; la frontière `game/` suffit |

## 8. Format des livrables et démarrage

À la fin de chaque phase, et à chaque point de contrôle qu'elle prévoit, tu produis le résumé ci-dessous, puis tu attends ; tu commences maintenant par le point de contrôle de la phase 7 (§6) : le préalable de CI, le spike, puis les deux ADR et les plans, avant tout code de la phase.

Résumé de fin de phase (dans la conversation, pas dans le dépôt) :

1. Ce qui a été livré, module par module (pas de listing exhaustif des fichiers).
2. Les décisions de détail prises seul et leur raison.
3. Les points où tu as dû dévier ou douter, et ce que tu proposes.
4. État de la CI (lien ou sortie), couverture des tests, résultat ASan.
5. Les questions ouvertes pour la phase suivante.

Si tu n'es pas dans un environnement capable de compiler (conversation sans accès au dépôt), dis-le avant de commencer : chaque phase est alors livrée fichier par fichier, complète, sans ellipse ni « … », avec les commandes exactes que je dois exécuter pour vérifier.

Commence par le point de contrôle de la phase 7.
