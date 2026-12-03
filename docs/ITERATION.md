<!-- Usage des outils d’édition et de rechargement de shaders et gameplay.
     Les preuves partagent les commandes de l’UI et la publication hors ligne. -->
# Itérer sur la scène, les shaders et le gameplay

Configurer/compiler/tester avec le preset `iteration`, puis lancer
`build/iteration/projects/courtyard/bin/somnium-host --mode edit` (ajouter `.exe` sous Windows).
En iteration, l'hôte importe `somnium_engine_shared` et charge le module
`courtyard_game_module` ; SDL et, en profilage, le client Tracy sont également partagés.
Les presets sans iteration restent statiques, démarrent en Jeu et
n’incluent aucun outil d’édition ; shipping conserve les capacités de snapshot/v2
de scene, sans interface, mode d’édition ni écriture de sources.

Pour recharger les shaders, ajouter `--watch-shaders on` et lancer en parallèle
`python tools/shaders/watch.py --build build/iteration
--watch-directory build/iteration/projects/courtyard/shader-watch --config Debug`.
Voir le [protocole de publication et ses preuves](SHADERS.md#rechargement-en-iteration).

## Recharger le gameplay

Le build complet publie le module initial sous `build/iteration/projects/courtyard/bin/modules/`.
Lancer l'hôte avec `--watch-gameplay on`, puis modifier les sources de
`examples/courtyard/` et construire sa seule cible de publication :

```sh
build/iteration/projects/courtyard/bin/somnium-host --watch-gameplay on --watch-shaders on
cmake --build --preset iteration --target courtyard_game_module_publication --parallel 2
```

Ce sont deux commandes dans des terminaux distincts ; garder le processus sandbox
ouvert pendant le build. Le watcher HLSL se lance séparément, comme décrit plus haut.
Sans l’option de surveillance, le module initial est chargé une fois et aucun
sondage périodique du gameplay n’a lieu. `--module-root <chemin-absolu>` permet une
publication isolée pour les preuves. L’usage d’iteration est celui du build de
développement ; la distribution cuite reste hors périmètre de cette phase.

La publication Python vérifie la présence du binaire et des symboles Windows,
les copie dans une génération immuable, puis remplace `game.json` atomiquement.
Platform en charge une seconde copie unique avec le même nom DLL/PDB. Les sorties
du linker restent réinscriptibles ; la CI le vérifie pendant l’exécution.
Le moteur observe le manifeste à 4 Hz et échange uniquement avant un pas fixe.

Tout l’état durable doit être dans World et passer par les codecs ; `start`
reconstruit seulement les caches dérivés. Le retrait des codecs, stockages EnTT,
groupes, contextes et abonnements précède la restauration dans le nouveau World.
Les références durables hors World sont des PersistentId. Les historiques
précédent/courant, la file d’input et les instantanés Play/Stop et Undo/Redo sont
préservés ; un nouveau codec doit pouvoir lire chacun de ces instantanés.

Un module absent, invalide, incompatible ou dont `start` échoue est refusé :
l’ancien jeu reprend son état et le panneau d’itération affiche le diagnostic.
L’entrée C vérifie l’empreinte avant tout échange C++ : compilateur, CRT/stdlib,
build moteur, options et taille/alignement des contrats. `ComponentCodec.editor`
reste conditionnel, avec l’option iteration dans cette empreinte. Un changement
moteur/ABI exige un redémarrage, pas une migration implicite. Les types privés du
jeu portent un namespace de génération non inline, pour distinguer les dispositions
dans EnTT sur MSVC comme sur Clang ; les noms persistants des codecs restent stables.

Les images déjà chargées restent mappées jusqu’à la sortie du processus, car Tracy
peut conserver leurs descriptions de zones. La limite est de 64 images, y compris
les candidats chargés puis refusés ; à la limite, l’ancien jeu continue et demande
un redémarrage. Le panneau affiche le nombre et la somme des tailles des fichiers
retenus, **pas** une mesure de mémoire résidente. Les copies et générations sur
disque vivent dans le build ; les builds CI suivent le nettoyage du runner.

Le test CPU `courtyard_scenarios_tests` échange les vrais composants de la cour à
la porte partiellement ouverte, vérifie une disposition modifiée et une vitesse
doublée, ainsi que les refus et le retour arrière. Les fixtures autonomes de
`somnium_module_fixture_tests` couvrent aussi abonnements et limite d'images.
`python tools/projects/proof_script.py examples/courtyard/tests/gameplay/prove.py
--executable build/iteration/projects/courtyard/bin/somnium-host --backend vulkan
--output /chemin/preuves` complète cette preuve par une capture moteur après échange
dans un seul processus. D3D12 est aussi requis sous Windows. Les jobs manuels
iteration-profiling connectent un collecteur Tracy et vérifient les zones des deux
générations dans la trace, au-delà du simple chargement de la bibliothèque.

## Édition

La caméra d’outil est indépendante de la scène : bouton droit et souris pour
regarder, W/A/S/D pour se déplacer, Q/E verticalement, molette pour avancer/reculer.
Elle n’est jamais enregistrée. Les inputs captés par ImGui ne la commandent pas.
Sans caméra active dans la scène, elle démarre à (0, 3, 6) m : une scène dont
la caméra a été supprimée reste éditable et peut être réparée.

Dans la hiérarchie, sélectionner une entité par son identité persistante.
**Create entity** crée une racine avec un ID généré ; **Delete subtree** supprime
toute sa branche. **Parent ID** puis **Reparent** change son parent ; laisser
l’ID vide pour une racine. Un cycle ou une référence pendante est refusé.

Choisir **Component**, modifier les champs, puis **Apply validated edit**.
Renommer via `somnium.Name`. **Add** propose les codecs absents ; les défauts
ne dispensent pas de compléter les références, par exemple le chemin
`models/courtyard-wall.glb` de MeshRenderer. **Remove component** retire un
composant facultatif ; Name, Transform et Hierarchy restent requis.
Le jeu fournit ses codecs et des indications de champs, jamais du code ImGui.
Les quaternions ont une vue Euler en degrés ; aucune conversion n’est appliquée
sans changement. **Raw JSON** permet aussi d’éditer objets, tableaux et valeurs nulles.
**Scene settings** expose l’ambiant, le fond et l’ID de la caméra active.

Une erreur de validation conserve le World actif et l’indicateur de modifications.
Les règles de gameplay plus larges restent vérifiées par `start` : par exemple,
les colliders de la cour doivent être des racines. Un Play refusé laisse l’édition
intacte. Les modifications de brouillon doivent être appliquées avant Save.

## Jouer, arrêter, enregistrer

**Duplicate subtree** copie l’entité sélectionnée et ses descendants, avec de
nouveaux PersistentId. Les codecs ordinaires lisent chaque copie ; leur résolveur
remappe les références internes (notamment Door → pivot) et conserve les références
externes ainsi que le parent externe. L’ordre reste canonique par ID. L’opération
est transactionnelle et appartient à la pile Undo/Redo ; Save conserve cette pile.
Le rejeu d’édition utilise `{"op":"duplicate","id":"door-west"}`. La preuve
requise duplique une vraie porte de la cour, la déplace, annule, rétablit et enregistre.

Sans `--mode edit`, le sandbox démarre en Jeu. **Play** prend un instantané,
restaure un candidat puis appelle start au tick courant. **Stop** arrête le jeu
et restaure exactement l’état d’édition, y compris les historiques, les IDs et
les demandes d’assets. Aucun fixedUpdate de jeu n’est appelé en Édition.

**Save** est refusé en Jeu. En Édition, la scène chargée est enregistrée en v2
canonique : clés/entités triées, UTF-8/LF, floats et quaternions à aller-retour exact.
Deux Save successifs ne changent ni les octets ni le fichier s’il est déjà identique.
**Reload** valide un candidat ; cocher l’abandon des modifications pour recharger
une scène dirty. Un fichier invalide ou un asset Failed ne remplace pas World.

**Undo/Redo** restaurent les états complets, y compris les historiques des codecs.
La pile commune contient au plus 16 états et 16 Mio ; les états les plus éloignés
du curseur sont évincés. Une édition nouvelle coupe la branche Redo ; une erreur
de validation ou de restauration ne change ni la pile ni le World actif.
Save conserve la pile : revenir à sa valeur canonique éteint l’indicateur dirty.
Reload réussi vide la pile ; Play/Stop la conserve, mais Undo/Redo sont refusés
en Jeu. Une opération dont un instantané dépasse seul 16 Mio est refusée avec
un diagnostic ; elle ne sacrifie pas silencieusement l’historique.

La racine source par défaut est `assets/` du dépôt. `--source-root /chemin/absolu`
permet une autre racine existante ; `--scene scenes/exemple.json` choisit la scène.
La lecture essaie les shaders compilés à côté du binaire, cette racine, puis les
sources du dépôt. Seule la racine explicitement choisie reçoit les écritures.
Aucun asset source n’est copié dans le build ; aucun Save As n’est implicite.

Platform refuse les chemins sortants et symlinks d’évasion, vérifie les octets
observés, écrit un temporaire voisin exclusif, le synchronise, revérifie la source
puis le remplace atomiquement. Une modification externe impose Reload. Ce contrôle
optimiste ne constitue pas un verrou entre éditeurs concurrents. Sur POSIX,
un échec de synchronisation du répertoire après renommage est signalé comme
« publié, durabilité incertaine » ; il ne prétend pas que le fichier est inchangé.

## Preuves et coût

`python tools/projects/proof_script.py examples/courtyard/tests/iteration/prove.py
--executable build/iteration/projects/courtyard/bin/somnium-host --backend vulkan
--output /chemin/preuves` exécute les commandes versionnées et les événements neutres.
Le scénario crée, assigne un modèle, déplace, reparente, édite un composant de jeu,
retire un composant/sous-arbre, teste des refus puis Save/Play/Stop. Un second
processus recharge le fichier publié. Les images scène + UI viennent du moteur,
sans lecture du bureau ni injection système. La zone de scène après Stop et
redémarrage doit être strictement identique à celle de l’édition enregistrée.
Les fichiers JSON sont préparés uniquement dans le répertoire de preuve.

`tools/ci/windows.ps1 iteration-proof --backend direct3d12 --run-id <run>` et
`bash tools/ci/linux.sh iteration-proof --backend vulkan --run-id <run>` utilisent
le binaire iteration construit dans ce run. Les jobs requis les appellent sur
D3D12/Vulkan Radeon et Vulkan lavapipe. Les preuves D5/cube/scène restent inchangées.

CTest lance le scénario `snapshot-benchmark` de `courtyard_scenarios_tests` via
l'hôte CPU générique : 20 chauffes, 200 captures et restaurations, p50/p95/max
et mémoire de 16 états. Son rapport est sous `<build>/examples/courtyard/test-reports/scenarios/`
dans le build racine, ou `<build>/test-reports/scenarios/` pour le projet externe.
La capture Debug de 5–7 ms et optimisée de 0,3 ms est payée par édition validée,
jamais par frame ; le seuil de 1 ms a été retiré. La variante
`iteration-profiling` mesure aussi ce coût avec optimisation et Tracy, dans
des jobs manuels exigés aux points de contrôle.
Les [mesures et preuves intégrées](validation/phase-4/rechargement/README.md)
conservent p50/p95/max des deux opérations, en Debug et avec optimisation,
ainsi que les captures moteur et les traces Tracy après échange de module.
