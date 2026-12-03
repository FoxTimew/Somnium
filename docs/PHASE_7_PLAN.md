<!-- Plan de validation et de déplacement proposé avant toute modification du moteur.
     Les chemins cibles sont des décisions à valider avec les ADR-0017 et ADR-0018. -->
# Phase 7 — Projets et export : plan de validation

Statut : **accepté**, précisions intégrées le 2 décembre 2026. Le moteur est le
produit ; la cour reste un banc d'essai. Les lots 1 et 2 sont autorisés, puis arrêt
au point de contrôle intermédiaire. Les preuves de ces lots sont rassemblées
dans le [bilan de migration](validation/phase-7/migration/README.md) ; les lots
3 et 4 attendent la validation de ce point de contrôle.

## Ordre et critères

| Étape | Travail | Preuve exigée |
| --- | --- | --- |
| Préalable | Mesurer le cache par preset et le parallélisme du poste ; corriger les causes observées | Rapports bruts, comparaison à cache chaud, durée et trois étapes les plus longues par job ; aucune preuve retirée |
| Spike isolé | Même projet externe via sources épinglées et paquet CMake installé, iteration et shipping | Windows et Linux, première configuration/compilation chronométrée, exécution, empreintes moteur intactes, difficultés et dépendances publiées |
| Lot 1 | Manifeste, interface publique et CMake ; déplacement de la cour | Contrats négatifs, tests CPU et mêmes références GPU ; construire le moteur seul sans l'exemple |
| Lot 2 | Hôte générique et commandes créer/construire/ouvrir/tester | Cour ouverte par chemin, édition/enregistrement, annulation et rechargements ; arrêt au point de contrôle intermédiaire |
| Lot 3 | Export, lecteur autonome, diagnostics et licences | Liste blanche, dépendances dynamiques, reproductibilité du contenu et tests d'erreurs |
| Lot 4 | Second projet issu du modèle hors du dépôt | Créer → construire → éditer/enregistrer → recharger → exporter → extraire ailleurs → rejouer ; aucune modification du moteur |
| Clôture | Retrait du spike, documentation, guide développeur | CI requise et profilage/tidy complet manuels verts ; essai du développeur ; aucune fusion sans validation |

## Contrats de projet et de build

- Aucun emplacement moteur dans les fichiers versionnés. La commande fournit
  `Somnium_DIR` au build et génère un `CMakeUserPresets.json` local ignoré par le
  modèle, avec iteration/shipping et les mêmes options que la CLI. Test : configure,
  build et tests directement par ces presets, sans commande Somnium intermédiaire.
- `somnium.lock.json` versionné : version de schéma, version du contrat et mode
  `workspace` sans SHA pour un projet physiquement sous `examples/` du moteur
  fourni ; mode `commit` et SHA complet pour tout projet externe. La commande
  `upgrade` choisit explicitement le nouveau moteur propre et réécrit le verrou
  atomiquement. Mauvais SHA/contrat : erreur avec les deux valeurs, jamais de
  réécriture automatique. Copier un exemple hors dépôt exige cette conversion
  explicite de son verrou avant construction.
- Arbre moteur modifié : toute modification Git non ignorée est signalée ;
  refus pour un projet externe verrouillé, avertissement pour un exemple interne.
  Aucune branche implicite ni option silencieuse de contournement. Tests sur
  modifications suivies/non suivies, ignorés, copie externe, verrou absent ou
  invalide, et échec d'écriture laissant le verrou précédent intact.
- Tous les parcours utilisent aussi un projet et un répertoire utilisateur avec
  espaces et caractères accentués sur Windows/Linux : créer, construire, ouvrir,
  enregistrer ; export/journal ajoutés au lot 3. Encodage UTF-8 explicite et
  arguments transmis sans concaténation shell.

- Manifeste versionné : succès minimal/complet ; champs absents, type erroné,
  version inconnue, doublons, nom d'exécutable invalide, chemins absolus, `..`,
  traversée par lien symbolique/jonction, alias de casse et collision de sortie
  refusés avec chemin de champ. Résolution relative au manifeste, jamais au cwd.
- Scène, mapping, code, tests, polices et shaders dans le projet ; dépendance
  moteur épinglée. Les capacités CMake publiques donnent les mêmes cibles et
  définitions quelle que soit la fourniture du moteur ; builds avec espaces
  dans le chemin et répertoire courant extérieur.
- Interface de jeu contrôlée aussi pour les tests du projet : scanner d'includes,
  depfiles et graphe CMake. Mutations qui incluent `SDL`, `platform`, `gpu`,
  `renderer`, ImGui, un en-tête privé par chemin relatif ou une dépendance non
  déclarée doivent échouer. Pas de propagation d'include privé par le SDK.
