<!-- Proposition de frontière consommée par un projet externe ; détails dans le plan de phase.
     Le spike compare les fournisseurs sans ajouter de code au moteur. -->
# ADR-0017 — Projet, manifeste et interface publique

Date : 1 décembre 2026, amendé le 2 décembre 2026. Statut : **accepté**.

## Contexte

La cour est câblée au moteur et à ses tests. Un projet externe doit ajouter ses
composants et son gameplay sans modifier Somnium.

## Décision

- **Fourniture** : sources à SHA complet,
  construites avec le compilateur/preset du projet. Le paquet installé reste le
  témoin comparatif du [spike](../PROJECT_SPIKE.md) : sa préparation, les en-têtes
  générés et la matrice ABI/CRT ajoutent un cycle de distribution inutile à ce stade.
  Une façade unique `find_package(Somnium CONFIG REQUIRED)`,
  `somnium_add_project(MANIFEST ...)` et `somnium::game_api` masque le fournisseur.
  Aucun chemin moteur dans les fichiers versionnés : la commande le fournit.
  `somnium.lock.json` fixe SHA complet/version du contrat pour un projet externe ;
  un exemple interne utilise son arbre sans SHA. Écart : refus affichant attendu
  et fourni ; `upgrade` réécrit explicitement le verrou. Arbre moteur modifié :
  externe refusé, interne autorisé avec avertissement. La commande génère un
  `CMakeUserPresets.json` local ignoré par Git, avec emplacement moteur et presets
  iteration/shipping utilisables directement par l'IDE.
- **Manifeste v1** : nom affiché, identifiant stable, nom d'exécutable, version,
  scène initiale, mapping, racine d'assets, sources/includes du module, tests,
  polices (source/charset/licence), substitutions des rôles HLSL model/ui existants
  (source/étages/entrées/includes, mêmes layouts), et
  liste fermée des assets exportés. Chemins relatifs au manifeste, confinés au
  projet ; identifiants portables, collisions et versions/champs inconnus refusés.
- **API jeu** : core, données CPU assets, scene, input, ui et contrat Gameplay/
  commandes/registration de runtime, selon la liste d'en-têtes du plan. EnTT,
  GLM, tl::expected et nlohmann::json restent explicitement exposés ; Tracy
  seulement à travers les macros de profilage. Aucun SDL, platform, gpu, renderer,
  audio de sortie, ImGui ou en-tête privé, y compris dans les tests de projet.
  Scanner, dépendances réelles et graphe vérifient la frontière ; les hôtes ont
  une interface distincte.
- **Liaison** : iteration conserve une image moteur partagée et un module de jeu
  avec exports explicites ; shipping lie le jeu statiquement au lecteur.
  Version et empreinte ABI de l'ADR-0011 contrôlées avant factory ; aucun objet
  moteur dans le module. La source et l'état de jeu appartiennent au projet.
- **Cour** : `examples/courtyard` contient manifeste, code, tests et assets.
  Moteur compilable/testable seul, avec fixtures autonomes. Noms sérialisés des
  composants/actions/axes/contextes inchangés, indépendamment du namespace C++ :
  test avant/après, aucune migration. La CI construit aussi la cour copiée hors
  dépôt par la façade et exécute ses tests CPU. [Plan de déplacement](../PHASE_7_PLAN.md).

## Alternatives

SDK universel : ABI/CRT non garantis. Includes libres ou privés exportés pour
déplacer les tests : frontière invérifiable. Copie du moteur : divergence.

## Conséquences

La chaîne épinglée et le build initial du moteur sont requis, amortis par le
cache. Changer de fournisseur ultérieurement ne change pas le CMake du projet.

Preuves : frontière publique définitive, déplacement de la cour et second projet externe complet restent à démontrer.
