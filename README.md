<!--
Décrit la cible jouable et ses commandes de vérification reproductibles.
Les résultats de rendu et les limites de l'environnement restent explicitement identifiés.
-->
# Somnium

Moteur de jeu 3D C++20 pour Windows, Linux et macOS. Le moteur est le produit ;
les jeux d'exemple servent à éprouver ses capacités. L’hôte de la cour ouvre le titre
d'un jeu : personnage animé, clé à ramasser, portes sur pivot et sortie à atteindre
dans une scène JSON. Déplacement clavier/souris et manette, caméra troisième
personne, simulation fixe à 60 Hz et rendu interpolé. L'inspecteur ImGui est
disponible hors shipping ; l'interface du jeu fonctionne dans tous les presets.

La phase 7 prépare la création, l'édition et l'export de projets hors du dépôt.
Son point de contrôle rassemble le [budget CI mesuré](docs/validation/phase-7/ci-budget/README.md),
le [spike des deux fournisseurs CMake](docs/PROJECT_SPIKE.md), les décisions acceptées
[projet et API](docs/adr/0017-projets-manifeste-interface.md) et
[outils et export](docs/adr/0018-outils-export-projet.md), ainsi que le
[plan de tests, déplacement de la cour et extensions](docs/PHASE_7_PLAN.md).
Les lots 1 et 2 fournissent le [manifeste et les commandes publiques](docs/PROJECT_FORMAT.md) ;
le [point de contrôle intermédiaire](docs/validation/phase-7/migration/README.md)
rassemble les preuves de séparation du moteur et de la cour.
La cour est un projet sous [examples/courtyard](examples/courtyard/README.md) ;
les lots export et preuve complète du second projet attendent le prochain accord.