- Presets iteration et shipping : mêmes sources de jeu ; macros, CRT, compilateur
  et empreinte ABI cohérents. Module d'une autre version/configuration refusé
  avant la factory ; absence d'objets moteur dans le module prouvée comme avant.
- Aucun nom de cour ni chemin de projet dans `engine/` ou ses fonctions CMake.
  La création d'un projet ne copie aucun code moteur. Le modèle porte son propre
  composant sérialisé et un jeu minimal fonctionnel.
- Les shaders propres au projet sont des substitutions **déclarées** des rôles
  des programmes existants `model` (vertex, lambert, ambient, skinned) et `ui`
  (vertex, fragment), avec les mêmes bindings/layouts. L'outil assemble un unique
  manifeste de programme à partir des rôles moteur par défaut et des substitutions
  déclarées ; aucune collision de fichiers ne choisit implicitement un shader.
  Le projet reçoit les includes HLSL communs par CMake, sans accéder à gpu/renderer.
  Tests : rôle inconnu, étage erroné et signature incompatible refusés ; rechargement
  d'une substitution appartenant au projet et rollback. Aucune nouvelle passe,
  aucun matériau programmable ni shader de composition finale configurable.

## Surface d'inclusion directe proposée

Les chemins ci-dessous sont relatifs à `somnium/<module>/`. La fermeture
transitive des en-têtes fait partie du paquet, mais ne donne pas une permission
d'inclusion directe supplémentaire au projet. Les fonctions CMake publiques
appliquent les définitions de build ; le projet ne les recopie pas.

| Module | En-têtes autorisés au code et aux tests du projet |
| --- | --- |
| core | `assert.hpp`, `byte_reader.hpp`, `conventions.hpp`, `handle.hpp`, `log.hpp`, `logical_path.hpp`, `profile.hpp`, `result.hpp`, `screen.hpp` |
| assets | `manager.hpp`, `model.hpp`, `sound.hpp`, `font.hpp` |
| scene | `world.hpp`, `components.hpp`, `serialization.hpp`, `animation.hpp`, `audio.hpp`, `rotation.hpp` |
| input | `configuration.hpp`, `input.hpp` |
| ui | `context.hpp`, `layout.hpp`, `interaction.hpp` |
| runtime | `gameplay.hpp`, `game_commands.hpp`, `audio_commands.hpp`, `game_module.hpp` ; `module_abi.hpp` et son produit `module_build.hpp` pour l'entrée du module iteration |
| tiers exposés | GLM, EnTT, tl::expected, nlohmann::json aux versions du moteur ; doctest pour les seuls tests |

`runtime/engine.hpp`, `reloadable_game.hpp`, `fixed_step.hpp` sont réservés aux
hôtes et tests du moteur ; platform/gpu/renderer/debug_ui/audio de sortie sont
interdits au projet. Les en-têtes de touches/événements physiques sont utilisés
par la configuration et le rejeu de l'hôte ; le gameplay utilise actions/axes.
Le scanner vérifie aussi les chemins d'inclusion relatifs et la provenance des
depfiles, pour empêcher un accès privé par un autre nom.

## Outil de développement

- CLI avec codes de sortie et erreurs contextualisées : manifeste absent/invalide,
  outil de build absent, compilation échouée, module absent/incompatible ; pas de
  saut silencieux. Pas de shell construit à partir des noms fournis par le projet.
- Ouvrir deux projets successivement dans des processus distincts ; racines de
  données, modules, polices et shaders propres à chaque projet. Aucune sélection
  implicite de la cour. Enregistrer et Enregistrer sous restent confinés à la
  racine source du projet ; échec atomique sans état sale incohérent.
- Rejouer les transactions acquises : édition, duplication d'une vraie porte et
  remappage de référence interne, annuler/rétablir, Jouer/Arrêter, pause/reprise,
  recommencement, échange de module valide/invalide, échange de shader et refus
  de signature modifiée. Conserver les preuves d'underrun, allocations et Tracy.
- Les tests de mécanismes utilisent les fixtures du moteur ; ceux de comportement
  de la cour restent au projet ou lancent l'hôte par son interface de commande.

## Export et exécution hors du dépôt

Le guide de démarrage contient des blocs de commandes identifiés, lus et exécutés
tels quels par la CI du second projet : pas de deuxième scénario réécrit en Python.
Seuls les paramètres de l'environnement (chemins moteur/projet/utilisateur et
plateforme) sont injectés selon le guide. Toute commande non exécutée, inconnue,
ou divergence du scénario fait échouer la preuve.

