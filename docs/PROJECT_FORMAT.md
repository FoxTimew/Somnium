<!-- Defines the project inputs shared by command-line tooling and CMake.
     Engine locations belong to invocation/local IDE state, never versioned metadata. -->
# Contrat de projet v1

Le manifeste `project.json` est relatif à son propre répertoire, indépendamment
du répertoire courant. Le validateur commun est `tools/projects/contract.py`.
Les objets refusent les champs inconnus et les clés JSON répétées. Les chemins
utilisent `/`, respectent la casse et désignent des fichiers existants dans le
projet ; `..`, chemins absolus, liens symboliques et jonctions sont refusés.
Espaces et caractères accentués sont admis dans les chemins et le nom affiché.

| Champ | Contrat |
| --- | --- |
| `schema` | Entier `1` |
| `id`, `executable` | Lettre initiale, puis lettres ASCII/chiffres/`_`/`-`, 63 caractères au plus ; noms Windows réservés refusés |
| `name` | Nom affiché non vide |
| `version` | `major.minor.patch`, suffixe de préversion facultatif |
| `assets_root` | Répertoire relatif au projet |
| `scene`, `input` | Fichiers JSON logiques relatifs à `assets_root` |
| `module` | `sources` : liste explicite de `.cpp` ; `include_dirs` : répertoires ; `entry` : `.cpp` de factory, distinct des sources |
| `tests` | Liste d'objets `name` et soit `sources` C++ (`include_dirs` facultatif), soit `script` Python ; noms uniques |
| `fonts` | Liste non vide d'objets `id`, `source`, `charset`, `license` ; identifiants de sortie uniques |
| `shaders` | Substitutions facultatives sous forme de liste, avec `role`, `source`, `stage`, `entrypoint`, `include_dirs` |
| `export` | `assets` : liste explicite de chemins logiques incluant scène et mapping initiaux ; espaces `shaders/` et `fonts/` réservés aux produits hors ligne |

Les listes facultatives sont des tableaux vides, pas des champs implicites. Les
chemins de code, polices et HLSL sont relatifs au projet. Les rôles HLSL admis
sont `model.vertex`, `model.skinned`, `model.lambert`, `model.ambient`, `ui.vertex`
et `ui.fragment`. Les deux rôles de vertex utilisent `vertex`/`vsMain`, ainsi que
`model.skinned` ; les autres utilisent `fragment`/`psMain`. La validation du
manifeste précède la compilation et la vérification des signatures réfléchies.

`somnium.lock.json` contient `schema: 1`, `contract: 1` et `mode`. Sous
`examples/` du moteur fourni, `mode: "workspace"` n'a aucun SHA ; ailleurs,
`mode: "commit"` exige `sha`, le SHA complet de 40 caractères. Copier un exemple
hors dépôt ne transforme pas implicitement son verrou. Un écart de contrat ou
de SHA affiche attendu/fourni et refuse le build. Toute modification Git suivie
ou non suivie et non ignorée du moteur interdit le verrou externe ; elle produit
un avertissement pour un exemple interne. Une montée de version est explicite,
avec remplacement atomique du verrou : un échec conserve le précédent.

Vérification indépendante du build :

```text
python tools/projects/contract.py <projet>/project.json --engine <moteur>
python tools/projects/contract.py <projet>/project.json --engine <moteur> --upgrade-lock
```

Le chemin du moteur ne figure ni dans le manifeste ni dans le verrou. Les
presets locaux d'IDE et le descripteur généré appartiennent à l'état local ou au
build ; leur génération fait partie de la façade CMake et de la commande de projet.

## Façade de compilation et commandes

Le CMake versionné du projet déclare ses langages C/C++, appelle
`find_package(Somnium CONFIG REQUIRED)`, puis
`somnium_add_project(MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/project.json")`.
Le moteur fourni est vérifié avant toute création de cible. `somnium::game_api`
porte les définitions et dépendances publiques ; la liste explicite des en-têtes
est `cmake/project/api.json`. Les tests ont la même frontière, plus doctest.
Includes récursifs, dépendances du compilateur et liens CMake sont contrôlés.
Ajouter une source ou une dépendance directement aux cibles générées est refusé.

Un test déclare soit `sources` C++ (et éventuellement `include_dirs`), soit un
`script` Python relatif au projet. Les scripts reçoivent `--host`, `--assets`,
`--products`, `--output` et `--iteration ON|OFF`. L'hôte CPU est un outil de test
du moteur : les scénarios du projet passent par les vraies sessions de jeu et
d'édition, sans fenêtre/GPU et sans exporter leurs en-têtes privés. Le script
copie les assets avant tout scénario d'enregistrement et vérifie le rapport JSON.
En iteration, `--modules` donne aussi la racine des publications construites.
Le modèle fournit un exemple de rejeu, mesure d'allocations, édition, annulation,
rétablissement et enregistrement. Les tests C++ gardent exactement l'API jeu.