Les phases 0 à 6 sont validées. La clôture d’« Itération » retire son spike :
les preuves intégrées au moteur remplacent désormais ce programme exploratoire.
La phase 5 intègre animation et audio, après validation des deux
[spikes isolés](docs/PHASE_5_SPIKES.md) et des décisions
[animation](docs/adr/0012-animation-squelettale.md) et
[audio](docs/adr/0013-audio.md), [plan de tests et extensions par module](docs/PHASE_5_TEST_PLAN.md).
Les spikes de phase 5 sont retirés à la clôture ; leurs preuves sont archivées,
et les tests intégrés les remplacent dans la CI.
La phase 6 « Premier jouable » réunit l’[interface de jeu](docs/UI.md), les
[contextes et services de partie](docs/GAME_SERVICES.md) et un niveau complet.
Sans argument, l’hôte de la cour ouvre le titre : trouver la clé, ouvrir la porte
verrouillée et atteindre la sortie. Pause, Recommencer, Rejouer, Titre et Quitter
fonctionnent aussi en shipping. La [fiche de jeu](docs/PLAYTEST.md) décrit le
contrôle humain de clôture, validé le 1 décembre 2026 avec casque et Xbox Wireless
Controller ; elle distingue les deux parcours complets des deux passages rapides.
Le spike UI est retiré ; les preuves intégrées de police, composition, navigation,
rejeu et shipping restent dans le pipeline requis.
[Plan de tests](docs/PHASE_6_TEST_PLAN.md),
[lot 1 validé](docs/validation/phase-6/lot-1/README.md),
[services et duplication du lot 2](docs/validation/phase-6/lot-2/README.md),
[parcours et captures du lot 3](docs/validation/phase-6/lot-3/README.md),
[clôture validée et mesures CI](docs/validation/phase-6/closure/README.md).
`tools/ci/windows.ps1 audio-latency` (ou `bash tools/ci/linux.sh audio-latency`)
mesure explicitement le périphérique réel en local après bootstrap ; la CI audio
reste sur périphérique factice. Le moteur fournit des voix et composants audio
dans tous les presets ; le [contrat audio](docs/AUDIO.md) distingue décisions
déterministes, sortie SDL et mesure logicielle sur périphérique réel.
Le [contrat d'animation](docs/ANIMATION.md) décrit l'import, les palettes et les preuves.
[Preuves de la cible animée et sonore](docs/validation/phase-5/cible/README.md),
[compatibilité du rig tiers et compléments](docs/validation/phase-5/complements/README.md).
[Écoute physique validée et calibration du préremplissage](docs/validation/phase-5/prefill/README.md).
[Bilan et captures de phase 3](docs/validation/phase-3/FIN_DE_PHASE.md),
[World et codecs](docs/SCENE.md), [preuve analytique de scène](docs/SCENE_VALIDATION.md).
Windows/Radeon et Linux/WSL2 sont requis ; macOS reste manuel best effort,
WARP hors couverture. [Installation des runners](docs/CI_RUNNER.md).

- [Architecture](docs/ARCHITECTURE.md) et [conventions](docs/adr/0002-conventions.md)
- [Dépendances et licences](docs/adr/0001-stack-dependances-licences.md)
- [Chaîne de shaders](docs/adr/0003-chaine-shaders.md), [frame GPU](docs/adr/0004-frame-synchronisation-gpu.md)
- [Plan et résultats CI](docs/PHASE_1_CI.md), [protocole D5](docs/GPU_VALIDATION.md)
- [Pipeline d’assets](docs/adr/0005-pipeline-assets.md), [contrôles](docs/INPUT.md) et [preuves de phase 2](docs/validation/phase-2/README.md)
- Contrats de phase 3 : [scène et sérialisation](docs/adr/0007-scene-entites-serialisation.md), [inputs configurables](docs/adr/0008-inputs-configurables.md)

## Prérequis et bootstrap

Git avec Git LFS (`git lfs install`), CMake ≥ 3.28, Ninja et **Python ≥ 3.12,
requis dès le configure**. Compilateur C++20 avec `std::format` : MSVC récent et
Windows SDK depuis un terminal développeur, LLVM-MinGW UCRT, GCC 13/Clang récent
sous Linux, ou Xcode récent sous macOS. Ajouter les outils au `PATH`.
Les paquets de développement SDL/X11/Wayland/audio/udev nécessaires sous Linux
figurent dans [provision_wsl.sh](tools/ci/provision_wsl.sh) ; `xvfb` permet les tests sans écran.

Construire d'abord les outils de shaders :

```sh
python -m pip install cmake==3.31.6 ninja==1.13.2
python tools/shader_toolchain/build.py --provider official --jobs 3
```

Windows/Linux x64 utilisent les archives officielles DXC **v1.9.2609**, vérifiées
par SHA-256. Sous macOS arm64, remplacer `official` par `source`. SDL_shadercross,
SPIRV-Cross et DXC sont épinglés dans le [verrou](tools/shader_toolchain/lock.json).
Le bootstrap construit, installe et teste le CLI sous
`.cache/shader-toolchain/install/<provider>/bin`. Le configure moteur **ne le
lance jamais** : `SOMNIUM_SHADERCROSS_EXECUTABLE` désigne ce CLI, avec DXC voisin
pour les depfiles. Un outil manquant ou inexécutable provoque une erreur fatale
avec la commande de bootstrap. [SHADERS.md](docs/SHADERS.md) conserve les mesures
et incidents historiques ; le CLI fonctionne sur le runner Windows actuel.

CPM acquiert les bibliothèques aux versions exactes de `cmake/Dependencies.cmake`.
`CPM_SOURCE_CACHE` vaut `.cache/cpm` par défaut ; le premier configure nécessite
Internet. Les caches et le bootstrap CPM sont vérifiés, jamais versionnés.
Le build génère aussi les quatre atlas natifs de Noto Sans depuis le TTF sous
LFS : un outil C++ isolé utilise les en-têtes stb déjà épinglés par CPM. Aucun
programme supplémentaire à installer ; le moteur charge uniquement les produits
JSON/R8 sous `projects/courtyard/bin/assets/fonts/noto` dans le build du dépôt
(ou `bin/assets/fonts/noto` dans un build externe), avec leur licence OFL.

## Compiler et exécuter

Depuis la racine du dépôt, après le bootstrap :

```sh
cmake --preset debug -DSOMNIUM_WARNINGS_AS_ERRORS=ON
cmake --build --preset debug --parallel
ctest --preset debug
build/debug/projects/courtyard/bin/somnium-host --frames 120
```

Sous Windows, ajouter `.exe` au nom de l’hôte. Avec LLVM-MinGW, ajouter au premier
configure `-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++`.
Sous Linux sans écran : `xvfb-run -a ctest --preset debug` ; les tests purement
CPU se sélectionnent avec `ctest --preset debug -LE window`.

Le moteur et ses fixtures se construisent aussi sans le jeu ni l’hôte de la cour :

```sh
cmake --preset iteration -B build/engine-only -DSOMNIUM_BUILD_EXAMPLES=OFF
cmake --build build/engine-only --parallel
ctest --test-dir build/engine-only --output-on-failure
```

Les tests utilisent leurs propres modèles, police et modules de gameplay de
fixture. Le test audio de cycle de vie existe pour cette fixture autonome et,
lorsque les exemples sont activés, pour le vrai module de la cour également.
Le moteur ne reçoit aucune racine d'assets source par définition de compilation :
le lanceur fournit explicitement les racines de développement à `EngineConfig`.

Le backend par défaut est D3D12 sous Windows, Vulkan sous Linux, Metal sous
macOS. `somnium-host --backend vulkan` permet une sélection explicite ; aucune
substitution silencieuse. Sans `--frames`, la croix ferme la fenêtre.
Le mode borné ferme après acquisition d'une frame et vérifie sa soumission.
`--gain 0.5` règle le gain général, `--mute` coupe le son. Le panneau
« Application audio » expose les mêmes réglages, hors scène et historique.
Les portes sonnent à l'ouverture, les pas suivent le déplacement après collision
et l'ambiance est une source spatiale de scène. La [fiche d'écoute](docs/AUDIO_LISTENING.md)
décrit le contrôle humain, distinct des tests déterministes et du mixage factice.
Redimensionnement et minimisation utilisent la taille réelle de la swapchain ;
sans texture, le moteur attend les événements. La présentation VSYNC cadence
la boucle, avec deux frames en vol et aucun délai artificiel. Le pied de l’overlay
affiche le mode SDL réellement configuré ; il ne déduit pas la cadence physique
de l’écran du temps CPU affiché.

