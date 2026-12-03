<!--
Décrit les frontières, les possessions et les échanges prévus pour Somnium.
Document validé ; distingue les contrats du MVP des capacités déjà implémentées.
-->
# Architecture de Somnium

Statut : **accepté**, 20 octobre 2026, avec les arbitrages D1 à D5 ci-dessous.

Les phases 0 à 6 sont validées ; leur clôture utilise une fusion `--no-ff` et un tag sur `main`.
La phase 2 se termine au tag `phase-2` (`bf0976a`, PR #4) ; `main` est la branche
par défaut. Infrastructure auto-hébergée intégrée ; [bilan et preuves](validation/phase-2/FIN_DE_PHASE.md).
Le tag `phase-3` implémente les contrats acceptés des
[ADR-0007](adr/0007-scene-entites-serialisation.md) et
[ADR-0008](adr/0008-inputs-configurables.md). World et ses codecs sont décrits dans
[SCENE.md](SCENE.md) ; extraction/interpolation et preuve hors écran sont raccordées.
Le [point de contrôle intermédiaire](validation/phase-3/README.md) valide les
trois backends hors écran. Input configurable, rejeu, gameplay cible et inspecteur
sont maintenant implémentés ; résultats finaux et limites dans le
[bilan de phase 3](validation/phase-3/FIN_DE_PHASE.md).
Voir les
[ADR-0001](adr/0001-stack-dependances-licences.md) et
[ADR-0002](adr/0002-conventions.md).

## 1. Objectif et périmètre

Le consommateur de référence est un jeu C++ : personnage à la troisième personne,
sol et pièces, collisions AABB dans `examples/courtyard/`, portes articulées autour d'un pivot,
action `Interact`, clavier/souris et manette. Le MVP final charge une scène JSON
et affiche sa hiérarchie dans ImGui. La cour est un banc d’essai ; les capacités du moteur sont consommables par tout projet.

Le manifeste de `examples/courtyard` choisit `scenes/playable.json` et `input/playable.json`.
L’hôte générique lit ce manifeste résolu ; le moteur ne connaît aucun nom de scène du projet.
Le jeu pilote personnage, collisions, portes et caméra racine ; runtime extrait
la scène interpolée et renderer présente avec profondeur, lumière et ambiant.
L’inspecteur affiche la hiérarchie et applique les demandes de TRS au prochain pas.
Windows, Linux et macOS sont les seules plateformes ciblées.

Les conventions mathématiques, de mémoire, d'erreurs et de style sont décrites
dans l'ADR-0002. Leur traduction en constantes aura une seule autorité :
`engine/core/include/somnium/core/conventions.hpp`.

## 2. Arbitrages acceptés

| Référence | Décision |
| --- | --- |
| D1 | Toute dépendance sans release est épinglée par SHA complet, jamais par branche ; cette règle inclut stb et shadercross. |
| D2 | Les backends officiels sont compilés dans `somnium_platform_imgui` et `somnium_gpu_imgui`, cibles séparées activées uniquement par `SOMNIUM_ENABLE_DEBUG_UI=ON` et liées par `debug_ui`. Les sources de platform/gpu ne contiennent aucun include ImGui ni condition UI. SDL_Event reste dans platform (collecte, traduction neutre et intégration privée). Input ne contient aucun include SDL. Aucun type SDL public. |
| D3 | Le MVP charge le MSL produit hors ligne par shadercross. Le travail du driver est autorisé ; aucun compilateur HLSL dans le moteur. Le `.metallib` est reporté au futur cuiseur ; l'ADR-0003 le consigne comme prérequis de shipping macOS. |
| D4 | Pas de zones de durée GPU Tracy. Zones CPU, hooks mémoire, compteurs de draw calls/soumissions/uploads et marqueurs SDL visibles dans RenderDoc/PIX/Xcode. Critère de phase 2 amendé. |
| D5 | Test de rendu hors écran, relecture et comparaison à une référence avec tolérance. Depuis ADR-0006 : Vulkan/lavapipe Linux et D3D12/Vulkan Radeon Windows requis, Metal manuel best effort ; WARP n'est plus couvert. Sans device/couche sur un backend optionnel : résultat explicitement « non validé ». Une absence sur les deux runners requis fait échouer le job. Captures et journaux de validation joints à la PR. |

Les contrats de lecture dans `core`, réalisé par `platform` et injecté par
`runtime`, et de gameplay dans `runtime`, réalisé par le module du projet et assemblé par l’hôte sous
`tools/host`, sont acceptés. Les valeurs initiales de boucle sont acceptées.

`SOMNIUM_ENABLE_DEBUG_UI` est ON dans debug, release et profiling. Le preset
`shipping` le met à OFF. La licence doit être permissive sans copyleft pour le
code incorporé au moteur et à ses outils ; compilateurs et SDK de plateforme
sont hors de cette règle, y compris DXC utilisé comme outil.

## 3. Modules et visibilité CMake

Chaque module moteur ayant des sources réelles a une cible statique `somnium_<module>` et un alias
`somnium::<module>`. Ses en-têtes publics résident dans
`engine/<module>/include/somnium/<module>/`, ses implémentations dans `src/`,
ses tests doctest dans `tests/`.

Exception acceptée par l’ADR-0011 : `iteration` rassemble ces objets dans une seule
image `somnium_engine_shared`. Les façades CMake `_api` propagent uniquement les
interfaces publiques autorisées ; le graphe logique ci-dessous reste vérifié avant
la transformation du lien. Aucun objet/archive moteur n’entre dans le module game.
Les autres presets gardent leurs bibliothèques statiques.

La table décrit les dépendances **directes autorisées**. `PUBLIC` signifie que
des types de la dépendance appartiennent au contrat public ; `PRIVATE` réserve
les détails à l'implémentation. Les bibliothèques tierces sont précisées dans
l'ADR-0001.

| Module | Responsabilité | Somnium PUBLIC | Somnium PRIVATE |
| --- | --- | --- | --- |
| `core` | Logs, erreurs, handles, temps monotone, conventions, instrumentation, contrat de lecture de données | aucune | aucune |
| `platform` | Cycle de vie SDL, fenêtre, événements système, lecture et résolution des chemins | `core` | aucune |
| `gpu` | Enveloppe SDL GPU, ressources, commandes, frame et présentation | `core`, `platform` | aucune |
| `renderer` | Meshes et matériaux GPU, DrawList, passe forward et quads d’interface | `core`, `gpu` | aucune |
| `assets` | Ressources CPU immuables, loaders, handles et états | `core` | aucune |
| `audio` | Voix bornées, spatialisation, conversion et sortie SDL | `core`, `assets` | aucune |
| `scene` | World/EnTT, composants, transforms, hiérarchie et JSON | `core`, `assets` | aucune |
| `input` | Mapping CPU des événements neutres en actions et axes à pas fixe | `core` | aucune |
| `ui` | Layout, texte, interaction et émission de quads neutres, sans état de widget | `core`, `input`, `assets` | aucune |
| `debug_ui` | Contexte ImGui, statistiques, inspecteur et édition | `core` | `platform_imgui`, `gpu_imgui`, `scene`, `input` |
| `platform_imgui` | Backend officiel SDL3 et coopération privée | aucune | `platform` |
| `gpu_imgui` | Backend officiel SDL GPU et coopération privée | aucune | `gpu` |
| `runtime` | Engine, simulation, extraction, interface et correspondance assets/rendu/audio | `core`, `scene`, `input`, `ui` | `platform`, `gpu`, `assets`, `audio`, `renderer`, `debug_ui` si activé |

Les projets consomment `somnium::game_api` via la façade CMake de l’ADR-0017.
`examples/courtyard` porte son code, ses assets, ses tests et son manifeste ;
son namespace C++ est `somnium::courtyard`, ses noms sérialisés restent `game.*`.
La façade construit `<id>_game` statiquement et, en iteration, `<id>_game_module`
à partir des mêmes sources, avec l’adaptateur ABI fourni par l’outil.
`tools/host` fournit l’hôte générique : lecture du descripteur généré, racines,
factory de projet et câblage d’Engine. En iteration il charge le module et
n’embarque pas la bibliothèque du jeu ; en shipping la liaison est statique.
Les mécanismes moteur ont des jeux/scènes de fixture autonomes et se testent avec
`SOMNIUM_BUILD_EXAMPLES=OFF`. Les tests CPU de la cour utilisent l’API publique
et l’hôte de scénarios de l’outil ; la copie hors dépôt passe par les mêmes
commandes build/test. Aucun `main` n’appartient à un module moteur.
Voir [PROJECT_FORMAT.md](PROJECT_FORMAT.md) pour le verrou, les commandes, les
presets IDE locaux et les interfaces de preuve. Le lot export reste à implémenter.

Le contrat Gameplay emprunte World, les inputs et l’extent pendant applicationUpdate
(horloge d’application monotone) et fixedUpdate (simulation suspendable) ;
`emitInterface(const World&, ui::Context&) const` extrait l’interface sans avancer
la simulation. `serviceState` projette pause/contexte depuis World ; `afterRestart`
reçoit un candidat et un motif propre au jeu. Aucun type renderer n’est visible
du jeu. Les hooks, commandes et usages audio portent l’ABI du module à **5**.
Un module construit avec l’ancien contrat est refusé avant ses factories.
Runtime → renderer est PRIVATE, vérifié au configure et par le scanner.

### Gameplay de référence

`SandboxGame` charge ses paramètres depuis les composants `game.Character`,
`game.AabbCollider`, `game.Door` et `game.FollowCamera` de `scenes/courtyard.json`.
Leurs codecs utilisent les lecteurs vérifiés et la seconde passe de références
de scene. Les identifiants d’actions/axes sont résolus dans `start`, jamais dans
le pas fixe. Le personnage se déplace à 3 unités/s, diagonale normalisée :
`MoveX/MoveZ` sont tournés par le yaw de FollowCamera, dans le plan horizontal.
L’orbite et le reset actualisent ce yaw avant le déplacement du même pas ; pitch
et zoom ne changent ni vitesse ni hauteur. Après résolution des collisions, la
caméra suit la nouvelle position. Le mesh enfant s’oriente progressivement dans
la direction du déplacement résolu, par l’arc quaternion court et à vitesse
angulaire bornée, sans faire tourner son volume de collision. Aucun déplacement
contre un mur signifie aussi aucune rotation ni nouveau son de pas.

Les AABB appartiennent uniquement à `examples/courtyard/`, sur des entités racines. La résolution
balaie X puis Z jusqu’au premier plan d’entrée, même pour un grand déplacement ;
elle conserve ainsi le glissement. Une téléportation dans un obstacle est corrigée
par la plus courte sortie horizontale, avec un nombre borné de passes et une
erreur explicite si les volumes restent incompatibles. Aucun module physique moteur.

Une porte conserve son AABB **fermée pendant toute l’ouverture**. `Interact`
sélectionne la porte fermée la plus proche dans sa portée ; le pivot tourne de
90° en une seconde (60 pas). Le collider disparaît des obstacles uniquement à
l’état `Open`. Le battant ouvert est décoratif : aucune collision rotative, fermeture
ou poussée de personnage au MVP. Cette règle est couverte par les tests CPU.

La caméra de suivi est une entité racine pilotée par le jeu, à distance 4–30 unités,
pitch 5–75°, avec orbite souris conditionnée au bouton maintenu et stick droit.
Scene fournit son interpolation comme pour toute entité. Runtime ne contient
ni comportement de caméra ni contenu du jeu. Les modèles originaux CC0 et leur
générateur reproductible sont recensés dans
[`examples/courtyard/assets/LICENSES.md`](../examples/courtyard/assets/LICENSES.md).

Le graphe moteur, lu dans le sens « dépend de », est :

```mermaid
flowchart TD
    platform --> core
    gpu --> platform
    gpu --> core
    renderer --> gpu
    renderer --> core
    assets --> core
    audio --> assets
    audio --> core
    scene --> assets
    scene --> core
    input --> core
    ui --> core
    ui --> input
    ui --> assets
    debug_ui --> platform_imgui
    debug_ui --> gpu_imgui
    platform_imgui --> platform
    gpu_imgui --> gpu
    debug_ui --> scene
    debug_ui --> input
    debug_ui --> core
    runtime --> platform
    runtime --> gpu
    runtime --> renderer
    runtime --> assets
    runtime --> audio
    runtime --> scene
    runtime --> input
    runtime --> ui
    runtime --> debug_ui
    runtime --> core
    game --> runtime
    sandbox --> game
    sandbox --> runtime
```

Il n'existe notamment aucun arc `renderer -> scene`, `scene -> renderer`,
`scene -> gpu`, `assets -> platform` ou `runtime -> game`. `core` ne devient
pas un registre global de services.

Les includes ne sont pas ajoutés globalement à CMake. Les dépendances tierces
sont déclarées `SYSTEM`. `cmake/Architecture.cmake` rejette les liens directs
interdits et les dépendances privées exposées publiquement lors du configure.
Le contrôle d'includes `tools/check_architecture.py` vérifie en CI les frontières
natives et les dépendances entre en-têtes Somnium. Les en-têtes privés de
coopération ne sont pas installés. `SDL.h`, qui peut inclure d'autres
sous-systèmes, n'est pas utilisé comme raccourci pour contourner ces frontières.

## 4. Possession et durée de vie

`Engine` possède les sous-systèmes par valeur ou `std::unique_ptr`. Les
consommateurs reçoivent des références et des vues de durée de vie explicite.
Aucun service locator, singleton moteur ni `std::shared_ptr` n'est introduit.
La façade `Log` reste la seule exception d'état global mutable propre à Somnium.

Le lanceur possède l'instance de gameplay et la conserve pendant l'exécution
d'`Engine`. `runtime` définit le contrat de démarrage, pas fixe et arrêt ; `game`
le réalise. L'appel passe par ce contrat, jamais par un include de `game`.
Les références de scène et d'inputs sont empruntées pour l'appel. L'état moteur,
la registry et les ressources restent possédés par `Engine`.

`Engine` possède plateforme/fenêtre, lecteur, device GPU, renderer, loaders et
gestionnaires de modèles/sons/polices/images, device audio et SceneAudio, contexte d’assets,
World, SceneRendering, UiRendering, UiRenderer, liste de quads préallouée,
cible RGBA16F/profondeur, overlay et boucle. Le jeu conserve les paramètres
d’orbite dans World et modifie le Transform de la caméra racine. SceneRendering est détruit
avant World ; World libère ses demandes avant les gestionnaires d’assets. SceneAudio
et le device audio sont détruits avant SoundManager et platform ; les voix possèdent
leurs propres demandes pendant leur consommation.
L'overlay et les ressources renderer sont détruits avant le device. Tous les modules ont
leurs répertoires et CMakeLists ; aucune cible sans sources réelles ni fonction
factice n’est créée.

À partir des phases suivantes, la création respecte les dépendances. À l'arrêt :
le gameplay cesse d'être appelé, les travaux GPU sont achevés, l'UI et ses
adaptateurs sont libérés, puis les ressources renderer, le device, la fenêtre
et SDL. Une initialisation partielle est nettoyée par RAII. Un destructeur ne
lève pas d'exception ; une fermeture récupérable qui doit être rapportée possède
une opération explicite retournant `Result`.

La simulation s'exécute sur un thread au MVP. Les contraintes documentées de SDL
sur le thread de fenêtre et d'événements sont respectées. Cela n'autorise pas
d'accès implicites depuis n'importe quel thread : les objets ont un propriétaire
et les emprunts ne sont pas partagés simultanément. Les dépendances peuvent
avoir leur propre état interne ou leurs threads, notamment Tracy ; elles ne
constituent pas une promesse de sûreté concurrente du moteur.

## 5. Contrats de données

Ces contrats décrivent les structures et possessions actuellement implémentées.

| Contrat | Contenu et invariants | Propriétaire / emprunteur |
| --- | --- | --- |
| `Result<T>` | Alias de `tl::expected<T, Error>`, y compris `Result<void>` ; erreur typée et diagnostic possédé | retourné par valeur |
| `Handle<Tag>` | Index 32 bits et génération 32 bits ; types distincts par domaine, valeur nulle explicite | valeur copiée, validation par le propriétaire du stockage |
| Lecture de données | Identifiant logique et résultat de lecture d'octets possédés ; aucune notion de chemin OS dans les loaders | contrat minimal dans `core`, implémentation `platform`, injection par `runtime` |
| Asset CPU | Mesh, matériau ou image immuable après `Ready` ; références internes par handles | `AssetManager` ; emprunts bornés au traitement |
| `Transform` | Position, quaternion et échelle locaux ; matrice monde dérivée ; historique nécessaire à l'interpolation | composant plat dans le namespace `somnium`, stocké dans World |
| `AnimationPlayer` | Clips source/destination, horloges doubles non rebouclées et historique de fondu ; indices dans le modèle de MeshRenderer | World ; décisions game, avance scene, extraction runtime |
| `AudioSource` / `AudioListener` | Handle de son, gain source, distances, boucle/lecture/temps ; auditeur unique orienté par son Transform | World ; horloges scene, réconciliation runtime par PersistentId |
| `AudioCommands` | Préparation à froid et événements ponctuels (son, émetteur, ordinal, gain/distances), sans type SDL | Runtime possède ; Gameplay emprunte pendant start/fixedUpdate |
| Hiérarchie | Parent et liens enfants utilisant les identités EnTT ; arbre acyclique, ordre de propagation défini | `scene` |
| Caméra | Entité Camera + Transform interpolé ; vue inverse, projection RH_ZO, aspect de l’extent | World possède ; game pilote la pose ; runtime extrait |
| Draw packet | Matrice monde interpolée, handle renderer de mesh, handle renderer de matériau, clé de tri | stockage réutilisable détenu par `runtime` |
| `DrawList` | Séquence de mesh/matériau/monde et vue de palette affine éventuelle ; `FrameData` porte vue/projection/lumière/ambiant ; aucune registry | `runtime` produit et possède les palettes, `renderer` emprunte jusqu'à la fin de l'enregistrement |
| `QuadList` | Rectangles pixels, texels, couleurs linéaires et UiImageId à génération ; ordre de superposition stable, 4 096 quads au plus | `game` émet via ui ; stockage réutilisé par runtime, emprunt renderer |
| `GameSession` | Écran, police, sélection, armement et répétition ; chemins logiques dans le codec, aucun handle GPU | World ; décisions dans game, snapshot et échange de module exacts |
| État d'input | Actions tenues et transitions, axes, deltas et informations de périphérique utiles | `input` produit, gameplay consulte |
| Frame GPU | Ressources temporaires et commandes d'une frame ; fin par soumission ou abandon contrôlé | `gpu`, emprunts limités à la frame |

### Handles et assets

Un handle ne possède pas sa ressource. Le propriétaire teste l'index, l'occupation
et la génération avant de fournir un emprunt. Une destruction incrémente la
génération avant réutilisation du slot. Le retour à une ancienne génération est
interdit : un slot arrivé à saturation est retiré de la liste réutilisable.
Deux gestionnaires du même type ne s'échangent pas leurs handles.

Une demande d'asset retourne un handle et expose l'état `Unloaded`, `Loading`,
`Ready` ou `Failed`. Une demande irrecevable peut échouer par `Result` avant de
créer un handle ; une erreur de chargement d'une demande acceptée est conservée
avec l'état `Failed`. Au MVP, le chargement synchrone peut atteindre `Ready` ou
`Failed` avant le retour. Les appelants consultent néanmoins l'état.

Les erreurs et les données ne sont pas empruntées au-delà des garanties du
gestionnaire. L'éviction automatique, les jobs de chargement et le hot-reload
ne sont pas implémentés. La destruction contrôlée intervient à une frontière
où aucune extraction ni commande ne référence la ressource.

### Lecture et résolution des chemins

La dépendance `assets -> platform` serait contraire au graphe imposé.
Le contrat de lecture minimal est donc défini dans `core` ; `platform` le
réalise et `runtime` le fournit aux loaders. Les callbacks de lecture de cgltf
passent par ce contrat, y compris pour les buffers et images externes.

`platform` est seul responsable des racines de ressources, du dossier utilisateur
et des chemins physiques. Le moteur ne suppose pas que le répertoire courant
est celui du dépôt, ni qu'une ressource sera toujours un fichier de bureau.
Les données JSON et les shaders peuvent également être fournis comme octets.
Le futur format cuit remplacera la source et les loaders, sans changer les
handles ou les états ; aucun cuiseur ni système de montage n'est écrit au MVP.

Le `FileReader::createDefault` résout dans l’ordre `<exécutable>/assets` (produits
compilés), puis les racines explicites fournies par le lanceur dans
`EngineConfig::dataRoots`. Aucun chemin d'asset du projet n'est compilé dans
platform. L’hôte lit dans le descripteur généré la racine d’assets du projet
en mode DEVELOPMENT. Le preset shipping choisit COOKED :
seule la première racine existe, aucun repli vers le dépôt ni le répertoire courant.
DEVELOPMENT ne copie aucun asset source. En COOKED seulement, le manifeste explicite
`project.json/export.assets` fournit les sources déclarées au build et
à l’installation, octet pour octet ; aucun cuiseur ni format nouveau. Les tests de
racine unique préparent aussi la cour historique dans un dossier temporaire.
FileReader boucle sur les lectures partielles
jusqu'à complétion ; erreur, zéro progression prématuré ou taille supérieure à
256 MiB échouent explicitement. Les tests injectent un flux SDL fragmenté privé.

### Frontière assets / rendu

`scene` conserve des handles d'assets CPU dans `MeshRenderer`. `renderer` possède
ses ressources de mesh et matériau, ainsi que leurs handles typés distincts.
`runtime` maintient la correspondance entre les deux domaines et adapte les
données CPU aux vues de création acceptées par `renderer`.

L'upload a lieu au chargement ou dans une étape de préparation explicitement
séparée, jamais implicitement au milieu du parcours chaud d'extraction. Un asset
non prêt fait échouer le chargement transactionnel ; un shader obligatoire absent fait
échouer le démarrage graphique. Aucun chargement disque n'est déclenché par un
draw packet. Les matériaux de rendu regroupent données et handle de pipeline.

### Scène, persistance et interpolation

`World` possède directement une registry EnTT ; il ne masque pas EnTT derrière
une abstraction d'ECS. Les composants restent des structs plates dans
`somnium`. Les opérations de hiérarchie vérifient les cycles et les parents
invalides ; la destruction supprime le sous-arbre. Création, destruction et
reparentage sont immédiats, interdits pendant un parcours gardé.

Le JSON porte `"version": 2` et des versions de composants ; la lecture v1
passe par la migration explicite décrite dans SCENE.md. Les références
persistées utilisent des identités de scène et des identifiants logiques
d'assets, jamais les bits des handles runtime ni les valeurs brutes d'EnTT.
Le schéma est décrit dans [SCENE.md](SCENE.md). Une version inconnue est une
erreur, sans migration implicite. Les codecs game partagent le résolveur d’IDs
de seconde passe ; un échec libère les demandes d’assets du World temporaire.

Pour l'interpolation, les positions et échelles locales sont interpolées
linéairement, les quaternions par interpolation sphérique normalisée. Les
matrices monde sont ensuite reconstruites dans l'ordre parent-enfant. Mélanger
directement les coefficients de matrices monde ne convient pas aux pivots de
portes. Un nouvel objet, une téléportation ou un changement de parent réinitialise
son historique ; un objet détruit est exclu de l'extraction.

## 6. Événements et intégration ImGui

`platform` collecte SDL, traite le cycle de fenêtre et traduit les périphériques
en `core::InputEvent` : enums Somnium, valeurs brutes, indice du prochain pas.
Sa coopération privée transmet les événements natifs à l’adaptateur ImGui.
La vue neutre est copiée par `input::Input::enqueue` avant le poll suivant.
Input dépend seulement de core ; ni include SDL ni SDL_Event dans ce module,
une interface publique ou les autres modules moteur.

Les cibles séparées `somnium_platform_imgui` et `somnium_gpu_imgui` compilent
respectivement les backends officiels `imgui_impl_sdl3` et `imgui_impl_sdlgpu3`.
Elles ont accès aux en-têtes privés de coopération de `platform` et `gpu` et
sont liées par `debug_ui`. Les sources de `platform` et `gpu` ne contiennent
aucun include ImGui ni `#if` lié à l’UI. Les cibles d’intégration n’existent
que si `SOMNIUM_ENABLE_DEBUG_UI=ON` ; leurs dépendances ne créent aucun cycle.

`debug_ui` possède le contexte, construit l’overlay et utilise les façades
d’intégration sans type SDL. Les pointeurs natifs demeurent dans la coopération
privée. La phase 1 initialise contexte, adaptateur plateforme puis adaptateur GPU.
Elle affiche FPS/temps moyen et compteurs draw calls/soumissions/uploads ;
l’inspecteur ajoute hiérarchie, sélection, TRS locaux et inputs en lecture seule. Les en-têtes publics des adaptateurs
ne contiennent aucun type SDL. Le scanner teste aussi les violations synthétiques
de D2 ; la CI shipping vérifie les cibles et la base de compilation.

Les événements de relâchement, perte de focus et déconnexion sont conservés.
Le mapping JSON est compilé avant start en IDs stables ; seules les valeurs et
les IDs circulent dans les pas fixes. Le panneau lit les états sans les consommer.
L’entrée en capture UI libère les actions concernées une seule fois, ignore les
nouveaux appuis/deltas et attend une pression fraîche après sortie. Le routage
ne perd ni ne rejoue les transitions pendant les frames sans pas ou le rattrapage.

Le rejeu JSON versionné est une source de `core::InputEvent` dans platform, livrée
à chaque frontière de pas. Il écarte les entrées physiques de gameplay et désactive
l’interaction avec l’inspecteur ; le cycle de fenêtre reste actif. Les scripts de
capture relisent la texture composée scène + UI à l’extent de la swapchain,
copiée vers celle-ci avant soumission, sans lecture du bureau ni injection système.
Windows interactif est requis, Linux utilise Xvfb ; Metal est
best effort sur un runner hébergé. Détails : [INPUT.md](INPUT.md).

## 7. Boucle et flux d'une frame

La boucle appartient à `runtime` ; le gameplay fournit ses mises à jour fixes.
L'horloge monotone de `core` exprime les durées en secondes.

Au démarrage, sandbox fournit le chemin de scène et la table de codecs (moteur
puis ajouts game). Runtime charge le World transactionnel via le lecteur et le
contexte d’assets, compile le mapping, appelle
`Gameplay::start(World&, const StartContext&)` (mapping, tick courant et AudioCommands),
propage et prépare les ressources GPU et PCM avant de reprendre le device audio.
En iteration, le démarrage Édition omet start et reste muet. `requestModel`, `camera()` et les réglages de rendu ont quitté le
contrat Gameplay ; modèle, lumière, ambiant et fond proviennent du JSON.

1. Platform collecte les événements natifs, transmet les événements à son adaptateur
   ImGui et produit les entrées neutres horodatées. Fermeture et suspension sont traitées.
2. Mesurer le delta ; debug_ui construit l’UI CPU depuis World et le dernier état
   d’input. Runtime applique la demande neutre de capture, puis met en file les
   événements différés du poll précédent et ceux du poll courant, dans cet ordre.
3. Pour chaque pas fixe : demander le rejeu éventuel à platform, `input.advance(tick)`,
   appliquer les commandes d’iteration sur un World candidat.
   En Jeu, ouvrir la collecte audio et appeler `applicationUpdate` ; valider son
   lot de commandes, capturer/restaurer le départ ou appliquer pause/reprise.
   Seulement si la simulation tourne et sans capture/restauration à cette frontière,
   appeler `World::beginStep`, `fixedUpdate` avec le tick de simulation, puis avancer
   les horloges d’animation et des sources. En Édition, mettre à jour la caméra
   d’outil. Après `World::propagate`, avancer les voix logiques autorisées, réconcilier les
   sources par ID et émettre les sons ponctuels avec les positions monde finales.
   Seul game exécute déplacement, collisions, portes et caméra. Chaque transition
   et impulsion n’est consommée qu’une fois. Le contexte final est publié au pas
   d’application suivant ; démarrage, restauration et échange de module réappliquent
   la neutralité. Les détails transactionnels sont dans [GAME_SERVICES.md](GAME_SERVICES.md).
4. SceneRendering prépare les nouveaux handles de Model et retire les ressources
   inutilisées avant enregistrement ; matrices, draws et scratch renderer sont réservés.
   UiRendering réconcilie les demandes de polices/images et leurs bindings GPU.
   SceneAudio remplit les files de sortie même lorsqu’aucun pas fixe n’a eu lieu.
   Le device est suspendu avec la simulation pendant la minimisation et le gel de capture.
5. Acquérir command buffer puis swapchain par `SDL_WaitAndAcquireGPUSwapchainTexture`,
   VSYNC, deux frames en vol. Le second poll met les entrées en attente jusqu’à la
   prochaine décision de capture UI. Une fermeture après acquisition soumet toujours.
6. Sans texture, soumettre sans rendu et attendre un événement. Au resize, recréer
   RGBA16F et D32 à l’extent acquis, différer les libérations selon ADR-0004.
   Après un pas fixe ou un resize, game réémet sa QuadList par le contexte ui ;
   sinon runtime réutilise la liste dérivée précédente.
7. Interpoler les TRS locaux (lerp/slerp court), recomposer parent avant enfant,
   caméra et lumière comprises. Vue inverse, `perspectiveRH_ZO`, aspect acquis ;
   DrawList = monde interpolé × instance glTF. Pour un skin, interpoler aussi les
   horloges et le fondu, échantillonner la pose puis produire monde joint × inverseBind
   dans les palettes de frame ; le transform du nœud mesh skinné est ignoré.
   Buffers pmr réutilisés ; renderer
   ne voit jamais World. Une pause de partie ou un rejeu figé utilise alpha=1 ;
   la frontière de pause copie courant vers précédent sans finaliser un fondu.
8. Enregistrer renderer puis UiRenderer dans RGBA16F : textures sRGB → facteur
   × (Lambert + ambiant), sortie scène bornée à [0,1], puis UI prémultipliée.
   Résoudre une seule fois vers SDR_LINEAR, dessiner debug_ui sur cette cible
   encodée, soumettre, présenter et marquer Tracy ; aucune attente artificielle.

Sur demande explicite de capture, après un frame figé stabilisant l’UI (deux en
Édition pour le défilement de la sélection), le suivant utilise une cible couleur
possédée au format/extent acquis.
La résolution linéaire puis l’intégration debug_ui visent cette cible ; copie
vers swapchain avant soumission, relecture par transfer buffer après fence.
Le sandbox écrit RGBA8 sRGB et métadonnées ; aucun contenu de bureau n’est lu.
Cette attente GPU est limitée aux captures/outils, pas à la boucle interactive.

Le test cube garde un ambiant nul et le chemin Lambert/encodage original :
référence et sondes inchangées ; seul le SHA de la source HLSL étendue a été
actualisé dans sa provenance, avec accord explicite. L’ambiant non nul sélectionne une variante de
shader avec uniforme de frame PS b2 ; le sandbox utilise 0,15. Chaque variante
possède les windings CCW/CW nécessaires aux instances de déterminant négatif.

Valeurs initiales acceptées : pas fixe `1/60 s`, delta entrant plafonné à
`250 ms`, maximum de huit pas par itération. Après ce maximum, les pas entiers
excédentaires sont abandonnés et comptés, en conservant le reste fractionnaire.
Cette perte de temps de simulation est visible dans les diagnostics. Aucun
pas variable n'est substitué au pas fixe. Une reprise après suspension
réinitialise la mesure du temps plutôt que de rattraper toute la suspension.

Une action pressée entre deux pas fixes est mémorisée jusqu'au prochain pas et
consommée une seule fois. Un état tenu reste disponible pour chaque pas ;
les deltas souris ne sont pas répétés à chaque pas de rattrapage. Une frame sans
simulation ne perd pas les transitions. Ces politiques sont testées sur CPU en
phase 3 ; une perte de focus réinitialise les états sans touche bloquée.

Les conteneurs chauds sont réservés avant la scène, réutilisés et, lorsque
pertinent, de type `std::pmr`. Une croissance déclenche une étape documentée de
montée en charge. Input et file différée réservent 128 événements, avec croissance
exceptionnelle journalisée. Le jeu réserve ses listes depuis la scène ; l’inspecteur
réutilise sa pile de hiérarchie. Les demandes d’édition allouent seulement lors
d’une interaction utilisateur, hors simulation ordinaire. La DrawList est figée pendant sa consommation ; le stockage
reste valide jusqu'à la fin de l'enregistrement au MVP. Un futur thread de rendu
devra transférer ou doubler ce stockage et différer les libérations de ressources,
sans changer le contenu des packets.

## 8. Validation et séquencement

| Phase | Capacités ajoutées | Preuves exigées |
| --- | --- | --- |
| Jalon documentaire | Architecture, stack et conventions | Accepté avec D1 à D5 |
| 0 | CMake/CPM, conventions codées, core, platform, boucle runtime, game et sandbox | Build sans warning, tests Result/handles/accumulateur, fenêtre locale et fermeture, matrice CI et sanitizers Linux verts |
| 1 | GPU, chaîne de shaders hors ligne, triangle, UI | Backends réellement exécutés, validation GPU, tests de ressources et shaders, ADR-0003/0004 |
| 2 | Assets CPU, rendu de mesh texturé, caméra via input | Modèle de référence, orientation et textures correctes, Tracy CPU/mémoire, compteurs et marqueurs GPU selon D4, ADR-0005 |
| 3 | World, hiérarchie, JSON, extraction, interpolation, mapping complet, gameplay de référence | Tests de hiérarchie/round-trip/extraction/interpolation, personnage bloqué par les murs, portes à pivot et inspecteur, ADR-0007/0008 |

Chaque module implémenté dispose de sa cible de tests doctest sous `tests/`.
L'[ADR-0006](adr/0006-ci-auto-hebergee.md) fixe la CI : Windows/Radeon et
Linux/WSL2/lavapipe requis, macOS manuel best effort, WARP non couvert. Les mêmes
scripts locaux/CI conservent caches et preuves sur disque, avec rétention de 14 jours.
Les tests n'instancient pas de GPU pour vérifier les contrats purement CPU.
Le test de fenêtre borné en CI ne remplace pas le contrôle visuel local ;
l'exécution ASan doit couvrir les chemins réellement exercés, sans prétendre
valider un backend non exécuté.

La CI automatique couvre configure, build, CTest et clang-format sur Windows/Linux,
en debug/iteration/release/shipping ; profiling statique et iteration-profiling
sont manuels, exigés aux points de contrôle et fins de phase. ASan/UBSan et
clang-tidy 18 sont requis sur Linux : tidy sélectionne les unités touchées depuis
main via les depfiles du build ; le job manuel analyse tout. Configuration/version
tidy modifiée ou en-tête supprimé force l'analyse complète (ADR-0006).
Le workflow macOS reste manuel, best effort. La fenêtre Linux est testée sur X11
avec Xvfb ; Wayland n'est pas exercé par ces jobs. Les presets sont `debug`,
`release`, `profiling`, `shipping` sans UI de debug ni outils (mais avec l'UI de jeu)
et `asan-ubsan` sur Linux/macOS.
Le README décrit les commandes de build et les prérequis
shadercross/DXC/SPIRV-Cross. Le CLI de shaders lié à DXC et sa validation
appartiennent à la phase 1 ; phase 0 compile l'archive shadercross hors moteur.

Le socle initial de `main` contient les trois documents acceptés, un README,
`.gitignore` et `.gitattributes` avec Git LFS. Il conserve le commit documentaire
antérieur. `phase/0-fondations` est avancée sur ce socle avant toute implémentation.
Les étapes cohérentes sont commitées et poussées, puis leur CI consultée.
La validation de fin de phase 0 autorise le rebase sur `main`, puis le merge
`--no-ff` et le tag `phase-0` après une nouvelle CI verte. La branche
`phase/1-gpu-shaders` part du commit de fusion. Les validations des phases
suivantes restent distinctes.

### Phase 1 — périmètre et compléments de revue

Point de contrôle du 21 octobre : le spike isolé sur
`feat/shader-toolchain-spike` prouve le CLI shadercross lié à DXC sur les trois OS.
Les [ADR-0003](adr/0003-chaine-shaders.md),
[ADR-0004](adr/0004-frame-synchronisation-gpu.md) et le
[plan CI](PHASE_1_CI.md) sont **acceptés** avec les ajustements du 21 octobre, avec détails dans
[SHADERS.md](SHADERS.md) et [GPU_VALIDATION.md](GPU_VALIDATION.md).
Les étapes a/b sont validées : génération CMake avec depfiles et manifeste
réfléchi, chargement via `ByteReader`, ressources GPU typées et test D5 sans fenêtre.
Les étapes c/d/e ajoutent :

- API `beginFrame` / `acquireSwapchain` / `recordPass` / `submitFrame` ;
  `finishFrame` annule seulement sans texture acquise. `renderOffscreen` compose
  cette API. `PipelineDescription` décrit formats couleur/profondeur, vertex
  layout et états ; D5 et triangle utilisent la même création de pipeline.
- Destruction pendant l'enregistrement : handle invalidé immédiatement, appel
  SDL de libération différé après soumission/annulation. La réutilisation du
  slot ne libère pas prématurément l'ancien objet ; tests CPU et D5 le vérifient.
- Présentation SDR/VSYNC à deux frames en vol, traitement resize/minimisation,
  fermeture après acquisition et suppression de l'attente artificielle.
- Deux intégrations ImGui séparées, pilotées par `debug_ui`, overlay de statistiques
  et vérification effective de l'exclusion UI du preset shipping.
- `Log` : seuil global Info, surcharge par catégorie exacte, niveau Off,
  `std::format` seulement après filtrage ; minimum macOS 13.3 accepté pour libc++
  Apple, MSL 2.3 explicite conservé. Aucun spdlog public. Tests de seuils,
  formatage et sortie réelle. Lecture partielle testée via un flux SDL privé.
- Actions GitHub épinglées par SHA, release sur les trois OS, clang-tidy 18 et
  analyse de toutes les unités Somnium ; archive historique shadercross optionnelle
  et OFF par défaut. Aucun configure ne lance le bootstrap des outils.

La référence PNG LFS commune, sa provenance, les seuils, la géométrie et les dix
sondes de D5 restent sous `engine/gpu/tests/`, inchangés. Le [protocole](GPU_VALIDATION.md)
et le [plan CI](PHASE_1_CI.md) distinguent rendu, compilation et présentation.
Lavapipe/Linux, Microsoft Basic Render Driver/Windows et Metal/macOS 15 passent
D5 avec zéro pixel différent et les couches de validation actives ; Vulkan et
D3D12 passent aussi sur la Radeon locale. NDC/UV/culling/profondeur sont confirmés dans l'ADR-0002.

Le runner **macos-15** reste nécessaire à la validation Metal : macOS 26 reproduit
un défaut de validation shader sur un programme SDK indépendant. L'horizon de
retrait annoncé et les conditions de migration figurent dans le plan CI.
Aucun diagnostic sans validation shader ne remplace la preuve exigée.
Les groupes de debug SDL suffisent ; aucun marqueur PIX spécifique n'est requis.

Les [pièces de présentation](validation/phase-1/README.md) montrent triangle,
overlay, resize et minimisation/restauration : Vulkan/D3D12 locaux, Metal en CI.
La capture Metal du runner est acceptée comme substitut local le 21 octobre 2026.
La validation finale exige la CI verte du SHA présenté dans la PR.
Un backend sans device/couche CI est « non validé » et exige la preuve locale
prévue par D5. La fusion `--no-ff` et le tag de phase restent soumis à l'accord
de fin de phase. ADR-0003/0004 tiennent chacun en une page ; leur ligne « Preuves »
recense uniquement les validations restantes.

## 9. Extensions réservées

Le [point de contrôle de phase 2](CUBE_VALIDATION.md) implémente déjà les extensions
GPU (indices, bindings, uniforms, formats sRGB), les loaders CPU et AssetManager,
puis renderer et l'adaptateur privé `runtime::ModelRendering`. Le renderer possède
meshes, textures et matériaux derrière des handles avec génération ; le runtime
produit la DrawList depuis les primitives et matrices monde importées. Sa capacité
de scratch est réservée au chargement ; aucun accroissement implicite dans record.
`FileReader` résout les racines ordonnées et ne replie que sur NotFound ; le preset
shipping sélectionne COOKED et exclut la racine du dépôt. Tests CPU et vérification
du graphe shipping accompagnent le cube hors écran et les captures interactives.
Le jalon cube est validé ; le triangle est remplacé, input et caméra orbitale
sont implémentés. `scene` et l’extraction interpolée sont maintenant raccordés. L'[ADR-0005](adr/0005-pipeline-assets.md) fixe ces contrats.

La phase 3 raccorde World/EnTT, codecs extensibles par game, IDs persistants,
interpolation locale, mappings compilés, rejeu et inspecteur. La cible jouable
est dans `examples/courtyard/` ; les composants AABB, portes, personnage et caméra se sérialisent
sans modifier les codecs moteur. La preuve analytique de scène et les tests CPU
précèdent le gameplay. Les phases suivantes attendent une nouvelle validation.

| Extension hors MVP | Frontière préservée dès maintenant |
| --- | --- |
| Jobs et rendu sur un autre thread | Possession explicite, données extraites autonomes, aucune lecture de World par renderer |
| Arènes | Conteneurs `std::pmr` réutilisables ; aucune arène custom aujourd'hui |
| Render graph, ombres, PBR | Passe forward isolée, données de matériau et pipeline |
| Cuiseur, formats binaires, textures compressées, asynchrone | Lecture injectée, loaders par type, handles et états |
| Éditeur complet : gizmos, prefabs, navigateur | Édition de base par codecs et inspecteur séparé dans iteration |
| Rechargement des modèles/textures et modules moteur | Identité d'asset stable ; shaders et module game seulement au périmètre de la phase 4 |
| Contextes d'input et modes partageant une source | IDs résolus à la configuration ; une source physique, une destination au MVP, condition limitée aux deltas pendant une action maintenue (ADR-0008) |
| Bus audio, effets, formats compressés, musique en flux, HRTF | Voix et sortie SDL confinées dans audio ; décisions du jeu séparées du device |
| Tilemaps 2D | Emplacement futur `engine/tilemap`, données sans dépendance GPU |
| Réseau | Emplacement futur `engine/network`, câblage dans runtime |
| Consoles | Adaptateurs plateforme et GPU confinés, aucune supposition de fichiers desktop dans les loaders |

Les emplacements tilemap/network sont réservés dans ce plan uniquement. Aucun
module vide, système physique ni scripting n'est ajouté.

## 10. Phase 4 — contrats acceptés, intégration par lots

Les phases 0 à 3 sont fusionnées et taguées. [AGENTS.md](../AGENTS.md) remplace
l'ancien découpage de la phase 4 : l'itération précède le cuiseur d'assets.
Le [spike](HOT_RELOAD_SPIKE.md) est archivé et retiré de l’arbre à la clôture.
Ses preuves sont remplacées par celles du module intégré. Les [ADR-0009](adr/0009-instantanes-edition-enregistrement.md),
[0010](adr/0010-rechargement-shaders.md) et [0011](adr/0011-module-gameplay.md)
fixent instantanés/édition/sauvegarde, rechargement des shaders et module du jeu.
Le [plan de tests](PHASE_4_TEST_PLAN.md) fixe les preuves avant chaque passage.

L’édition de base est validée ; les rechargements sont intégrés aux lots 3 et 4.
Gizmos, sélection dans la vue, prefabs, scènes multiples, navigateur
d'assets, hot-reload modèles/textures ou modules moteur restent reportés. Le
cuiseur, l'empaquetage shipping, KTX2/BC, mipmaps et metallib restent également
reportés ; metallib demeure un prérequis de shipping macOS. Les contextes d'input
génériques ne sont pas introduits par les modes exclusifs de l'outil.

Le format v2 quaternion, la migration v1 et les contrats sont acceptés.
WorldSnapshot et la sérialisation canonique appartiennent à scene dans tous les
presets, shipping compris. Les outils seuls dépendent d'iteration. Les lots 1
à 3 ont été validés avec moteur et jeu statiques ; le lot 4 introduit le partagé
dans iteration. Le point de contrôle édition/enregistrement est validé.

Le lot 1 implémente cette séparation : `scene::snapshot/restore`, migrations
v1→v2 des codecs et frères canoniques, puis `runtime::IterationSession` privé.
Une commande Play/Stop est consommée avant le pas fixe. En Édition, le tick des
services avance, mais seul l’input de l’outil est consommé ; aucun appel gameplay.
En Jeu, seul le gameplay consomme les actions et l’état d’input de l’outil n’existe
pas : aucun second mapping dans le chemin chaud. Il est créé au tick de Stop,
sans reprendre les transitions antérieures ; les touches déjà tenues doivent
être relâchées puis pressées pour commander l’outil. L’état du jeu continue de
consommer ses événements, sans transmettre les transitions inactives au jeu. Debug_ui
possède la caméra d’outil ; l’extraction adapte sa pose sans l’ajouter à World.
Les candidats de Play/Stop acquièrent les assets avant de remplacer le World
actif, et un start refusé laisse l’édition intacte. StartContext fournit le tick
courant ; les références durables du jeu sont des PersistentId.

Le lot 2 ajoute `runtime::EditSession` et des commandes JSON par ID, communes à
l’inspecteur et au rejeu d’édition versionné. Les actions explicites reconstruisent
un candidat par les codecs. Les opérations structurelles passent par World ;
les références et assets sont validés avant l’échange. Les modèles supprimés ne
conservent aucune demande dans le World publié, et SceneRendering retire son cache
GPU avant l’enregistrement de la frame suivante. Les historiques inchangés sont
conservés ; TRS/parent édités synchronisent uniquement leur branche.

Debug_ui affiche un brouillon générique de composant, ses défauts et ses indications
de champs en données. La conversion quaternion→Euler n’est qu’une vue, sans
réécriture avant une modification explicite. La caméra d’outil et la sélection ne
sont jamais dans le fichier. Play/Stop, création, suppression de sous-arbre,
reparentage, nom, composants et réglages sont consommés en frontière de pas.
Le jeu ne reçoit ni commande d’éditeur ni type renderer.

`platform::SourceFiles`, compilé seulement dans iteration, borne l’écriture à une
racine source absolue obligatoire, injectée par le lanceur. Ses replis de lecture
ne deviennent jamais des destinations d'écriture. Save est refusé en Jeu ; en Édition, il vérifie les octets
observés, écrit et synchronise un temporaire voisin exclusif, revérifie la source
puis la remplace atomiquement. Le contrôle de modification externe est optimiste,
pas un verrou interprocessus. Reload exige un abandon explicite si dirty et valide
un candidat avant de remplacer World. Deux Save sans changement conservent les
mêmes octets. Les sources ne sont pas copiées dans le build.

L’éditeur n’effectue ni sérialisation, ni accès disque, ni allocation de commandes
dans la boucle lorsque ses outils sont inactifs. Les transactions explicites et
le dessin de brouillons en Édition allouent ; la préparation des nouveaux modèles
peut agrandir les réserves hors enregistrement GPU. Annuler/Rétablir échangent
des instantanés sur une pile commune bornée à 16 états/16 Mio, après validation
du World candidat ; un échec conserve curseur, monde et demandes d’assets. Une
nouvelle édition coupe la branche redo ; Save conserve la pile et actualise la
base canonique dirty, Reload réussi la vide. Les états les plus éloignés du
curseur sont évincés ; une opération dépassant seule 16 Mio est refusée.
Le benchmark CPU mesure capture et restauration par action, en CI et dans
les jobs manuels iteration-profiling requis aux jalons.

Le lot 3 ajoute une publication hors ligne par programme : le CLI SPIRV-Cross
épinglé décrit les types et dispositions, en complément des compteurs
shadercross. Les vertex statique/skinné et les deux variantes fragment du modèle sont regroupés
avec leurs formats et réflexions dans une génération immuable ; le manifeste atomique est publié en
dernier. Le watcher Python relance la cible CMake après modification des sources
ou includes ; il ne fait pas partie du moteur. Sur `--watch-shaders on` seulement,
`platform::FileWatch` sonde manifeste et statut à 4 Hz. Runtime traite les nouveaux
octets avant le pas fixe et toute frame GPU. Renderer vérifie chemins, empreintes
et signature structurelle, conserve les octets vérifiés puis recrée les huit
pipelines dépendants dans leur format courant. L’échange est global au programme ;
un refus conserve le rendu et alimente le diagnostic de debug_ui. Un layout changé
demande explicitement un redémarrage. L’ancien programme reprend après une
publication valide ; aucune surveillance ni source de rechargement dans shipping.

Le lot 4 ajoute `runtime::ReloadableGame`, proxy stable réalisant Gameplay. Son
registre de codecs garde une adresse stable, tandis que ses fonctions et son
instance sont remplacées. `platform::ModuleLoader` reste un service neutre de copie,
chargement et recherche de symbole SDL ; manifeste, ABI et transaction sont dans
runtime. Une publication immuable Python externe contient le binaire et ses symboles
avec empreintes ; seul son manifeste est remplacé en dernier. La sortie du linker
n’est jamais chargée directement. Le jeu ne voit ni renderer ni ImGui.

Au prochain pas, runtime appelle stop, capture World, détruit Gameplay, retire
codecs et stockages (`registry.reset`, pas clear), puis construit un candidat avec
les nouveaux codecs. Le World retiré reste inerte et possède les demandes d’assets
jusqu’au succès. Les instantanés d’édition et d’annulation sont aussi validés avec
les nouveaux codecs. Start reçoit le tick courant ; propagation puis publication
précèdent extraction et enregistrement GPU. En Édition, start/stop valide un candidat
et l’état d’édition intact est restauré. Un échec reconstruit l’ancien jeu depuis
l’instantané, sans rejouer les inputs ; une perte environnementale empêchant aussi
ce retour arrière arrête explicitement le moteur avec les deux diagnostics.

L’ABI vérifiée avant factory couvre le build moteur, le compilateur, la bibliothèque
standard, les options et les tailles/alignements, dont `ComponentCodec.editor`
conditionnel à iteration. Exports de fonctions explicites, pas de données exportées
ni d’état mutable inline/statique public. SDL est partagé pour les hooks des hôtes
de tests ; Tracy est un client partagé unique en profilage. Les types game sont dans
un namespace de génération non inline (Clang omet l’inline dans le nom EnTT), les
noms des codecs persistants sont stables. Hors World, seul PersistentId est durable.

Les images sont conservées jusqu’à la sortie, avec un plafond de 64 puis diagnostic
« redémarrage requis ». Aucun ancien callback n’est actif ; les descriptions Tracy
peuvent encore désigner les images inertes. Debug_ui affiche le nombre et les octets
de fichiers retenus, ainsi que les erreurs. Sans surveillance activée, aucun sondage
disque ; les transactions allouent uniquement sur action/publication explicite.
Les tests contrôlent l’absence d’objets moteur dans game et, après installation
shipping, l’absence d’UI de debug, d’outils, de module et d’import de l’image moteur partagée.
Les [preuves intégrées](validation/phase-4/rechargement/README.md) rassemblent les
résultats Windows/Linux, les captures moteur et les mesures de coût ; les références
analytiques D5/cube/scène des phases précédentes restent inchangées.

## 11. Phase 5 — animation et audio

Le lot 1 conserve les frontières : skins, topologie et clips sont des données CPU
immuables dans assets ; scene expose échantillonnage, mélange, palette et horloges.
Un modèle animé reste une entité avec MeshRenderer et AnimationPlayer. Les codecs
et instantanés fonctionnent dans tous les presets, shipping compris. Aucun type
renderer ni décision de clip ne rejoint le contrat Gameplay.

Runtime prépare les layouts statique/skinné, puis extrait les palettes affines
interpolées. Sa réserve contient 64 palettes de 85 joints (255 Kio), réutilisées
entre primitives d'une même instance/skin. Chaque draw emprunte au plus 4 080
octets dans cette réserve, immuable pendant l'enregistrement. Renderer choisit
parmi huit pipelines : statique/skinné, Lambert/ambiant, winding normal/miroir.
Les constantes et layouts de transfert sont contrôlés en C++ et dans la réflexion
HLSL ; gpu refuse les uniforms dépassant 4 096 octets.

Le personnage original possède sept articulations. Game choisit repos/marche
selon la vitesse après collision, règle la vitesse de lecture et demande un fondu
(0,2 s par défaut). Une collision bloquante conduit au repos ; un retour pendant fondu
échange ses deux clips et horloges sans rupture. Les rôles repos/marche sont résolus
par les noms glTF `idle`/`walk` dans start ; un nom absent ou ambigu échoue.
La vitesse de référence du cycle, la durée de fondu et la vitesse angulaire sont
des champs sérialisés/éditables de Character. Les deux contacts du cycle sont
calculés par franchissement de phase sur l’intervalle ouvert à gauche ; un grand
pas conserve leurs ordinaux, un dépassement des 32 événements échoue explicitement.
Le chemin, le gain et la portée des sons de pas et de porte sont dans Character
et Door ; les versions précédentes migrent avec sons désactivés. Un Interact
valide émet une fois avant le passage Closed → Opening. La boucle d’ambiance est
une AudioSource indépendante ; la caméra de suivi porte l’AudioListener.

La preuve analytique intégrée passe par les vrais loaders et vérifie le joint 84,
les influences multiples, le miroir, les normales et leur repli singulier. Les
références D5/cube/scène antérieures restent inchangées. Les détails du format,
des bornes et des commandes figurent dans [ANIMATION.md](ANIMATION.md).

Audio possède 32 voix à génération et leurs SDL_AudioStream précréés. Le moteur
reste sur le fil principal ; SDL mixe et sort le son sur son propre fil. Aucun
callback applicatif n’est installé en production. Les WAV PCM sont préparés à froid
en stéréo float 48 kHz ; deux blocs de 1 024 frames par voix suffisent en régime
normal. Les décisions et durées logiques restent déterministes au pas fixe,
indépendamment du retard du périphérique. Les sources spatiales sont mono ;
atténuation linéaire et panoramique simple utilisent la position et la droite de
l’auditeur, sans dépendance du renderer vers audio ou scene.

AudioSource/Listener passent par les codecs, les lecteurs vérifiés et les demandes
transactionnelles de World. SceneAudio conserve ses voix lors d’un World reconstruit
si ID, son, boucle et temps sont identiques. Un seek explicite les remplace ;
Arrêter les coupe. Les événements ponctuels sont bornés et dédupliqués par
(tick, ID, ordinal). Gain général/coupure sont des réglages d’application, hors
World et historique, modifiables par options et UI ; seul le gain source est sérialisé.

Les opérations bloquantes prévues préremplissent ponctuellement les voix actives :
`min(2 × p95 de référence Windows/Linux, 2 s)` = 1,628 s avant échange de module,
250 ms avant transaction de scène. La calibration utilise le vrai jeu et son
historique complet ; la CI recontrôle la continuité. La file normale reste à 42,67 ms et l’excédent
se vide après l’opération. Ce coût et le retard spatial temporaire sont documentés
dans [AUDIO.md](AUDIO.md), avec les preuves de mix exact, allocation nulle stabilisée,
continuité du postmix et mesure logicielle de latence sur périphérique réel.

## 12. Phase 6 — premier jouable

Les ADR-0014/0015/0016 fixent UI, contextes et services de partie.
Le jeu possède ses écrans, son objectif et ses commandes ; runtime les orchestre.
Échelles entières 1–4 avec un atlas précalculé par échelle, glyphes pixel pour
pixel, ancres sur l’extent réel et fenêtre minimale 960×540. Mise à l’échelle
fractionnaire et prise en compte du DPI sont explicitement reportées.
La composition scène+UI utilise RGBA16F linéaire puis un unique encodage sRGB ;
un paramètre de passe choisit l’encodage dans chaque source de shader unique.
D5/cube/scène/skinning conservent leur ancien chemin pour préserver leurs preuves :
une future phase de rendu devra unifier ces deux chemins. Captures après encodage.

`ui::Context` transforme labels, panneaux, images et boutons en `core::QuadList`.
Il emprunte uniquement des métriques et identités neutres. Runtime prépare en
amont les textures (quatre atlas R8 par police, images sRGB) et les bindings du
renderer ; le retrait d’une ressource invalide immédiatement son UiImageId.
Les demandes font partie de World et suivent ses transactions de scène.
Le moteur ne possède ni sélection, ni bouton armé, ni répétition : le jeu fournit
son `ControlState`, sérialisé par ses lecteurs vérifiés, y compris l’entier 64 bits
de l’époque d’annulation. Le pointeur neutre est ordonné avec les transitions ;
perte de focus/capture UI annule un clic commencé auparavant.

Après les pas fixes, runtime prépare les ressources puis acquiert la swapchain.
Un changement d’extent recrée couleur/profondeur et réémet les quads. Sinon la
dernière liste est conservée entre pas ; l’émission est pure et fonctionne aussi
en Édition. SceneRendering extrait la DrawList interpolée, Renderer dessine la
scène en RGBA16F, UiRenderer ajoute ses quads en chargeant la couleur existante,
gpu résout vers la cible sRGB puis debug_ui conserve son chemin de rendu.
Une capture relit cette cible encodée après debug_ui ; sans texture acquise,
aucune passe n’est enregistrée et la boucle attend les événements.

`scenes/playable.json` est le scénario par défaut, construit puis enregistré par
les commandes réelles de l’éditeur (`replays/build-playable.json`). Le manifeste
shipping contient uniquement les données nécessaires. La cour et le titre isolé
restent des preuves explicitement sélectionnées, avec leurs références antérieures.

`game.GameSession` v2 conserve écran Titre/Jeu/Pause/Fin, contrôles UI, clé, temps
écoulé en pas et sons de menu ; le codec v1 migre explicitement. `KeyPickup`
porte un volume et une référence au mesh enfant, détruit une fois au ramassage.
`LockedDoor` complète Door sans changer sa collision : bloquante pendant le
mouvement, désactivée seulement à Open. `ExitTrigger` exige clé et porte ouverte.
Les volumes AABB, la sélection de l’interaction la plus proche et les invitations
sont dans game ; rendu et invitation lisent la même cible. Aucun trigger générique
ni état d’écran dans le moteur. UI non spatialisée, clé spatialisée ; sons originaux
reproductibles par le générateur, licences CC0 consignées.

Le mapping v2 `input/playable.json` déclare Menu/Game et des IDs globaux. Une source
tenue doit revenir au neutre après bascule. `PlaySession` avance application/input
pendant la pause, mais fige simulation, interpolation, animation et sources Gameplay ;
les voix Interface continuent. L’instantané initial canonique et temporel est capturé
avant simulation, après passage à Jeu. `GameCommands::hasInitialSnapshot()` expose
sa disponibilité sans la dupliquer dans World ; le retour Titre puis Jouer restaure
ce départ immuable. Recommencer/Rejouer remettent le tick simulé à zéro. Un écran
Jeu/Pause chargé pour l’édition capture son propre départ à la première reprise.
Le module ABI **5** couvre cette révision du contrat public.

Le retrait du mesh de la clé ne réalloue pas l'index de parcours : World conserve
les entrées des entités vivantes. Name/PersistentId utilisent la suppression sur
place d'EnTT pour éviter aussi les allocations des déplacements de chaînes en
Debug MSVC ; les cases libérées sont réutilisées. Les tests statiques mesurent
chaque pas stabilisé, y compris le ramassage, sans allocation.

Les tests CPU exécutent les deux rejeux à 720p et 1080p, vérifient les glyphes émis,
le refus sans clé, la pause, les décisions audio et la restauration exacte. Le même
parcours est capturé en shipping par readback moteur, sans injection OS. L’édition,
l’enregistrement et l’échange de module conservent les composants et références.
Contrats et commandes : [UI.md](UI.md), [GAME_SERVICES.md](GAME_SERVICES.md),
[FONTS.md](FONTS.md), [fiche humaine](PLAYTEST.md).