`module.test_variants`, facultatif, décrit des modules réservés aux tests
iteration : `name`, `source_definitions`, `entry_definitions`. Les deux derniers
objets associent des macros préfixées `<ID_EN_MAJUSCULES>_TEST_` à des entiers
signés 32 bits ; aucune définition du moteur n'est modifiable. Des définitions
de source identiques partagent les mêmes objets et la même génération de types ;
les factories peuvent injecter des échecs distincts. Publications réservées sous
`<name>.json`, nom `game` interdit. Aucun de ces modules n'existe en shipping.

Le protocole de scénario v1 porte `scene`, `input`, `replay` (vide si absent),
`steps`, `extent`, les pas `samples` et les intervalles inclusifs `measure`.
`labels` peut demander la recherche de chaînes émises avec une police logique ;
`editor` porte des commandes d'édition horodatées, réservées à iteration.
Hors édition, `restore` demande une reconstruction de World aux pas indiqués,
avant leurs entrées ; l'hôte vérifie l'instantané exact et les demandes de polices/images conservées.
`modules` sélectionne une racine de publications et des échanges horodatés
(`step`, `publication`, `expect_error`), en iteration et sans `restore` ni `editor`.
L'hôte vérifie l'état canonique/temporel, l'instantané de départ et les assets
conservés, puis applique la même neutralisation d'input que l'hôte graphique.
`benchmark` mesure séparément capture et restauration (20 échauffements,
200 mesures, 16 instantanés retenus) ; `tracy` exige un collecteur connecté.
Le script Tracy reçoit un scénario du projet et les noms de zones attendues :
il vérifie leur présence dans la trace ainsi qu'un échange réellement accepté.
La limite de 64 images, les ABI refusées et les transactions de restauration
restent prouvées séparément par les fixtures autonomes de runtime.
Le rapport conserve les instantanés canoniques/temporels aux pas demandés, le temps
de simulation, les décisions audio, l'état d'annulation et le nombre d'allocations
mesurées pendant les entrées, la mise à jour et l'émission d'interface. Les noms
de composants et les attentes restent dans les tests du projet.

La cible de test `<id>_composition_proof` utilise la même factory publique pour
mesurer la composition scène/UI hors écran. Elle reçoit backend, produits,
assets, scénario et répertoire de résultats. Le scénario fournit les chemins
`scene`, `input`, `font` et les libellés `counter_prefix`/`counter_separator` ;
aucun nom de composant ni texte du jeu n'est compilé dans cet hôte. Il conserve
le protocole de mesure acquis : 120 frames sans allocation après échauffement,
puis 60 mesures alternées des trois chemins (direct, linéaire, linéaire avec UI).
Le script `tools/gpu/run_game_ui.py` contrôle les couches de validation et reçoit
explicitement `--assets`, `--scenario` et `--min-quads` depuis la preuve du projet.

Les racines de données dépendent de `SOMNIUM_DATA_MODE`, pas du mode de liaison :
`DEVELOPMENT` lit produits puis sources, y compris avec le jeu statique ; seul
`COOKED` copie les assets déclarés et interdit toute racine source au lecteur.
Les chemins d'écriture d'éditeur et de module restent réservés à iteration.

L'entrée déclarée définit
`somnium::Result<somnium::runtime::Gameplay*> createProject(somnium::runtime::ModuleRegistration&)`.
Elle inscrit ses codecs et ses types de stockage, puis fournit une instance de
Gameplay. L'hôte en prend possession. L'adaptateur ABI appartient à l'outil ; le
projet n'embarque aucun objet d'implémentation du moteur.
`stop()` libère les liaisons et ressources externes du jeu sans réinitialiser
les composants de World : l'échange capture cette progression après l'arrêt.
Un recommencement passe par `afterRestart()` et l'instantané de départ.
Les types privés du jeu utilisent le namespace non inline
`SOMNIUM_PROJECT_GENERATION` fourni par la façade, comme le modèle : l'empreinte
des sources/en-têtes de jeu change leurs identités EnTT à chaque génération,
sans modifier les noms persistants des codecs (ADR-0011).

```text
python <moteur>/tools/projects/somnium.py create <nouveau-projet> --engine <moteur> --id monjeu
python <moteur>/tools/projects/somnium.py build <projet> --engine <moteur> --preset iteration
python <moteur>/tools/projects/somnium.py test <projet> --engine <moteur> --preset iteration
python <moteur>/tools/projects/somnium.py open <projet> --engine <moteur> --preset iteration
python <moteur>/tools/projects/somnium.py upgrade <projet> --engine <nouveau-moteur>
```