L’hôte de la cour charge par défaut `examples/courtyard/assets/scenes/playable.json`, ses modèles originaux CC0
([licences](examples/courtyard/assets/LICENSES.md)) et `examples/courtyard/assets/input/playable.json`.
Le personnage `courtyard-animated.glb` a sept articulations et deux clips LINEAR.
Le jeu résout les clips glTF `idle`/`walk` par nom au démarrage, puis choisit
repos/marche selon le déplacement après collision. Fondu (0,2 s par défaut),
vitesse de référence du cycle et vitesse de rotation sont éditables dans Character.

Le jeu démarre sans argument, dans tous les presets :

```sh
build/debug/projects/courtyard/bin/somnium-host
build/shipping/projects/courtyard/bin/Somnium
```

Entrée ou bouton sud confirme un menu ; clic gauche également. Flèches haut/bas
et croix directionnelle pilotent la sélection. Échap/Start suspendent la partie,
sans couper les sons d’interface ; la scène et l’ambiance restent figées.
Fenêtre minimale 960×540 ; échelles entières 1 à 4, atlas natifs et ancres sur
l’extent réel. En iteration, **Duplicate subtree** copie une porte et ses références
internes, avec annulation/rétablissement et enregistrement.
La cour historique se lance explicitement avec
`--scene scenes/courtyard.json --input input/courtyard.json`.

| Commande | Clavier/souris physiques | Manette |
| --- | --- | --- |
| Déplacement | W/A/S/D (positions Z/Q/S/D sur AZERTY) | Stick gauche |
| Orbite | Bouton droit maintenu + souris | Stick droit |
| Zoom | Molette | Gâchettes |
| Interact | E, près d’une porte | Bouton sud |
| Réinitialiser l’orbite | R | Bouton nord |

