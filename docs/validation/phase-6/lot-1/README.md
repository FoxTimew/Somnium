<!-- Preuves intégrées de l'interface et du titre, au checkpoint du lot 1.
     Les images sont des relectures du moteur après l'encodage final. -->
# Phase 6 — Lot 1 : interface de jeu et titre

Branche `phase/6-premier-jouable`, [PR #10](https://github.com/FoxTimew/Somnium/pull/10).
Code livré : `3e49a73c1a985bf0193b2eb79c9e53cccd58d945`.
La CI teste son commit de fusion technique
`615fe2e4d227eca55519d65bcef4c7ba2738a09f` avec main ; ce n'est pas une fusion de phase.
Le lot 2 attend la validation du présent point de contrôle.

## Livré

`core` porte la liste passive et le pointeur neutre ; `platform` impose 960×540
et conserve position/focus/extent dans le rejeu. `assets` charge les quatre atlas
natifs et métriques précalculés, `scene` en possède les demandes transactionnelles.
`ui` décrit et teste panneaux, images, texte et boutons sans état caché.
`gpu` fournit le mélange prémultiplié et la résolution ; `renderer` compose
scène et UI en RGBA16F linéaire avant l'unique encodage de sortie.
`runtime` prépare les bindings et émet après pas fixe ou resize. `game` conserve
écran, police, sélection, armement et répétition dans `GameSession` ; l'ABI est 2.
Le titre possède Jouer ; les services Quitter/Pause/Recommencer restent au lot 2.

Le sandbox conserve la cour par défaut pour les rejeux antérieurs. Lancer le titre
avec `--scene scenes/title.json --input input/title.json`. Les captures shipping
préparent explicitement une racine d'assets unique ; aucune copie des sources
au configure. Voir [contrats et commandes](../../../UI.md).

## Images de référence

Une référence commune par extent, produite analytiquement depuis l'atlas.
Échelle 1 à 960×540 et 1280×720 ; échelle 2 à 1920×1080. Les zones opaques
et les pixels hors masque fractionnaire sont exacts ; ailleurs, écart maximal
d'un niveau par canal. Zéro violation admise, aucune tolérance globale supplémentaire.

| Backend | Device | Régions exactes | Erreur fractionnaire | Allocations C++ stabilisées |
| --- | --- | --- | --- | --- |
| [D3D12](windows-direct3d12/ui/result.json) | Radeon RX 6600M | 0 écart | ≤1/255 | 0 |
| [Vulkan Windows](windows-vulkan/ui/result.json) | Radeon RX 6600M | 0 écart | ≤1/255 | 0 |
| [Vulkan Linux](linux-vulkan/ui/result.json) | lavapipe | 0 écart | ≤1/255 | 0 |

Le probe RGBA16F mélangeable et la retraite des générations passent sur les trois
backends. La preuve `game-ui` charge le vrai jeu, ses fonts et ses codecs :
120 frames stabilisées, texte de compteur variable, zéro appel C++ new sur le
chemin game→ui→runtime→renderer. Sous Windows, ce test utilise Debug statique
pour intercepter tout le chemin, sans limiter le compteur à l'exécutable d'un moteur DLL.

Les références, géométries, sondes et oracles D5/cube/scène/skinning sont conservés.
Seuls les SHA des sources HLSL concernées changent dans les provenances du cube
et de la scène, conformément à l'exception explicitement approuvée.
Les rapports de non-régression sont sous chaque backend dans `regressions/`.
Le [contrôle de l'exception de provenance](provenance-exception.json) ne relève
que `model.frag.hlsl` dans chacun des deux manifestes existants.

## Titre shipping

Les captures vérifient 44 quads, présence du texte/bouton, dimensions exactes,
absence de debug_ui et origine `engine-composed-frame after encoding`.
Le preset shipping conserve son mode GPU sans validation ; les preuves Debug
adjacentes exigent les couches natives. La source et le binaire sont identifiés
dans chaque `result.json`.

| Extent | D3D12 Radeon | Vulkan Radeon | Vulkan lavapipe |
| --- | --- | --- | --- |
| 960×540, 1× | [capture](windows-direct3d12/title-shipping/title-960x540.png) | [capture](windows-vulkan/title-shipping/title-960x540.png) | [capture](linux-vulkan/title-shipping/title-960x540.png) |
| 1280×720, 1× | [capture](windows-direct3d12/title-shipping/title-1280x720.png) | [capture](windows-vulkan/title-shipping/title-1280x720.png) | [capture](linux-vulkan/title-shipping/title-1280x720.png) |
| 1920×1080, 2× | [capture](windows-direct3d12/title-shipping/title-1920x1080.png) | [capture](windows-vulkan/title-shipping/title-1920x1080.png) | [capture](linux-vulkan/title-shipping/title-1920x1080.png) |

![Titre shipping, D3D12 à 1280×720](windows-direct3d12/title-shipping/title-1280x720.png)

## Composition et apparence de debug_ui

Mesure locale optimisée hors écran sur la Radeon, à 1280×720, 60 lots alternés de huit
frames. Chaque lot comprend une relecture bloquante commune, amortie par huit ;
temps mural du rendu, sans présentation VSYNC ni timestamps GPU.
La scène est figée pour les mesures.
La [provenance](composition-optimized/provenance.json) identifie le binaire shipping
et le protocole ; les 60 échantillons de chaque chemin sont conservés.

| Backend | Scène directe, médiane | Surcoût composition, médiane / p95 | Surcoût UI + composition, médiane / p95 |
| --- | --- | --- | --- |
| [D3D12](composition-optimized/direct3d12/measurement.json) | 0,573 ms | 0,007 / 0,095 ms | 0,034 / 0,137 ms |
| [Vulkan](composition-optimized/vulkan/measurement.json) | 0,604 ms | 0,004 / 0,094 ms | 0,059 / 0,203 ms |

Il s'agit des différences appariées, pas de la différence de deux médianes.
Ces petites valeurs dépendent du pilote et de la charge de la machine ; elles
ne constituent pas une garantie de coût GPU. Les mesures Debug avec validation,
dont lavapipe, restent dans les rapports `game-ui` et ne sont pas comparables
directement à ces mesures optimisées matérielles.

[Avant](debug-ui/before/initial.png) et [après](debug-ui/after/initial.png) :
inspecteur, panneau audio, titre/device et pied statique des diagnostics sont
**identiques pixel par pixel**, selon [comparison.json](debug-ui/comparison.json).
Les lignes FPS/temps de frame et compteurs sont exclues : le blit ajoute un draw.
Avant : binaire de la CI verte `46445710933`, commit `df217a03c7f45023e5854edb86b95382af953a76` ;
la capture locale indique `source_dirty=true` car le workspace était en cours de
travail, sans modification de ce binaire archivé. Après : binaire du présent run CI,
sources propres. Les SHA des binaires et images sont conservés dans les rapports.

## Fenêtre

Le [test Linux isolé](window-linux/result.json) passe de 960×540 à 1280×720,
minimise réellement la fenêtre, la restaure et passe à 1920×1080. La capture
[restaurée](window-linux/restored.png) contient 44 quads de titre, avec les
couches Vulkan actives et sans diagnostic natif. Openbox portable et Xvfb ne
touchent pas la session Windows ; aucun événement clavier/souris OS injecté.

Limite explicite : lavapipe/Xvfb conserve une surface acquérable quand la fenêtre
est iconifiée ; ce test valide minimisation/restauration mais ne force pas le
cas texture NULL. Le chemin existant « aucune texture → attente d'événements »
est conservé. Le contrôle automatique de fenêtres Windows n'a pas démarré
(outil indisponible : `failed to write kernel assets`, erreur 3) ; les preuves
de présentation Windows ci-jointes proviennent directement du moteur.

## Ajustements d'outillage

Le cache MSVC inclut désormais le chemin du checkout : sa sortie `/showIncludes`
peut contenir des chemins absolus, qu'il faut empêcher de réutiliser depuis un
autre arbre. Un contrôle des dépendances Ninja détecte cette situation.
Le preset ASan/UBSan utilise `-O1`, en conservant assertions, symboles et tous les
contrôles : le surcoût d'instrumentation à `-O0` affamait l'horloge audio réelle
du périphérique factice pendant les transactions. Les tests de continuité
et les bornes de préremplissage restent inchangés. Détails dans [CI_RUNNER.md](../../../CI_RUNNER.md).

## CI et durées

[Pipeline requis](https://github.com/FoxTimew/Somnium/actions/runs/46542772102)
et [iteration-profiling manuel](https://github.com/FoxTimew/Somnium/actions/runs/46543268828)
verts. Les [rapports bruts](ci/) et traces Tracy sont archivés ; la
[provenance](provenance.json) en conserve les empreintes. Ces mesures concernent
le code `3e49a73`, avant le commit documentaire de ce bilan.

| Job | Durée des scripts | Verdict |
| --- | --- | --- |
| Windows requis | 34 min 59 s | vert |
| Linux requis | 50 min 27 s | vert |
| Windows iteration-profiling | 9 min 9 s | vert |
| Linux iteration-profiling | 7 min 52 s | vert |

Durées hors file d'attente et checkout, caches CPM/shaders/sccache présents,
répertoires de build neufs. Objectif de 60 minutes par push et par runner atteint.
Clang-tidy 18 Linux prend 16 min 26 s ; ASan/LSan/UBSan, 84,678 s de tests après
6 min 32 s de compilation. Tous les contrôles d'architecture et de format passent.

Sur chaque OS : **42/42** CTest en debug, release et profiling, **41/41** en
shipping, **49/49** en iteration et iteration-profiling. Sanitizers Linux :
**47/47** tests hors fenêtre et **2/2** fenêtrés, aucun diagnostic.
Les scénarios de continuité audio instrumentés conservent zéro underrun/frame
silencieuse pendant échange, rollback, restauration et Arrêter.

L'échange du vrai module conserve le clic armé et la demande de font du titre,
puis le relâchement active Jouer. Les tests CPU couvrent charset exhaustif,
échelles/ancres, hit-test, focus, clavier/manette, snapshot et époque 64 bits.
Les rechargements de shaders UI couvrent succès, artefact invalide et changement
de layout avec diagnostic « redémarrage requis ». Les deux traces Tracy prouvent
les zones des générations successives du jeu et les 64 images retenues.
Shipping contient UI/polices/shaders du titre et exclut debug_ui, éditeur,
chargeur de module, baker et compilateur.

## Périmètre restant

Contextes d'input, pause/restart/quit et duplication : lot 2. Parcours complet,
clé/porte/sortie, écrans et fiche de jeu humain : lot 3. Le spike sera retiré à
la clôture de phase. Fractionnaire/DPI et unification des anciens chemins
d'encodage restent reportés. Aucun merge dans main ni tag à ce checkpoint.