`--cmake`, `--ninja`, `--c-compiler`, `--cxx-compiler`, `--shadercross` et
`--compiler-launcher` sélectionnent les outils locaux ; `--jobs` borne le
parallélisme. Le bootstrap de shadercross reste explicite. Sous Windows, lancer
depuis l'environnement MSVC épinglé. `presets` régénère uniquement les presets
locaux ; un fichier de presets étranger est préservé avec une erreur explicite.
L'empreinte du moteur, du contrat et des outils sépare les répertoires de build.
L'IDE peut ensuite appeler directement `cmake --preset iteration`,
`cmake --build --preset iteration` et `ctest --preset iteration` dans le projet.
Sous Windows, garder `CPM_SOURCE_CACHE` court, utiliser les répertoires courts
de CPM 0.43.2 et Ninja 1.13.2 épinglé. Ninja 1.11 ne retrouve pas certaines
dépendances dont le chemin relatif joint au répertoire de build dépasse 260
caractères. Le probe natif couvre ce cas avec des accents ; la preuve du projet
compare aussi les dates des objets avant/après un build sans modification et
échoue s'ils sont recompilés.

`open` accepte après `--` les options génériques de l'hôte (backend, rejeu,
capture, édition). Le descripteur généré fournit scène, mapping, racine source
et module ; aucune sélection implicite d'un exemple. Les produits de police et
de shaders précèdent les assets sources, qui ne sont pas copiés en iteration.
L'enregistrement reste confiné à la racine source du projet.

Le rechargement du module suit sa publication : reconstruire le projet dans un
autre terminal pendant que l'hôte tourne avec `--watch-gameplay on`. Pour les
shaders, lancer `tools/shaders/watch.py --build <build> --watch-directory
<build>/projects/<id>/shader-watch --config Debug --program ui`, et activer
`--watch-shaders on` sur l'hôte. Le champ `shader_watch` de
`<build>/somnium-project.json` donne le répertoire de la configuration choisie.
Ce champ inclut le dernier dossier de configuration (`Debug`, par exemple) ;
`--watch-directory` reçoit son parent, et `--config` ce dernier nom.
Les compilateurs restent dans ce processus d'outil séparé de l'hôte.

Les polices sont rasterisées hors ligne aux quatre échelles ; leurs licences
accompagnent les produits. Une substitution HLSL doit conserver la signature du
rôle moteur. Le CLI shadercross épinglé n'accepte qu'un répertoire `-I` : lorsque
plusieurs racines sont déclarées, ou qu'une racine contient des caractères non
ASCII, DXC prétraite les includes puis shadercross
produit les trois formats. Le depfile DXC reste calculé sur la source originale
et tous ses includes ; le chemin à un seul include des preuves acquises reste
inchangé. Une signature différente bloque la publication avec « Restart required ».

## Projet cour et scripts de preuve

La cour et ses données vivent sous `examples/courtyard`. Son CMake n’appelle que
`find_package(Somnium CONFIG REQUIRED)` et `somnium_add_project(MANIFEST ...)`.
Le build racine ajoute cet exemple par la même façade ;
`SOMNIUM_BUILD_EXAMPLES=OFF` l’exclut entièrement. Ses noms sérialisés `game.*`
et ceux des mappings restent inchangés malgré le namespace C++ `somnium::courtyard`.
La copie hors dépôt exige `upgrade` avant build/test : aucun chemin relatif
vers le moteur n’est conservé dans le projet.

`<build>/somnium-project.json` expose les chemins locaux de l’hôte, des produits,
du module, des rapports CPU et du manifeste. Les scripts CI les lisent sans
reconstituer l’arborescence des exécutables. Le build du dépôt isole chaque sortie
sous `projects/<id>/bin` ; un build externe emploie son propre `bin`. Ces métadonnées
ne sont pas versionnées et ne constituent pas un manifeste d’export.

Les scripts Python de preuve appartenant à un projet peuvent utiliser
`proof_support` lorsqu’ils sont lancés par
`python <moteur>/tools/projects/proof_script.py <script-du-projet> <arguments>`.
Cette API d’outil expose `convert_frame`, `check_ui`, `read_png`, `write_png`,
`native_validation_error` et `replace` (publication atomique). Elle réutilise
les vérificateurs du moteur, sans les copier dans le projet. Les attentes de
comportement, scènes et sondes propres à la cour restent dans ses tests.
Les scripts CPU déclarés par le manifeste reçoivent `--host`, `--assets`,
`--products`, `--output`, `--iteration` et, en iteration, `--modules`.