Vitesse 3 m/s, diagonale normalisée, déplacement horizontal relatif au yaw de la
caméra (orbite/reset pris en compte dans le même pas). Caméra à 4–30 m, pitch 5–75°. Une porte
s’ouvre à 90° en 60 pas et reste bloquante jusqu’à ouverture complète. L’inspecteur
à droite montre la hiérarchie et les inputs. L’édition est réservée au preset
`iteration`, avec une image moteur partagée et le jeu rechargeable. Les autres
presets gardent leur liaison statique. Les composants sont édités par leurs
codecs, puis enregistrés dans la scène source ; voir le [guide d’itération](docs/ITERATION.md).
Les entrées captées par l’inspecteur ne commandent pas le personnage.

```sh
cmake --preset iteration
cmake --build --preset iteration --parallel
ctest --preset iteration
build/iteration/projects/courtyard/bin/somnium-host --mode edit
```

Sans `--mode edit`, l’hôte de la cour démarre en Jeu. **Stop** restaure l’instantané
d’édition ; **Play** redémarre au tick courant. La caméra d’outil ne fait pas partie
de la scène : bouton droit + souris, W/A/S/D, Q/E vertical et molette.
`iteration-profiling` ajoute Tracy ; sa CI est manuelle et requise aux jalons.
Les instantanés et la sérialisation canonique v2 restent disponibles en shipping.

Le rechargement des shaders s’active avec `--watch-shaders on`. Dans un autre
terminal, `python tools/shaders/watch.py --build build/iteration --config Debug`
surveille HLSL/includes et publie le programme après compilation hors ligne.
Le bootstrap installe aussi le CLI SPIRV-Cross épinglé ; le relancer après une
mise à jour de la recette. Un layout changé demande un redémarrage ; une erreur
conserve le rendu actif et apparaît dans le panneau d’itération.

En Édition, créer/supprimer/reparenter depuis l’inspecteur, choisir un composant
et appliquer son brouillon validé. **Save** écrit la scène v2 canonique par
remplacement atomique ; **Reload** demande un abandon explicite si elle est modifiée.
Save est refusé en Jeu. Les modèles restent des chemins logiques, par exemple
`models/courtyard-wall.glb` ; aucun asset source n’est copié dans le build.
**Undo/Redo** parcourent une pile commune de 16 états/16 Mio, conservée par Save.
Une nouvelle édition invalide Redo ; Reload réussi vide la pile. Le coût de capture
et de restauration est mesuré par action explicite, jamais par frame.

Rejouer les mêmes événements sans injection dans le système :

```sh
build/debug/projects/courtyard/bin/somnium-host --scene scenes/courtyard.json --input input/courtyard.json --replay replays/courtyard.json
build/debug/projects/courtyard/bin/somnium-host --backend vulkan --scene scenes/courtyard.json --input input/courtyard.json --replay replays/courtyard.json --capture-step 345
build/debug/projects/courtyard/bin/somnium-host --backend vulkan --scene scenes/courtyard.json --input input/courtyard.json --replay replays/courtyard.json --capture-step 345 --capture-output /tmp/door
```

Le second mode fige la pose après 345 pas, la présente trois secondes puis ferme.
Le troisième écrit `door.rgba` et `door.json` depuis la frame composée scène + UI,
à la taille réelle de la swapchain, après présentation de la même texture.
Le panneau reste visible, non interactif. Schémas et garanties : [INPUT.md](docs/INPUT.md).

Les chemins sont **logiques et indépendants du répertoire courant**. En mode
DEVELOPMENT (debug/release/profiling et iteration), platform cherche `<exécutable>/assets`
d’abord — les shaders compilés du build — puis `<dépôt>/assets`. Aucun asset
source n’est copié dans le build. Shipping utilise COOKED : **une seule racine**
`<exécutable>/assets`, sans repli vers le dépôt. Un fichier absent ou invalide
provoque un diagnostic, jamais un modèle factice.