Le second projet proposé est **Balise** : un objet original, un composant
`balise.Pulse` (période et amplitude), une caméra fixe et une action `Pulse` sur
un mapping distinct. Le rejeu d'édition change la période, le module rechargé
change la réponse à l'action, puis l'export doit reproduire les captures du build
shipping de ce projet. Aucun Character, Door, GameSession ou asset de la cour.

- Le manifeste d'export résout une liste fermée de fichiers et produits ; absence
  d'un asset référencé = erreur. Tests d'exclusion : HLSL, TTF source, fixtures,
  compilateurs, outils, sources C++, symboles ImGui, module iteration et fichier
  ajouté après construction. Vérification du graphe, du binaire **et** du contenu.
- Shaders SPIR-V/DXIL sous Windows ; SPIR-V sous Linux. Manifeste shader adapté
  aux seuls formats livrés, sans recompiler au lancement. Les atlas sont les
  produits hors ligne natifs aux quatre échelles, avec licence de police.
- Shipping Windows passe à `/MT` sans modifier aucune capture ni aucun rejeu
  acquis ; comparaison des empreintes de captures avant/après, mêmes références
  et sondes. Iteration conserve sa bibliothèque d'exécution partagée.
- Dépendances : contrôle récursif des imports Windows et des DT_NEEDED Linux,
  liste système explicite, rejet d'une bibliothèque issue d'un SDK ou d'un chemin
  de développement. Symboles séparés, rattachés au build par identifiant et SHA.
- Deux builds indépendants du même commit et des mêmes outils, dans deux chemins
  distincts, puis exports : mêmes fichiers/empreintes et manifeste ordonné ;
  métadonnées d'archive normalisées. Vérifier les dates des exécutables, chemins
  embarqués, identifiants générés et symboles, pas seulement zipper deux fois les
  mêmes produits. Un export n'écrit pas dans le projet source. Les chemins et dates
  temporaires ne déterminent ni le contenu ni l'identifiant de build.
  Un projet sans dépôt Git reste constructible : l'identité utilise sa version
  déclarée et l'empreinte de ses sources/manifeste ; le commit est ajouté s'il existe.
- Extraction dans un autre répertoire hors moteur/projet/build ; cwd distinct,
  PATH limité au système, variables Somnium/CPM/DXC/Vulkan SDK retirées. Rejeu
  complet de la cour et du second projet, captures moteur comparées aux preuves
  correspondantes de shipping. Répertoire d'installation non modifiable : aucun
  journal ni fichier de configuration créé dedans, aucune connexion réseau.
- Erreur provoquée (shader ou scène absent) : message natif lisible, code de sortie
  non nul et journal utilisateur borné avec version/build/backend/GPU/pilote.
  Tests du service neutre via sortie substituée ; essai visuel du dialogue natif.

## Déplacement de la cour

Destination proposée : `examples/courtyard/{project.json,CMakeLists.txt,src,include,tests,assets}`.
Les chemins logiques dans les scènes restent identiques. Les copies de fixtures
sont des données de test autonomes ; aucune copie de code moteur dans un projet.

| Existant | Destination ou traitement |
| --- | --- |
| `game/src`, `game/include` | Code de la cour dans `examples/courtyard` ; namespace propre au projet, aucun changement de gameplay |
| Tests caméra, collision, objectifs, animation, décisions audio, codecs et chaînes UI | Tests CPU du projet via l'API autorisée ; lecteur de fixture propre au test fondé sur `core::ByteReader` |
| Tests qui incluent `play_session.hpp`, `iteration_session.hpp`, `scene_editor.hpp`, `edit_session.hpp` | Séparer le test du mécanisme dans `engine/runtime/tests` avec jeu générique de fixture, du comportement réel prouvé par rejeu de la cour ; aucun en-tête privé exporté pour faciliter le déplacement |
| `game/tests/module_reload.cpp`, variantes de module et benchmark | Mécanisme dans les tests de runtime avec modules/scènes autonomes ; échange du vrai module et Tracy conservés comme intégration de l'exemple via l'hôte |
| `engine/runtime/tests/audio_lifecycle.cpp` et sa dépendance à la cour | Scène, sons et module propres aux tests moteur ; conserver les transactions et mesures d'underrun ; preuve du vrai projet exécutée séparément |
| Personnage original référencé par `engine/assets/tests` | Fixture autonome sous les tests d'assets, mêmes octets et licence ; l'import du personnage de l'exemple reste aussi testé par le projet |
| Modèles, sons, scènes, mappings de cour/titre/premier jouable et `playable_manifest.json` | Assets/manifeste du projet ; modèles/sons originaux et leurs générateurs restent avec l'exemple ; fichiers personnels exclus inchangés |
| Police Noto et charset de la cour | Déclarés par le projet ; produits hors ligne inchangés. Les tests UI du moteur ont leur propre source/licence de fixture, sans lire l'exemple |
| `assets/LICENSES.md`, licences des données conservées par les tests | Répartir les notices entre assets de l'exemple et fixtures du moteur ; conserver provenance et licence de chaque copie, y compris le rig tiers qui reste sous les tests d'assets |
| HLSL générique du renderer et conventions de binding | Ressources du moteur sous `engine/renderer/shaders` ; scènes et shaders exclusivement de preuve restent dans les tests du module concerné |
| `sandbox/src/main.cpp` | Options génériques/capture vers `tools/host` et lecteur `tools/player` ; valeurs par défaut et assemblage de la cour supprimés des outils |
| Scripts présentation/jeu/édition et `check_shipping` | Arguments de projet/manifeste explicites ; mécanisme générique sous `tools/`, attentes de gameplay/captures dans l'exemple |

