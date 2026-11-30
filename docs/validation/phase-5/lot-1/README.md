<!-- Preuves du lot animation : sources et binaires identifiés, captures produites par le moteur.
     Les rapports requis et les traces du profilage manuel restent distincts. -->
# Phase 5 — Point de contrôle du lot 1

Code testé : `984575cac9634876f3482883c1b7e2d4847d8173`, branche
`phase/5-contenu`, [PR #9](https://github.com/FoxTimew/Somnium/pull/9).
La CI requise utilise la révision de fusion
`3939dc79ebc4d69b984f0532206c8abb83d12df3` ; le workflow manuel utilise le head
de branche. Les rapports donnent les SHA des binaires, shaders, scènes et rejeux.
Les archives proviennent de checkouts propres ; leurs manifestes distinguent
empreintes originales et textes normalisés en LF. PNG et traces Tracy sont inchangés.

## Exécutions et durées

| Job | Scripts mesurés | Job GitHub complet | Résultat |
| --- | --- | --- | --- |
| [Windows requis](windows/run.json) | 16 min 26 s | 16 min 46 s | [vert](https://github.com/FoxTimew/Somnium/actions/runs/46290346473/job/141432324167) |
| [Linux requis](linux/run.json) | 23 min 12 s | 24 min 38 s | [vert](https://github.com/FoxTimew/Somnium/actions/runs/46290346473/job/141432323856) |
| [Windows iteration-profiling](profiling/windows/run.json) | 5 min 09 s | 5 min 29 s | [vert](https://github.com/FoxTimew/Somnium/actions/runs/46290372669/job/141432393361) |
| [Linux iteration-profiling](profiling/linux/run.json) | 4 min 11 s | 4 min 32 s | [vert](https://github.com/FoxTimew/Somnium/actions/runs/46290372669/job/141432393137) |

L'objectif de moins de 60 minutes à cache chaud est tenu sur les deux runners.
Les durées GitHub excluent l'attente du runner ; les scripts rapportent leurs
sous-étapes dans `run.json` et `SUMMARY.md`.
Les étapes précédentes ont leur CI verte :
[ADR/personnage](https://github.com/FoxTimew/Somnium/actions/runs/46278233480),
[import](https://github.com/FoxTimew/Somnium/actions/runs/46280249117),
[scene](https://github.com/FoxTimew/Somnium/actions/runs/46283112524),
[GPU/renderer](https://github.com/FoxTimew/Somnium/actions/runs/46287465023).

## Preuve analytique et non-régression

| Backend | Matériel | Résultat des quatre poses | Rapport |
| --- | --- | --- | --- |
| D3D12 | Radeon RX 6600M | 0 pixel différent, sondes exactes | [preuve](windows/skinning-direct3d12/result.json) |
| Vulkan | Radeon RX 6600M | 0 pixel différent, sondes exactes | [preuve](windows/skinning-vulkan/result.json) |
| Vulkan | lavapipe/llvmpipe, WSL2 | 0 pixel différent, sondes exactes | [preuve](linux/skinning-vulkan/result.json) |

Le vrai loader importe la fixture ; World, extraction interpolée, renderer et
SDL GPU produisent les images. Quatre influences, joint **84**, miroir, normale
inverse-transposée et repli singulier sont vérifiés. Une seule référence par pose
sert aux trois backends. La palette comporte **85 × 48 = 4 080 octets** ;
tailles/offsets/stride sont contrôlés en C++ et par réflexion HLSL.
Les bornes 85/86 joints et 4 096/4 112 octets sont testées explicitement.

Après 32 frames de préchauffage, 128 frames avec **64 palettes actives** donnent
**zéro allocation C++** pour avance, préparation, extraction, enregistrement et
soumission du moteur statique. Bibliothèques natives et leurs threads sont exclus.
Les couches de validation GPU restent actives. Une 65e palette est refusée.

Les rapports `baseline/` conservent D5, cube et scène, tous exacts. Leurs références
et provenances sont inchangées. Le rechargement conserve les huit pipelines en
cas d'artefact invalide ou de layout incompatible, palette comprise : **96 images
exactes par backend**, formats UNORM/sRGB, puis reprise d'une publication valide.

## Personnage et captures

`courtyard-animated.glb` est original CC0 : sept articulations, clips LINEAR
repos/marche, quatre slots d'influence. Son import réel est testé. Le jeu choisit
le clip selon le déplacement résolu après collision, fondu de 0,2 s et vitesse
de lecture proportionnelle. Le rejeu neutre capture les pas 30, 92 et 145.
Chaque PNG est la relecture de la frame composée scène/UI, sans capture du bureau
ni injection système ; les journaux confirment clip et fin du fondu.

| Backend | Repos | Marche | Retour au repos |
| --- | --- | --- | --- |
| D3D12/Radeon | [image](windows/animation-direct3d12/idle.png) | [image](windows/animation-direct3d12/walk.png) | [image](windows/animation-direct3d12/returned-idle.png) |
| Vulkan/Radeon | [image](windows/animation-vulkan/idle.png) | [image](windows/animation-vulkan/walk.png) | [image](windows/animation-vulkan/returned-idle.png) |
| Vulkan/lavapipe | [image](linux/animation-vulkan/idle.png) | [image](linux/animation-vulkan/walk.png) | [image](linux/animation-vulkan/returned-idle.png) |

## Tests CPU, édition et profilage

Debug, release et profiling : **30/30** CTest ; iteration : **36/36** ;
shipping : **29/29**. Import invalide/bornes, LINEAR/STEP, boucles, interpolation,
mélange, retour pendant fondu, IBM et palettes sont couverts. Édition par codec,
annulation/rétablissement, enregistrement/relecture et Arrêter préservent l'état.
Clang-tidy 18 et ASan/UBSan Linux sont verts ; voir les journaux archivés.

L'échange réel du module conserve un fondu à mi-parcours, ses deux horloges et
leurs états précédents. Les refus transactionnels conservent les demandes d'assets :
[Windows](windows/game-module-proof.json), [Linux](linux/game-module-proof.json).
Le profilage manuel connecte Tracy et observe les deux générations de gameplay,
jusqu'à 64 images retenues : [Windows](profiling/windows/gameplay-tracy/result.json),
[Linux](profiling/linux/gameplay-tracy/result.json). Les traces sont sous LFS.

## Corrections et limites

- Linux : le nouveau test utilise Xvfb comme les autres preuves SDL GPU.
- Le compteur ELF reste local à l'exécutable, templates C++ compris : les piles
  ont identifié les allocations de la couche Vulkan, exclues comme sous Windows.
- `gpu::Device` ne construit plus une erreur temporaire à chaque soumission réussie.
- Metal n'est pas prouvé pour ce lot, hors couverture requise ; WARP reste hors couverture.
- Audio (lot 2), orientation progressive et sons de pas (lot 3) attendent la suite
  autorisée. Les spikes restent jusqu'à la clôture de phase 5. Aucun tag ni merge main.
