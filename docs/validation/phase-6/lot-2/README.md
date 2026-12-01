<!-- Preuves locales du lot 2 : services de partie et duplication par les codecs.
     Les captures proviennent du moteur, sans lecture du bureau ni injection système. -->
# Phase 6 — Lot 2 : contextes et services de partie

Branche `phase/6-premier-jouable`, [PR #10](https://github.com/FoxTimew/Somnium/pull/10).
Le commit des contextes est `1170100067929e486fb9c9d8a84c120d51f0f93f` ; les présentes
preuves locales de services sont enregistrées avant leur commit (`source_dirty: true`
dans les rapports, empreinte du binaire conservée). La CI requise reproduit les preuves
depuis le commit poussé. Ce lot ne constitue pas un nouveau point d’arrêt utilisateur.

## Livré et vérifié localement

`input` migre les mappings v1, résout des IDs globaux et applique un contexte par pas
avec barrière de neutralité. `runtime` sépare application/simulation, collecte les
commandes, restaure le départ transactionnellement et migre celui-ci lors d’un échange
de module. `audio` suspend les streams Gameplay en conservant queues/curseurs ; les
voix Interface continuent dans la réserve commune de 32. `scene` fournit le résolveur
de références remappables ; la commande d’édition duplique par les codecs, sans liste
de composants de game. ABI du module : 4. Voir [contrat](../../../GAME_SERVICES.md).

Tests ciblés : MSVC `iteration` **7/7**, Linux **5/5**, dont la vraie porte de la cour,
120 pas suspendus en plein fondu, pause au premier/dernier pas de rattrapage, restauration
exacte, échecs d’asset/codec/start/ressources, équilibre des demandes et conservation des
voix, contexte reprojeté après module. Les captures et rapports sont indexés dans
`SHA256SUMS.json` ; aucun oracle historique ni sa référence n’est changé.

## Porte dupliquée, annulée, rétablie

Le rejeu duplique `door-west`, son pivot et son battant réels ; déplace la copie,
annule les deux éditions, les rétablit puis enregistre. Door référence le nouveau
pivot, lequel possède le nouveau MeshRenderer. La scène canonique et le rendu après
rétablissement sont identiques à ceux de la copie avant annulation.

| Backend local | Device | Pixels différents après Redo | Pixels retirés par Undo |
| --- | --- | --- | --- |
| [D3D12](windows-direct3d12/result.json) | Radeon RX 6600M | 0 | 6 678 |
| [Vulkan](windows-vulkan/result.json) | Radeon RX 6600M | 0 | 6 678 |

[Copie D3D12](windows-direct3d12/door-duplicated.png),
[annulation](windows-direct3d12/door-undone.png),
[rétablissement](windows-direct3d12/door-redone.png) ;
[copie Vulkan](windows-vulkan/door-duplicated.png),
[annulation](windows-vulkan/door-undone.png),
[rétablissement](windows-vulkan/door-redone.png).

## Audio réel

[Mesure et échantillons](audio-real/result.json), [provenance](audio-real/provenance.json).
WASAPI, **Haut-parleurs (Realtek(R) Audio)**, tampon 512 frames à 48 kHz
(10,67 ms). Vingt suspensions/reprises observées au postmix du vrai périphérique ;
zéro underrun, zéro trame silencieuse parasite, voix Interface continue, queue et
génération Gameplay conservées. Les p95 exacts figurent dans `gameplay_pause` du
rapport. Il s’agit du coût logiciel des opérations SDL et de leur continuité au
mixeur, pas d’une mesure acoustique. L’écoute du jeu complet appartient à la fiche
du lot 3 et à la validation humaine finale.

## Durées de CI

Première étape du lot, [CI contextes](https://github.com/FoxTimew/Somnium/actions/runs/46605255933), verte :

| Job | Durée | Trois étapes internes les plus longues |
| --- | --- | --- |
| Windows | 41 min 32 s | build iteration 330,234 s ; build profiling 212,937 s ; tests iteration 208,190 s |
| Linux | 54 min 50 s | clang-tidy 1 266,714 s ; build ASan 307,148 s ; build iteration 252,226 s |

Linux dépasse 50 minutes. Proposition communiquée : rendre le profilage statique
manuel, exigé aux points de contrôle comme iteration-profiling. **Aucune preuve
n’est retirée du pipeline requis sans accord** ; le pipeline reste inchangé.
Étape services `b62b495`, [CI complète verte](https://github.com/FoxTimew/Somnium/actions/runs/46623113436), lue avant le début du lot 3 :

| Job | Durée GitHub | Trois étapes internes les plus longues |
| --- | --- | --- |
| Windows | 36 min 21 s | build iteration 278,531 s ; build profiling 216,453 s ; build release 196,234 s |
| Linux | 51 min 57 s | clang-tidy 960,031 s ; build ASan/UBSan 507,936 s ; build iteration 219,661 s |

Windows : Debug 43/43, iteration 50/50, Release 43/43, Shipping 42/42, Profiling vert.
Linux : tous les presets, lavapipe, édition, échanges shaders/module et clang-tidy verts ;
ASan/UBSan avec détection des fuites : 48 tests CPU et 2 tests de fenêtre réussis.
Le dépassement Linux confirme la proposition ci-dessus, sans changement du pipeline requis.