En shipping seulement, le build et `cmake --install build/shipping --prefix <dossier>`
placent les fichiers explicitement listés dans `examples/courtyard/assets/playable_manifest.json`
sous `bin/assets/`, avec les shaders et les polices produits hors ligne. Le binaire
construit comme celui installé démarre ainsi sans argument et sans accès au dépôt.
Il s’agit d’une copie à l’identique du niveau, sans conversion ni cuiseur et sans
système de distribution. Les assets sources ne sont jamais copiés en DEVELOPMENT.
Pour une preuve historique shipping, le script prépare séparément la cour,
son mapping et son rejeu dans un dossier de test.
`replays/animation.json` reproduit repos, marche et retour au repos ;
`tools/presentation/capture.py --scenario examples/courtyard/tests/presentation/animation.json
--assets examples/courtyard/assets --scene scenes/courtyard.json --input input/courtyard.json`
emploie les mêmes options `--executable`, `--backend` et `--output` que les autres captures.
Le test shipping vérifie l’échec sans scène, modèle, mapping ou WAV, et enfin le paquet
complet depuis un répertoire courant sans rapport.
Ce staging de test ne remplace pas le cuiseur, ni le `.metallib` requis pour shipping macOS.

Pour capturer le parcours complet shipping (clavier/souris 720p, manette 1080p) :

```sh
python tools/projects/proof_script.py examples/courtyard/tests/presentation/playable.py --executable build/shipping/projects/courtyard/bin/Somnium --backend vulkan --output .cache/playable-shipping
```

L’outil utilise les assets du build shipping, ajoute seulement les rejeux de preuve,
et vérifie les états, les dimensions et l’absence d’ImGui. Les PNG viennent de la
frame composée du moteur après encodage ; aucune entrée système ni image du bureau.
La preuve historique du titre isolé reste disponible dans
`examples/courtyard/tests/presentation/title.py`, lancée par `tools/projects/proof_script.py`.

La chaîne actuelle est glTF/GLB + PNG/JPEG → loaders CPU cgltf/stb_image →
AssetManager typé (Unloaded/Loading/Ready/Failed) → préparation renderer par runtime
→ World JSON → DrawList indexée interpolée. Les WAV PCM entiers mono/stéréo passent
par le loader CPU dédié puis la préparation audio ; leurs chemins suivent les
mêmes racines et demandes comptées. Les sources restent l’autorité ; KTX2/BC, mipmaps, formats cuits,
jobs et rechargement des modèles/textures sont reportés. La lecture boucle sur les retours partiels,
limite chaque fichier à 256 MiB et interdit les chemins natifs ou sortant des racines.

| Preset | Build | UI de debug | Tracy | Validation GPU / sanitizers |
| --- | --- | --- | --- | --- |
| `debug` | Debug | ON | OFF | Debug GPU |
| `release` | Release | ON | OFF | OFF |
| `profiling` | RelWithDebInfo | ON | CPU/mémoire | OFF |
| `shipping` | Release | OFF | OFF | OFF |
| `asan-ubsan` | Debug, Linux/macOS | ON | OFF | Debug GPU, ASan + UBSan |
| `iteration` | Debug, moteur partagé + module game | ON | OFF | Debug GPU, édition et rechargements |
| `iteration-profiling` | RelWithDebInfo, moteur partagé + module game | ON | CPU/mémoire | Édition et rechargements ; job manuel aux jalons |

Chaque preset possède les commandes configure/build/ctest correspondantes.
L’interface de jeu est présente dans **tous** ces presets, y compris shipping.
L'overlay affiche FPS, temps moyen de frame et compteurs de dessins, soumissions
et uploads. `debug_ui` pilote les deux intégrations officielles séparées
`somnium_platform_imgui` et `somnium_gpu_imgui`. Le preset shipping ne construit
ni ces cibles, ni `somnium_imgui`, ni `somnium_debug_ui` ; la CI inspecte le graphe
et les unités compilées, y compris l’absence de l’inspecteur. Les modules encore
sans sources restent sans cible.

