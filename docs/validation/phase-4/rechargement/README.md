<!-- Pièces de fin de phase 4 : rapports, captures moteur et traces Tracy.
     Les références analytiques des phases précédentes ne sont pas régénérées. -->
# Phase 4 — Annulation et rechargements intégrés

Mesures du 28 novembre 2026, sur le commit de code
`bbdf1d83e02205afaa6defbdba30c8c6e42438aa` de `phase/4-iteration`.
Cette archive accompagne la demande de validation de fin de phase ; elle ne vaut
ni fusion dans main ni tag. Les empreintes de chaque pièce sont dans
[provenance.json](provenance.json), avec empreintes originales et archivées :
les textes passent en LF, sans lignes vides finales dans les résumés Markdown ;
les PNG et traces Tracy sont inchangés.
Les captures proviennent de la relecture
de la frame composée par le moteur, jamais du bureau.

## CI et durées

[CI requise](https://github.com/FoxTimew/Somnium/actions/runs/46146733347) et
[iteration-profiling manuel](https://github.com/FoxTimew/Somnium/actions/runs/46146855840) : Windows et Linux validés.
Durées GitHub du démarrage à la fin du job (hors attente en file), et durées du
script commun relevées dans les rapports. Deux compilations parallèles par OS ;
les deux runners partagent la même machine. Ces mesures ne sont pas un benchmark
isolé. Les caches de chaîne/outils existent ; la recette des dépendances a changé
avec le correctif shipping. Les statistiques sccache sont conservées.

| Job | Durée GitHub | Script commun | Rapport |
| --- | --- | --- | --- |
| linux | 36 min 23 s | 36 min 28 s | [linux/required](linux/required-summary.md) |
| windows | 21 min 14 s | 20 min 51 s | [windows/required](windows/required-summary.md) |
| iteration-profiling-windows | 7 min 01 s | 6 min 41 s | [windows/profiling](windows/profiling-summary.md) |
| iteration-profiling-linux | 6 min 38 s | 6 min 33 s | [linux/profiling](linux/profiling-summary.md) |

L’objectif de pipeline requis sous 60 minutes par runner est évalué sur ces
durées ; aucun cache GitHub ni transfert d’artefact n’intervient.

| Preset / contrôle | Windows | Linux |
| --- | --- | --- |
| debug | [29/29](windows/tests/debug.log) | [29/29](linux/tests/debug.log) |
| iteration | [35/35](windows/tests/iteration.log) | [35/35](linux/tests/iteration.log) |
| release | [29/29](windows/tests/release.log) | [29/29](linux/tests/release.log) |
| shipping | [28/28](windows/tests/shipping.log) | [28/28](linux/tests/shipping.log) |
| profiling | [29/29](windows/tests/profiling.log) | [29/29](linux/tests/profiling.log) |
| iteration-profiling | [35/35](windows/tests/iteration-profiling.log) | [35/35](linux/tests/iteration-profiling.log) |
| clang-tidy 18 | — | [validé](linux/tests/tidy.log) |
| ASan/LSan/UBSan, image moteur et modules | — | [33/33 sans fenêtre + 2/2 fenêtrés](linux/tests/sanitizers.log) |

Le contrôle shipping inspecte le graphe, les imports du binaire et une
installation neuve. Inventaires : [Windows](windows/shipping-installed.json),
[Linux](linux/shipping-installed.json). Aucun SDK de dépendance, client Tracy,
UI, mode d’édition, watcher, chargeur ou module du jeu dans cette installation.
Snapshot et sérialisation v2 restent compilés et testés en shipping.

## Captures et rendu

| Backend requis | D5 / cube / scène | Rechargement shaders | Édition / Stop / redémarrage | Module dans le sandbox |
| --- | --- | --- | --- | --- |
| D3D12 / Radeon RX 6600M | 0 pixel différent ([D5](d3d12-radeon/d5.json), [cube](d3d12-radeon/cube.json), [scène](d3d12-radeon/scene.json)) | [40 images exactes](d3d12-radeon/shaders/result.json) | [validé](d3d12-radeon/edition/result.json) | [validé](d3d12-radeon/gameplay/result.json) |
| Vulkan / Radeon RX 6600M | 0 pixel différent ([D5](vulkan-radeon/d5.json), [cube](vulkan-radeon/cube.json), [scène](vulkan-radeon/scene.json)) | [40 images exactes](vulkan-radeon/shaders/result.json) | [validé](vulkan-radeon/edition/result.json) | [validé](vulkan-radeon/gameplay/result.json) |
| Vulkan / lavapipe WSL2 | 0 pixel différent ([D5](vulkan-lavapipe/d5.json), [cube](vulkan-lavapipe/cube.json), [scène](vulkan-lavapipe/scene.json)) | [40 images exactes](vulkan-lavapipe/shaders/result.json) | [validé](vulkan-lavapipe/edition/result.json) | [validé](vulkan-lavapipe/gameplay/result.json) |

Références, sondes et provenances D5/cube/scène inchangées. Les preuves de
shaders couvrent Lambert/ambiant, winding normal/miroir et cibles UNORM/sRGB :
blanc → rouge → artefact invalide (rouge conservé) → layout incompatible
(rouge conservé, diagnostic « redémarrage requis ») → blanc rétabli.
Les journaux des couches de validation sont joints dans chaque sous-répertoire.

| Capture moteur | D3D12 Radeon | Vulkan Radeon | Vulkan lavapipe |
| --- | --- | --- | --- |
| Édition enregistrée | [Édition enregistrée](d3d12-radeon/edition/edited-saved.png) | [Édition enregistrée](vulkan-radeon/edition/edited-saved.png) | [Édition enregistrée](vulkan-lavapipe/edition/edited-saved.png) |
| État restauré après Stop | [État restauré après Stop](d3d12-radeon/edition/stopped-restored.png) | [État restauré après Stop](vulkan-radeon/edition/stopped-restored.png) | [État restauré après Stop](vulkan-lavapipe/edition/stopped-restored.png) |
| Rechargement après redémarrage | [Rechargement après redémarrage](d3d12-radeon/edition/reloaded.png) | [Rechargement après redémarrage](vulkan-radeon/edition/reloaded.png) | [Rechargement après redémarrage](vulkan-lavapipe/edition/reloaded.png) |
| Gameplay après échange | [Gameplay après échange](d3d12-radeon/gameplay/reloaded.png) | [Gameplay après échange](vulkan-radeon/gameplay/reloaded.png) | [Gameplay après échange](vulkan-lavapipe/gameplay/reloaded.png) |
| Shader rouge conservé après refus | [Shader rouge conservé après refus](d3d12-radeon/shaders/invalid-preserved.png) | [Shader rouge conservé après refus](vulkan-radeon/shaders/invalid-preserved.png) | [Shader rouge conservé après refus](vulkan-lavapipe/shaders/invalid-preserved.png) |

La région de scène est identique à l’octet après Stop et après redémarrage ;
l’UI reflète le mode et le curseur de la pile. Les scènes effectivement
enregistrées sont jointes sous `edition/edited-scene.json`.

## Annuler/Rétablir

Cour de 21 entités, 20 chauffes puis 200 mesures. Temps en millisecondes,
coût payé sur action validée, jamais par frame. La pile commune est bornée à
16 états et 16 Mio. Un nouvel edit coupe redo ; un refus ne déplace pas le
curseur et ne change pas les demandes d’assets. Save préserve la pile avec
une nouvelle base dirty ; Reload réussi la vide, Play/Stop la conserve.

| OS / configuration | Capture p50 / p95 / max | Restauration p50 / p95 / max | 16 états |
| --- | --- | --- | --- |
| [windows / Debug](windows/undo-debug.json) | 5.188 / 9.285 / 10.877 | 12.656 / 20.407 / 28.302 | 552,432 octets |
| [windows / RelWithDebInfo](windows/undo-optimized.json) | 0.332 / 0.434 / 0.743 | 0.643 / 0.843 / 1.393 | 552,176 octets |
| [linux / Debug](linux/undo-debug.json) | 2.632 / 3.627 / 5.934 | 5.000 / 7.216 / 9.326 | 558,080 octets |
| [linux / RelWithDebInfo](linux/undo-optimized.json) | 0.186 / 0.206 / 0.297 | 0.306 / 0.387 / 0.484 | 558,080 octets |

## Module et Tracy

Les tests CPU utilisent le vrai World de la cour et le rejeu neutre. À la
porte ouverte au tiers, le module v2 remplace le composant Character de 8 par
32 octets et double la vitesse. Identités, position, progression de porte,
caméra, historique et assets sont conservés. Huit cycles, retrait des pools,
groupes/contextes/signaux, modes Édition/Jeu et limite de 64 images sont vérifiés.
Refus testés : manifeste absent, binaire invalide, symbole absent, ABI (dont
option iteration), codec incompatible, asset Failed et start en échec après
mutation du candidat. L’ancien jeu reprend, sans rejouer ni perdre l’input.
Rapports : [Windows](windows/module.json), [Linux](linux/module.json).

La capture sandbox publie pendant le même processus et vérifie que les sorties
linker restent réinscriptibles (DLL et PDB sous Windows). Le module ne contient
aucun objet moteur ; le scanner et ses injections négatives sont dans CTest.

Le profilage manuel connecte un collecteur Tracy et exporte les zones
`game.fixed_update` et `game.v2.fixed_update` après échange. Les traces sont
sous LFS, les CSV et rapports restent lisibles :
[Windows](windows/tracy/result.json) ([trace](windows/tracy/gameplay.tracy), [zones](windows/tracy/zones.csv)),
[Linux](linux/tracy/result.json) ([trace](linux/tracy/gameplay.tracy), [zones](linux/tracy/zones.csv)).

## Corrections et limites

- Le seuil d’annulation de 1 ms a été supprimé par décision utilisateur ;
  les deux directions de la transaction sont mesurées.
- La publication Windows réessaie brièvement un remplacement atomique bloqué
  par un lecteur, sans tronquer le manifeste actif.
- Clang omet les namespaces inline du nom de type : les générations de types
  privés utilisent un namespace non inline pour obtenir des identités EnTT distinctes.
- La vérification shipping a révélé l’installation des SDK amont, dont Tracy.
  Les dépendances sont exclues de ces installations et Tracy n’est créé que
  pour le profilage. Le contrôle reste strict et utilise un temporaire neuf.
- Les images de modules restent mappées jusqu’à la sortie pour Tracy ; plafond
  64 puis diagnostic de redémarrage. Les octets affichés sont des tailles de
  fichiers retenus, pas une mesure de mémoire résidente.
- macOS/Metal : non validé pour cette phase, hors couverture requise. WARP
  reste hors couverture depuis le passage aux runners Radeon.
- Cuiseur, empaquetage, metallib, rechargement des assets/modules moteur et
  contextes d’input restent reportés. Aucun changement de ces frontières.
