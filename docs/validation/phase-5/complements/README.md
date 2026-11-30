<!-- Archive les compléments demandés après validation du lot 1.
     Les captures du rig tiers démontrent la compatibilité, sans oracle analytique. -->
# Phase 5 — Compléments après le lot 1

## Humanoïde tiers inchangé

Commit `97c8af6180c320885e316e64ea69920c6dc6f81f`,
[CI Windows et Linux verte](https://github.com/FoxTimew/Somnium/actions/runs/46302826003).
GitHub teste le merge de PR `d4014907905bf48232df74865442036351e59baa` ;
les rapports enregistrent ce SHA et un arbre propre. Durées des jobs :
Windows **16 min 43 s**, Linux **23 min 13 s**, ASan/UBSan et clang-tidy inclus.
Les résumés et inventaires locaux de chaque job sont archivés à côté de cette page.

`UAL1_Standard.glb`, fourni le 29 novembre 2026, est copié à l'identique sous
`engine/assets/tests/fixtures/third_party/` avec LFS. SHA-256 :
`69591853d817488edaa8fd9bf8fc1d821eaeaf789f8627b3cd23b41c4ed67997`.
La [licence et la provenance](../../../../assets/LICENSES.md) consignent CC0,
Quaternius et le générateur Blender observé, sans inventer de version d'archive.

- Import de **65 articulations**, **66 nœuds de topologie**, **43 clips LINEAR**
  et deux primitives indexées. Noms, durées et canaux sont énumérés dans les rapports.
- `Walk_Loop` est échantillonné sur toute sa durée (121 instants, bornes comprises) :
  toutes les matrices de palette sont finies, et la pose évolue.
- Le même chemin de rendu que les modèles du moteur produit une image hors écran
  non vide à 37,5 % du clip. Géométrie importée, ombrage et palette sont conservés.
- Aucun assouplissement de l'import. Les attributs optionnels et paramètres de
  matériau hors périmètre donnent l'avertissement prévu, avec repli opaque/BACK.
  Le personnage du sandbox reste le modèle original.

| Backend | Device | Pixels visibles | Résultat |
| --- | --- | ---: | --- |
| D3D12 Windows | Radeon RX 6600M | 10 757 | Validé, validation native active |
| Vulkan Windows | Radeon RX 6600M | 10 757 | Validé, validation native active |
| Vulkan Linux | lavapipe / llvmpipe LLVM 20.1.2 | 10 757 | Validé, validation native active |

Les images ne sont **pas** des références analytiques ; aucune égalité d'image
entre backends n'est exigée pour ce modèle. Chaque dossier contient l'image,
le journal des couches de validation, les informations du device et les hashes
du binaire, de la fixture, de la configuration et des manifestes de shaders.

D3D12 :

![Humanoïde tiers animé, D3D12](windows-direct3d12/actual.png)

Vulkan Radeon :

![Humanoïde tiers animé, Vulkan Radeon](windows-vulkan/actual.png)

Vulkan lavapipe :

![Humanoïde tiers animé, lavapipe](linux-lavapipe/actual.png)

## Résolution des clips par nom

Commit `3514b3b3782512e427ec63e170fbf6f3b60d9c31`,
[CI Windows et Linux verte](https://github.com/FoxTimew/Somnium/actions/runs/46305800752).
Durées : Windows **19 min 08 s**, Linux **29 min 58 s**, ASan/UBSan inclus.

Assets conserve les noms glTF exacts et expose `findClip`. Le jeu résout les
rôles repos/marche par les noms `idle`/`walk` du modèle original dans `start`.
Un nom absent ou ambigu produit une erreur contextualisée ; aucun indice de
clip n'est codé en dur dans game, y compris dans les tests. La boucle utilise
ensuite les identifiants résolus, sans recherche de chaîne par pas.

Les tests couvrent l'ordre inversé, un clip intermédiaire sans rapport,
l'absence de chaque nom, la casse et les doublons. Le redémarrage et l'échange
réel du module conservent exactement les horloges, l'interpolation et le fondu
chargés. Les 36 tests iteration passent aussi localement.

## Vitesse de référence du cycle

Commit `c7018898286e33d2f7405e4136fd6e14bc192515`,
[CI Windows et Linux verte](https://github.com/FoxTimew/Somnium/actions/runs/46309173925).
Durées : Windows **17 min 30 s**, Linux **24 min 35 s**, ASan/UBSan inclus.

`game.Character` v2 sérialise `walkReferenceSpeed` en mètres par seconde.
La migration explicite de v1 fournit 3 m/s, et la scène du sandbox écrit désormais
ce paramètre. Une référence à 1,5 m/s donne une cadence de clip de 2 pour un
déplacement à 3 m/s ; la vitesse de déplacement reste celle de `speed`.
Le codec refuse les valeurs non numériques ou non positives ; `start` vérifie
aussi l'état construit directement par le jeu.

Tests : cadence indépendante du déplacement, migration, aller-retour d'instantané,
champ dans l'éditeur générique, Enregistrer, Annuler/Rétablir, rechargement et état
de modification cohérent. Localement : 14 tests gameplay / 4 209 assertions et
36/36 tests iteration verts.

## Mode de présentation de l'overlay

Commit `09c0c34f68945f4753f1f1c2fefbad0746755347`,
[CI Windows et Linux verte](https://github.com/FoxTimew/Somnium/actions/runs/46311910792).
Durées : Windows **16 min 41 s**, Linux **23 min 12 s**, ASan/UBSan inclus.
Le pied de l'overlay lit
le mode et le nombre de frames en vol conservés après configuration réussie
de la swapchain SDL. Les adaptateurs affichent distinctement VSYNC, IMMEDIATE
(sans synchronisation verticale) et MAILBOX. Le sandbox configure actuellement
VSYNC et deux frames en vol, y compris pour le rejeu et la capture ; aucun
changement de cadence n'est introduit. Le libellé `VSYNC (SDL)` décrit cette
configuration, sans prétendre mesurer la cadence physique de l'écran à partir
du temps CPU affiché.

Les captures moteur de CI ci-dessous sont issues du merge de PR
`e49c10c676ce2691a7657ed338149097dd7e73b7`, arbre propre. Chaque dossier conserve
les trois poses (repos, marche, retour au repos), le rapport et le journal de
validation. Les en-têtes privés d'intégration portent cette information ;
aucun include ImGui ni condition UI n'entre dans les sources de gpu/platform.

![Présentation SDL D3D12](presentation-direct3d12/idle.png)

![Présentation SDL Vulkan](presentation-vulkan/idle.png)
