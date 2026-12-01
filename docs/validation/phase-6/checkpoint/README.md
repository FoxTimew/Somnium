<!-- Preuves du spike de phase 6, avant toute modification du moteur ou du jeu.
     Les PNG sont des relectures GPU, indépendantes du bureau et du focus. -->
# Point de contrôle — Premier jouable

Branche `phase/6-premier-jouable`, [PR #10](https://github.com/FoxTimew/Somnium/pull/10).
Le premier commit `a5851d4` contient uniquement le nouveau cadrage AGENTS.md.
Le spike livré est au commit `296f50bb1f676e353dd5be8291ae1833c015304e` ; il
ne compile aucun objet de engine/ ou game/. Retiré à la clôture de phase, il reste
consultable dans ce commit ; les preuves intégrées le remplacent en CI.

## Preuve UI

Relecture GPU, oracle CPU indépendant, atlas/métriques aux empreintes identiques
Windows/Linux. Neuf images par backend : six requises (UNORM linéaire et
RGBA16F→sRGB, à trois échelles), trois diagnostiques (sRGB direct).
Les 27 images, leurs références, masques reproductibles depuis les données,
rapports et journaux sont conservés ici. Chaque référence est commune aux
trois backends. Les fichiers bruts et binaires restent sur le disque des runners.

| Backend | Device | Chemin requis | Régions exactes | Pixels fractionnaires | Diagnostic sRGB direct |
| --- | --- | --- | --- | --- | --- |
| [D3D12 Windows](windows-direct3d12/result.json) | RX 6600M | validé | erreur 0 | erreur ≤1 | ≤1 sur ce device |
| [Vulkan Windows](windows-vulkan/result.json) | RX 6600M | validé | erreur 0 | erreur ≤1 | ≤1 sur ce device |
| [Vulkan Linux](linux-vulkan/result.json) | lavapipe/Mesa 25.2.8 | validé | erreur 0 | erreur ≤1 | **rejeté** : erreur 2 |

Le mélange direct sRGB produit 15, 25 et 60 pixels hors tolérance sur lavapipe
aux extents 480×270, 720×405 et 960×540. Le seuil reste 1 : ce chemin est
explicitement exclu de la proposition, mesuré dans chaque run et présenté
dans `direct_srgb_status`. Le chemin RGBA16F→sRGB a **zéro violation** partout.
Les régions opaques imposent 115 132, 259 133 et 460 528 pixels exacts par image.
Les contrôles négatifs corrompent une région exacte puis fractionnaire pour
chaque image ; tous sont rejetés. Voir [analyse et décision](../../../PHASE_6_SPIKE.md).

Captures 960×540 du chemin retenu :

| D3D12 Radeon | Vulkan Radeon | Vulkan lavapipe |
| --- | --- | --- |
| ![D3D12](windows-direct3d12/960-float-srgb.png) | ![Vulkan Radeon](windows-vulkan/960-float-srgb.png) | ![lavapipe](linux-vulkan/960-float-srgb.png) |

Ces images sont une mire de composition, pas encore l'écran de titre du jeu.
Le [plan](../../../PHASE_6_TEST_PLAN.md) distingue les preuves intégrées restantes.

## CI et durée du spike

La [CI du spike](https://github.com/FoxTimew/Somnium/actions/runs/46439264860)
conserve le pipeline complet, les preuves GPU précédentes et le shipping.
Le [profilage manuel](https://github.com/FoxTimew/Somnium/actions/runs/46439865652)
est déclenché sur le même commit pour le point de contrôle.

| Étape du spike | Windows | Linux |
| --- | --- | --- |
| Configure | 11,422 s | 23,601 s |
| Build, baker et shaders offline | 31,703 s | 47,742 s |
| D3D12, oracle compris | 20,984 s | — |
| Vulkan, oracle compris | 18,734 s | 13,730 s |
| Total du spike | 82,843 s | 85,073 s |

Les durées sont celles des étapes CI, pas du GPU seul. Caches CPM, shadercross
et sccache déjà présents ; répertoire de build neuf à chaque run.
Les journaux de validation sont à côté des images ; le message d'absence de
WinPixEventRuntime sous D3D12 est informatif. WARP et Metal non couverts par ce spike.

## Provenance et limites

[provenance.json](provenance.json) associe empreintes, commit et run ; chaque
rapport contient SHA du binaire, de l'oracle, de la spécification, du TTF,
de l'atlas et des métriques. Aucun shader compilé versionné.

Origine des preuves : `C:/SomniumCI/runs/46439264860-1/` et
`/home/foxti/somnium-ci/runs/46439264860-1/` ; aucune dépendance aux artefacts GitHub.
Les références D5/cube/scène/skinning et leurs provenances sont inchangées.
La navigation, la pause, les contextes et les services de partie sont des
propositions d'ADR ; aucune implémentation moteur de phase 6 à ce checkpoint.

## Validation complète

| Job | Durée des scripts | Verdict |
| --- | --- | --- |
| windows-required | 19 min 15 s | vert |
| windows-iteration-profiling | 3 min 45 s | vert |
| linux-required | 28 min 29 s | vert |
| linux-iteration-profiling | 2 min 49 s | vert |

Les pipelines requis sont verts, ASan/LSan/UBSan Linux et clang-tidy 18 compris. Les deux validations iteration-profiling sont vertes. Les durées excluent la file d’attente et le checkout GitHub ; tous les jobs restent sous 60 minutes. Les rapports bruts et journaux CTest sont dans [ci/](ci/).

Couverture par OS : 36/36 tests en debug, release et profiling ; 43/43 en iteration ; 35/35 en shipping. Sanitizers Linux : 41 tests hors fenêtre et 2 tests fenêtrés, ASan/LSan/UBSan actifs. Le profilage manuel porte sur les contrats CPU, fenêtres Édition/Jeu et échange réel du module avec Tracy ; les preuves GPU restent dans le job Debug.