## Shaders et preuve de rendu

`somnium_add_shaders()` produit SPIR-V, DXIL, MSL **2.3** et manifeste réfléchi,
avec depfiles sur les includes HLSL transitifs. Entrées `vsMain`/`psMain`, jamais
`main`. Cible moteur macOS **13.3** minimum pour `std::format` avec la libc++ Apple ;
un ancien cache doit être reconfiguré avec `-DCMAKE_OSX_DEPLOYMENT_TARGET=13.3`.
MSL reste explicitement **2.3.0**, compatible avec cette cible. Aucun compilateur HLSL n'est lié
ou livré au moteur ; le driver compile le MSL. Le `.metallib` reste un prérequis
de shipping macOS à réaliser au futur cuiseur (hors phase 4 « Itération »).
`SOMNIUM_VERIFY_SHADERCROSS_LIBRARY=OFF` désactive l'ancienne archive de vérification.

D5 crée un device sans fenêtre, rend une scène RGBA8/D32, relit après une fence
et compare la référence PNG unique sous LFS. Géométrie, seuils et dix sondes
exactes sont dans `engine/gpu/tests/reference_scene.json`.

```sh
python tools/gpu/run.py --executable build/debug/bin/somnium_gpu_offscreen --backend vulkan --output .cache/d5-local
```