Avant déplacement : inventaire avec SHA de chaque référence, fixture et capture.
Après : égalité des octets des images et des données qui n'ont pas changé ; les
provenances changent pour les chemins déplacés, avec diff explicite. Précision
validée le 2 décembre 2026 : actualiser aussi les seules empreintes rendues
obsolètes par ces substitutions de chemins dans les oracles et leurs provenances
(cas identifié : cinq SHA dans trois provenances, dont la provenance de police
référencée par l'oracle UI). Aucun calcul ni donnée d'oracle ne change. Les
oracles, sondes, géométries, seuils et rejeux ne sont pas recalibrés. Les rapports
historiques sous `docs/validation/` restent intacts et désignent leurs commits.
Un inventaire des noms de composants enregistrés, actions, axes et contextes
complète les SHA : il doit rester strictement identique, sans migration de scène.
La CI copie la cour hors dépôt, convertit explicitement son verrou, la construit
par la façade (chemin avec espaces/accents) et exécute tous ses tests CPU. Les
tests de mécanismes désormais privés au moteur restent couverts moteur seul.

## Extensions par module

| Module/outil | Extension nécessaire après validation |
| --- | --- |
| `core` | Valeurs neutres d'identité/version de build et contrat de sortie de journal injectable ; la façade Log conserve spdlog, Result et chemins logiques réutilisés |
| `platform` | Répertoire utilisateur, dialogue natif et sortie de journal borné, sans exposer de type natif ; racines explicites fournies par le manifeste, aucun défaut propre à la cour |
| `runtime` | Configuration de projet résolue injectée par l'hôte ; registre/module de jeu générique et diagnostics de lancement ; boucle et contrat Gameplay conservés |
| `scene`, `assets`, `input`, `ui`, `audio` | API déjà génériques : visibilité publique documentée, fixtures autonomes et paramètres d'assets/polices ; aucune nouvelle fonctionnalité de gameplay |
| `gpu`, `renderer` | Aucune nouvelle capacité de rendu ; programmes model/ui existants assemblés par l'outil à partir des rôles par défaut et substitutions de projet déclarées, avec les mêmes signatures |
| `debug_ui` | Identité du projet/racine d'enregistrement et erreurs de chargement via runtime ; mécanismes d'édition acquis inchangés |
| CMake | Paquet/façade publics, engine-only, fonction de déclaration de projet, presets par projet, ressources génériques, génération d'identité/ABI et séparation hôte/module/lecteur |
| `tools` | CLI créer/build/open/test/export, modèle, résolution/validation de manifeste, inventaire de licences, paquet déterministe, scanner de projet et preuves hors dépôt |
| Projet cour | Déplacement, suppression des accès privés dans ses tests, manifeste et tests propres ; aucune fonctionnalité ajoutée |
| CI | Mesures par preset, budget et cache ; preuve des deux fournisseurs du spike, projets externes et paquets ; captures acquises conservées |

## Matrice et points de contrôle

Windows : D3D12 et Vulkan sur RX 6600M ; Linux : lavapipe/Xvfb et ASan/UBSan.
Les presets debug/release/shipping/iteration et toutes les preuves acquises restent
requis. Profiling statique, iteration-profiling et tidy complet restent manuels
**exigés** avant remise de chaque point de contrôle et à la clôture. macOS reste
manuel, best effort, sans paquet dans cette phase.

Chaque fin de lot consigne durées par job, trois étapes les plus longues, taux
de cache par preset, cache froid/chaud et parallélisme réellement utilisé. Si un
job requis dépasse 50 minutes, proposer une correction ; aucun retrait de preuve
sans accord. Au lot 2, livrer les captures inchangées de la cour ouverte comme
projet ; à la clôture, fournir le guide que le développeur suivra hors du dépôt.
