<!-- Validation humaine et mesures de clôture après l’allègement CI accepté.
     Les rapports conservent leurs octets ; les captures de contenu restent celles du lot 3. -->
# Phase 6 — Clôture

Le propriétaire valide le premier jouable le **1 décembre 2026** : clavier/souris
1080p complet, Xbox Wireless Controller 720p complet, passages rapides dans les
deux autres combinaisons et lancement shipping sans argument. Écoute au casque ;
backend non précisé. Les passages rapides ne sont pas déclarés comme des parcours
complets. Détail et protocole : [PLAYTEST.md](../../../PLAYTEST.md).

Commit unique d’allègement CI : `993dd4394fdbdca3ea679b71e9d00de70be2ec82`.
La [CI requise](https://github.com/FoxTimew/Somnium/actions/runs/46689494311) teste
la fusion virtuelle `b3cccbd` dont l’arbre est [identique](tree-proof.json) à ce
commit. Le [contrôle manuel](https://github.com/FoxTimew/Somnium/actions/runs/46689510311)
teste directement `993dd43`. Les deux workflows sont verts. La phase est intégrée
à main par merge `--no-ff`, repérée par le tag `phase-6` ; aucune phase suivante.

## Durées constatées

| Job | Durée GitHub hors attente | Trois étapes internes les plus longues |
| --- | --- | --- |
| Windows requis | **34 min 34 s** | parcours shipping D3D12 246,454 s ; parcours shipping Vulkan 244,968 s ; tests iteration 191,734 s |
| Linux requis | **43 min 48 s** | tidy ciblé 996,596 s ; build ASan/UBSan 240,515 s ; parcours shipping lavapipe 222,479 s |
| Windows manuel | 13 min 08 s | build iteration-profiling 218,468 s ; build profiling 206,063 s ; tests iteration-profiling 157,547 s |
| Linux manuel | 24 min 49 s | tidy complet 929,894 s ; build iteration-profiling 177,887 s ; build profiling 114,434 s |

Chaque job requis reste sous **50 minutes**. Runs sur caches persistants déjà
alimentés, avec répertoires de build neufs. Les statistiques sccache capturées
sont jointes ; elles ne certifient pas un taux de hit sur le job entier. Les
temps des scripts sont monotones et excluent le checkout ; les durées GitHub
proviennent des horodatages du job. Les deux configurations tidy et la charge
concurrente diffèrent : leurs durées seules ne mesurent pas le gain du filtrage.

Sources : [jobs requis](required-jobs.json), [jobs manuels](checkpoint-jobs.json),
[mesures des scripts](measurements.json), rapports `run.json` et journaux voisins.

## Couverture conservée

- Requis sur chaque OS : 44/44 CTest debug et release, 43/43 shipping, 51/51
  iteration ; format, architecture, gardes shipping, fenêtres, édition,
  enregistrement, rechargements shaders/module et parcours complet du jeu.
- Linux : [tidy ciblé](linux-required/tidy-changed-selection.json) **114/134
  sources**, 163 objets/variantes considérés, depuis main de phase 5. Les tests
  de depfiles réels passent sous MSVC et Clang : en-tête transitif avec espaces,
  unité indépendante exclue, modification et retour au cache.
- Manuel exigé aux points de contrôle et fins de phase : 44/44 CTest profiling
  statique, 51/51 iteration-profiling par OS ; Tracy prouve les deux générations
  du jeu et 64 images retenues. Linux : [tidy complet](linux-checkpoint/tidy-full-selection.json)
  **134/134 sources**, toutes variantes, dans la configuration iteration-profiling.
- [ASan/LSan/UBSan Linux](linux-required/logs/sanitizers.log) : 49/49 tests CPU
  et 2/2 tests de fenêtre, sans diagnostic.
- D5/cube/scène/skinning/UI et captures sont verts sur D3D12/Radeon,
  Vulkan/Radeon et Vulkan/lavapipe. Les **39 captures shipping** sont identiques
  octet pour octet aux [captures finales du lot 3](../lot-3/README.md#captures),
  treize par backend. Les rapports de cette exécution sont conservés ici.

Le preset profiling statique est déplacé avec accord explicite ; aucune autre
preuve fonctionnelle n’est retirée. Configuration/version tidy modifiée ou
en-tête supprimé force l’analyse complète ; dépendance absente/périmée échoue.
La politique et les commandes locales sont dans [CI_RUNNER.md](../../../CI_RUNNER.md)
et l’[ADR-0006](../../../adr/0006-ci-auto-hebergee.md). Le contenu du jeu reste celui
de `4d0c180` validé humainement. WARP et macOS ne deviennent pas couverts par cette
clôture ; leurs limites restent celles de l’ADR-0006.