Windows : `.exe` et `--backend direct3d12` ; macOS : `--backend metal` ; Linux
sans écran : préfixer par `xvfb-run -a`. Le [passage D5 validé de l'étape b](https://github.com/FoxTimew/Somnium/actions/runs/39593890450)
obtient **zéro pixel différent et dix centres exacts** sur lavapipe/Linux,
Microsoft Basic Render Driver/Windows et Metal/macOS 15, avec couches actives.
La référence et sa provenance sont inchangées pendant les étapes c–e.
Le rendu Metal dépend du runner **macos-15** à cause d'un défaut de validation
shader paravirtualisée sur macOS 26 ; horizon de retrait et procédure de migration
dans le [plan CI](docs/PHASE_1_CI.md). D5 hors écran et captures de présentation
sont des preuves distinctes. Sans device/couche disponible, le résultat publié
est explicitement « non validé ».

La [preuve de skinning du lot 1](docs/validation/phase-5/lot-1/README.md) passe par
le loader glTF et l'extraction réelle : quatre poses analytiques, joint 84,
miroir et normales, **zéro pixel différent** sur D3D12/Radeon, Vulkan/Radeon et
Vulkan/lavapipe. Les captures moteur montrent le personnage au repos et en marche.
Les palettes affines portent au plus 85 articulations dans 4 080 octets ;
animation et codecs restent présents en shipping.

## Qualité, logs et profilage

Le [test cube de phase 2](docs/CUBE_VALIDATION.md) rend le même glTF normal puis
miroir X sur les trois backends. Sa référence analytique est distincte de D5 ;
l’ambiant y reste nul, référence et provenance inchangées. L’hôte de la cour ajoute un
ambiant de 0,15 dans une variante shader et utilise SDR_LINEAR : un seul encodage
sRGB à la sortie. Les tests input/caméra sont entièrement CPU.

La CI requise configure, construit et teste **debug, iteration, release et shipping
sur Windows et Linux**. Elle vérifie D5/cube/scène/skinning, fenêtre,
édition/enregistrement et rechargements ; clang-tidy **18** et ASan/LSan/UBSan
couvrent aussi le moteur partagé et le module sous Linux. Tidy analyse à chaque
push les unités touchées depuis main d'après les depfiles. Profiling statique,
iteration-profiling avec collecteur Tracy et tidy complet sont manuels, exigés
aux points de contrôle et fins de phase. Objectif : chaque job requis sous
50 minutes à cache chaud. [Règles et commandes](docs/CI_RUNNER.md).
macOS reste best effort.
Les captures utilisent le rejeu neutre et la relecture GPU de la frame scène + UI,
sans injection système ni lecture du bureau. Elles sont requises sous Windows
interactif et Linux/Xvfb ; Metal reste manuel. [Démarrer les runners](docs/DEMARRER_RUNNERS.md).
Les preuves et journaux restent sur le disque du runner par run pendant 14 jours ;
les builds sont jetables, purgés par quota de 24 Gio et âge de deux jours, avec
archivage de leurs rapports. Doctor exige 12 Gio libres avant compilation.
Le résumé GitHub indique leurs chemins. Les actions restantes sont épinglées par SHA.

```sh
python -m pip install clang-format==18.1.8
python tools/format.py --check
python tools/check_architecture.py .
python tools/run_clang_tidy.py --build build/debug --tool clang-tidy-18
```

`Log::setLevel` règle le seuil global (Info par défaut).
`setCategoryLevel("gpu", Level::Debug)` remplace ce seuil pour la catégorie exacte ;
`clearCategoryLevel` restaure l'héritage, `Off` désactive les messages concernés.
`Log::write("gpu", Level::Info, "Uploads : {}", count)` utilise `std::format`
après filtrage. L'interface publique ne dépend pas de spdlog.

Le preset profiling active Tracy **0.14.1** : connecter le profiler de même
version à `127.0.0.1`. Zones CPU, hooks mémoire Engine/Platform, compteurs GPU et
groupes de debug SDL sont disponibles ; aucune zone de durée GPU Tracy ni
marqueur PIX spécifique n'est requis.

Sous Linux, après installation de Mesa/lavapipe :

```sh
cmake --preset asan-ubsan -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DSDL_WAYLAND=OFF -DSDL_X11_SHARED=OFF
cmake --build --preset asan-ubsan --parallel
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 python tools/run_sanitizers.py
```

Ce passage utilise X11/Xvfb, lie Xlib et conserve lavapipe chargé jusqu'au contrôle
LSan pour que les racines de caches natifs restent visibles. La détection des
fuites reste active, sans suppression. Wayland n'est pas couvert par ce job.

## Phase 4 — itération

La phase 4 est validée. Les [résultats du spike](docs/HOT_RELOAD_SPIKE.md) sont
archivés ; son code et sa commande CI ont été retirés à la clôture.
Les [ADR-0009 à ADR-0011 et le plan de tests](docs/PHASE_4_TEST_PLAN.md) décrivent
Annuler/Rétablir, le rechargement des shaders et le module de gameplay intégrés.

```sh
# Terminal 1
build/iteration/projects/courtyard/bin/somnium-host --watch-shaders on --watch-gameplay on
# Terminal 2
python tools/shaders/watch.py --build build/iteration --watch-directory build/iteration/projects/courtyard/shader-watch --config Debug
# Terminal 3, après modification du C++ de examples/courtyard/
cmake --build --preset iteration --target courtyard_game_module_publication --parallel 2
```

Ajouter `.exe` à l’hôte sous Windows et utiliser le même environnement MSVC que
pour sa construction. Le watcher shader est externe ; le moteur ne compile rien.
Le module est publié après le lien, puis chargé depuis une copie avec ses symboles.
L’échange conserve le World, les positions, portes et historiques. Une génération
refusée laisse l’ancien programme actif avec son diagnostic. Changer l’ABI moteur
ou atteindre 64 images chargées impose un redémarrage. L’option `iteration` fait
partie de l’empreinte ABI de `ComponentCodec`.

Le [guide d’itération](docs/ITERATION.md) détaille ces commandes, les limites,
les tests et les captures. `shipping` conserve snapshot/v2, sans éditeur,
surveillance, chargeur de module, UI de debug ni dépendance à l’image moteur partagée.
Le [dossier de preuves de fin de phase](docs/validation/phase-4/rechargement/README.md)
réunit les captures, rapports par backend, traces Tracy, durées CI et mesures
de capture/restauration des instantanés.

Les commandes `gameplay-proof` et `iteration-profiling` du
[guide des runners](docs/CI_RUNNER.md) exécutent désormais les preuves du module réel.
