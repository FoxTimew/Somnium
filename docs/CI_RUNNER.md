<!-- Exploitation locale des runners ; aucun secret ni token d'enregistrement dans ce document. -->
# Runners Somnium

Windows et Linux/WSL2 sont requis. Le workflow macOS manuel reste best effort.
La politique est fixée par l'[ADR-0006](adr/0006-ci-auto-hebergee.md), amendé le
1 décembre 2026. Exploitation quotidienne : [Démarrer les runners Somnium](DEMARRER_RUNNERS.md).

## Installation Windows

Le runner FOXTIMEW-LAPTOP est enregistré avec `self-hosted`, `Windows`, `X64`.
Mode réel : **tâche planifiée non élevée en session interactive**, sous le compte
personnel **Foxti**, sans compte dédié. La tâche « Somnium Runner Windows » utilise
un jeton utilisateur non élevé ; les jobs ne s'exécutent jamais en administrateur.
Ce choix privilégie la praticité sur la machine personnelle d'un seul contributeur.

Les versions sont épinglées dans [toolchain.json](../tools/ci/toolchain.json) :
Python 3.12.12, CMake 3.31.6, Ninja 1.13.2, MSVC 14.51.36231 (VS 18.11.1),
Windows SDK 10.0.26100.0, LLVM/clang-format/clang-tidy 18.1.8,
Git LFS 3.7.0, Vulkan SDK 1.4.363.0, sccache 0.18.0.
MSVC inclut les ressources anglaises (`en-US`, `VSLANG=1033`) : les diagnostics
français non UTF-8 sont altérés par sccache 0.18 en sortie redirigée, ce qui casse
le suivi d'en-têtes Ninja ([défaut amont](https://github.com/mozilla/sccache/issues/2864)).
`doctor` refuse cette configuration incomplète et les sessions élevées.
La façade MSVC détecte aussi les chemins non ASCII (projet, build, arguments et
répertoires d'inclusion) : elle lance alors MSVC directement, avec diagnostic
explicite, pour préserver les dépendances accentuées que sccache 0.18 altère même
en anglais. Les builds ordinaires du runner gardent le cache. Le probe natif
vérifie l'invalidation après modification d'un en-tête accentué et l'absence de
recompilation sans modification ; les temps des projets externes incluent ce coût.
Ninja 1.13.2 remplace 1.11.1.3 : ce dernier ne retrouve pas certaines dépendances
externes dont le chemin relatif, joint au répertoire de build, dépasse 260 caractères.
Le [support des chemins longs](https://github.com/ninja-build/ninja/releases/tag/v1.12.0)
évite deux recompilations à chaque ouverture du projet externe par l'IDE.
Le probe couvre cette longueur avec un en-tête accentué : modification détectée,
puis aucune recompilation à sources inchangées (échec reproduit avec 1.11).

Depuis le dépôt, dans un PowerShell **administrateur**, une fois :

```powershell
& ./tools/ci/provision_windows.ps1 -Root C:/SomniumCI -Machine
```

Cette passe installe les outils absents et Graphics Tools pour la couche debug
D3D12. Elle réutilise MSVC si la version exacte est déjà présente. Les téléchargements
sont vérifiés par SHA-256 ; aucune modification du contrôle d'application.
Le compte runner peut répéter la passe portable sans `-Machine` ; l'exécution CI
n'appelle jamais la passe administrative. Un redémarrage demandé par l'installateur
doit être fait avant de lancer les jobs.

Pour réenregistrer le runner sous le compte personnel Foxti : arrêter son listener actuel,
puis suivre Settings → Actions → Runners → New self-hosted runner → Windows x64.
Décompresser et vérifier le package indiqué par GitHub dans `C:\ActionsRunner`,
exécuter `config.cmd` sans élévation (URL du dépôt, nom FOXTIMEW-LAPTOP,
labels par défaut `self-hosted,Windows,X64`, work `_work`), sans installer de service.
Saisir le token d'enregistrement éphémère à l'invite. Ne pas conserver de token
personnel ; retirer l'ancienne inscription si GitHub demande de remplacer le nom.

Créer une tâche planifiée pour ce compte : déclencheur à son ouverture de session,
« Exécuter uniquement si l'utilisateur est connecté », privilèges normaux,
copier `tools/ci/start_windows_runner.ps1` dans `C:\ActionsRunner\start.ps1`,
action `powershell.exe -NoProfile -File C:\ActionsRunner\start.ps1`, dossier
`C:\ActionsRunner`. Ce lanceur expose Git LFS épinglé avant l'étape checkout.
Ne pas lancer un second listener si l'instance actuelle est déjà active. Conserver
la session ouverte et déverrouillée pendant les preuves de présentation.
La commande `windows.ps1 doctor` contrôle la session ; session 0 échoue en mode
interactive. L'option locale `--window-mode service` marque fenêtres/captures
« non validé » ; elle n'est pas utilisée par le workflow requis.

## Installation Linux dans WSL2

Dans PowerShell administrateur, si Ubuntu n'existe pas :

```powershell
wsl --install -d Ubuntu-24.04
```

Installation réelle : Ubuntu-24.04, compte personnel **foxti**, service systemd
**actions.runner.FoxTimew-Somnium.FOXTIMEW-WSL.service**, avec User=foxti et
WorkingDirectory=/home/foxti/actions-runner. Les jobs ne tournent pas sous root.
Le checkout Actions est sur ext4 dans /home/foxti/actions-runner/_work/Somnium/Somnium,
jamais sous /mnt/c. sudo est réservé à l'installation/administration du service.

```sh
# Passe administrative de paquets système :
sudo bash tools/ci/provision_wsl.sh --root /home/foxti/somnium-ci
# Passe portable depuis foxti, sans sudo :
bash tools/ci/provision_wsl.sh --root /home/foxti/somnium-ci
```

Le script impose Ubuntu 24.04, Clang/clang-tidy 18.1.3 (paquets exacts du verrou),
Python 3.12.12, CMake/Ninja/format/LFS/sccache épinglés et le SDK Vulkan vérifié.
Mesa fournit lavapipe ; les versions des paquets de plateforme restent consignées
dans les journaux. Xvfb fournit un écran pour les tests, sans dépendance à WSLg.

Dans GitHub : Settings → Actions → Runners → New self-hosted runner → Linux x64.
Exécuter les commandes de téléchargement et vérification données par GitHub dans
`/home/foxti/actions-runner`, puis `./config.sh` pour
`https://github.com/FoxTimew/Somnium`, nom `FOXTIMEW-WSL`, labels par défaut
`self-hosted,Linux,X64`, work `_work`. Saisir le token éphémère dans l'invite,
jamais dans un script, fichier versionné ou journal. Lancer `./run.sh` comme
foxti après `export PATH="$HOME/somnium-ci/tools/bin:$PATH"` : checkout
a besoin de Git LFS avant les scripts de build. Un service systemd avec
`User=foxti` et ce même PATH convient pour Linux ;
la tâche Windows « Somnium Runner WSL » maintient Ubuntu active via
C:/ActionsRunner/start_wsl.ps1 à l'ouverture de session. Vérifier les deux états Online.

## Commandes et stockage

Entrées identiques en local et CI : `tools/ci/windows.ps1` et `tools/ci/linux.sh`,
suivies d'une opération et des mêmes options. Exemples :

```powershell
& tools/ci/windows.ps1 doctor --run-id manuel
& tools/ci/windows.ps1 shader-toolchain --run-id manuel
& tools/ci/windows.ps1 configure --preset debug --run-id manuel
& tools/ci/windows.ps1 build --preset debug --run-id manuel
& tools/ci/windows.ps1 test --preset debug --run-id manuel
& tools/ci/windows.ps1 gpu --backend direct3d12 --run-id manuel
& tools/ci/windows.ps1 captures --backend direct3d12 --run-id manuel
```

Autres opérations : `format`, `compiler-cache`, `tidy`, `sanitizers`, `cleanup`, `pipeline`,
`iteration-proof`, `shader-reload-proof`, `gameplay-proof`, `iteration-profiling`,
`checkpoint-validation`, `title-captures`, `playable-authoring`, `playable-captures`
et `project-spike` (expérience temporaire de phase 7), `engine-only`,
`project-facade` et `project-copy`.
`pipeline` ordonne version/format/architecture → shaders → debug/tests/GPU hors
écran/captures moteur → moteur iteration seul (graphe/build/tests sans exemples) →
iteration avec exemples/tests/édition/shaders/gameplay → tidy ciblé Linux →
release/shipping (dont parcours complet du jeu) → sanitizers
Linux → spike des projets externes → façade et presets IDE → cour copiée hors dépôt.
Les deux preuves de projet construisent iteration et shipping, puis exécutent
leurs tests CPU, avec des chemins de projet et utilisateur accentués ; elles
conservent leurs propres temps et compteurs de cache. La façade vérifie aussi
qu'un build IDE sans modification ne recompile aucun objet.
Captures D3D12/Vulkan **requises** sous Windows interactif, Vulkan sous
Xvfb Linux : aucun pixel n'est lu sur le bureau. Un échec interrompt la suite.
Garder le même `--run-id` pour reprendre un configure/build/test. Aucun accès
GitHub n'est requis hors acquisition des dépendances publiques au premier passage.

`engine-only` configure `SOMNIUM_BUILD_EXAMPLES=OFF`, construit le moteur et ses
fixtures autonomes, contrôle les sources du graphe CMake puis exécute tous ses
tests. Le pipeline réactive ensuite les exemples dans le même build pour réutiliser
les objets du moteur, sans remplacer aucune preuve du vrai jeu. Les mesures de
compilation sont séparées (`engine-only.json`, puis `iteration.json`).

`project-copy` construit la cour hors dépôt par la commande publique, avec projet
et répertoire utilisateur accentués. Ses tests CPU indépendants utilisent le même
nombre de workers que `--jobs` ; les scénarios écrivent dans leur propre dossier
de rapports. Ce parallélisme ne s'applique pas aux preuves audio, GPU ou fenêtrées
du pipeline, qui gardent leur ordonnancement et leurs contrôles de durée.

Les suites CTest du moteur ont deux lots : les contrats de build des polices
et des shaders (labels `fonts`/`shaders`) s'exécutent ensemble avec deux workers
au plus, dans leurs arbres temporaires distincts ; tous les autres tests restent
séquentiels. Les logs `test-<preset>-tools.log` et `test-<preset>.log` constituent
ensemble la suite complète, sans test exclu ni exécuté deux fois. Les sanitizers
gardent leur propre passe CPU puis fenêtrée. `--jobs 1` rend aussi le lot d'outils
séquentiel ; les mesures audio et d'instantanés ne se chevauchent jamais avec lui.

Les preuves d’édition et de rechargement utilisent le build iteration du même run :

```powershell
& tools/ci/windows.ps1 iteration-proof --backend direct3d12 --run-id manuel
& tools/ci/windows.ps1 shader-reload-proof --backend vulkan --run-id manuel
& tools/ci/windows.ps1 gameplay-proof --backend direct3d12 --run-id manuel
& tools/ci/windows.ps1 checkpoint-validation --jobs 4 --window-mode interactive
```

Sous Linux, remplacer le lanceur par `bash tools/ci/linux.sh` et le backend par
`vulkan`. Le preset iteration construit un moteur partagé unique et les variantes
du vrai jeu ; la preuve CPU du module remplace le spike dans le pipeline requis.
Le spike et sa commande ont été retirés à la clôture de phase 4. Shipping est contrôlé au configure,
puis par inspection des imports et d’une installation temporaire neuve dans le build.
`shipping-install-files.json` conserve l’inventaire ; aucune bibliothèque ni en-tête
Tracy, aucun SDK de dépendance n’est installé implicitement avec le sandbox.

Le workflow manuel `CI self-hosted`, avec `iteration_profiling=true`, lance les
deux jobs exigés aux points de contrôle **et aux fins de phase**. L'entrée conserve
son nom pour les commandes existantes ; elle appelle `checkpoint-validation`.
Ils compilent/testent **profiling statique et iteration-profiling**, mesurent
capture **et restauration** des instantanés et
connectent un collecteur Tracy au test du module. L’export CSV doit contenir les
zones de gameplay avant et après échange. Les outils headless Tracy 0.14.1 sont
installés dans `cache/tracy-tools/<hash>` ; leur build temporaire sous le run est
jetable. Le hash couvre dépendances, recette et versions d’outils. Ni outils ni
collecteur ne sont liés au jeu. Trace, CSV, rapport et journaux vivent sous
`runs/<id>/gameplay-tracy/` ; pas d’upload d’artefacts GitHub.
Le job Linux ajoute clang-tidy **complet** sur la base de compilation
iteration-profiling, toutes unités et variantes du moteur/jeu/outils comprises.
L'opération `iteration-profiling` seule reste disponible localement, mais ne
remplace pas ce contrôle complet de jalon.

### Analyse clang-tidy par dépendances

À chaque push, `pipeline` compare les fichiers à `origin/main` et sélectionne
les sources modifiées ainsi que les unités qui incluent un en-tête modifié,
transitivement. Les depfiles du build iteration sont lus dans leur base Ninja
(`ninja -t deps`), après compilation ; aucune déduction par recherche de `#include`.
Les variantes d'une même source contribuent toutes à la sélection et restent
présentes dans la base fournie à clang-tidy. Le checkout requis récupère l'historique
complet ; sur main, si origin/main désigne HEAD, la comparaison vise son premier
parent, afin de contrôler aussi la fusion de phase.

Un changement de `.clang-tidy`, de version épinglée/effective de l'outil, ou la
suppression d'un en-tête force l'analyse complète (l'ancien graphe d'includes
n'est plus disponible). Une référence Git absente, un objet absent ou des
dépendances manquantes/périmées font échouer le contrôle. Un changement purement
documentaire peut sélectionner zéro unité, explicitement consigné dans
`tidy-changed-selection.json` : base Git, version, causes et liste des unités,
statut `validated` uniquement après analyse. Le contrôle complet manuel écrit
`tidy-full-selection.json`. Les tests couvrent chemins avec espaces, includes
transitifs, variantes, MSVC/Clang et cache miss/hit réels.

```sh
bash tools/ci/linux.sh tidy --run-id manuel --tidy-scope changed --tidy-base origin/main
bash tools/ci/linux.sh tidy --run-id manuel --tidy-scope full
bash tools/ci/linux.sh checkpoint-validation --run-id jalon --jobs 4
```

Les deux premières commandes supposent iteration déjà construit dans ce run.
L'équivalent Windows emploie `tools/ci/windows.ps1` et les mêmes arguments.

Le [spike de projets](PROJECT_SPIKE.md) compare sources et installation CMake,
avec les mêmes scripts en local et en CI :

```sh
bash tools/ci/linux.sh project-spike --run-id projet-neuf --jobs 4
bash tools/ci/linux.sh project-spike --run-id projet-sans-cache --jobs 4 --spike-no-compiler-cache
```

Chaque invocation requiert un identifiant neuf : les quatre builds et le SDK
déplacé sont créés hors du checkout, sous `runs/<id>/build/project-spike`.
L'option de mesure retire explicitement les launchers CMake, sans vider le cache
du runner. Résultats, imports, empreintes et journaux restent dans
`runs/<id>/project-spike`, hors des builds jetables. Cette preuve CPU ne remplace
aucune preuve GPU ou export ; elle est retirée à la fin de la phase 7.

Chaque opération écrit ses durées dans `run.json` et `SUMMARY.md`. Objectif à
cache chaud : chaque job requis sous **50 minutes** ; les plafonds d’arrêt
restent 120 minutes Windows, 150 Linux et 90 pour les jobs manuels de profilage.
Les mesures finales distinguent durée d’exécution et attente dans la file du
runner unique. Les captures du rechargement utilisent toujours la relecture
du moteur et ne touchent ni souris ni clavier système.

Au point de contrôle des lots 1 et 2 de phase 7, les jobs requis complets
passent en **49 min 05 s Windows** et **48 min 07 s Linux**, avec les preuves
de façade et de cour copiée hors dépôt. Les [mesures par preset et les trois
étapes les plus longues](validation/phase-7/migration/METRICS.md) distinguent
les compteurs cachables, les PCH MSVC et les builds Unicode sans sccache.

Mesures de clôture de phase 6, 1 décembre 2026, commit `993dd43`, caches
persistants déjà alimentés et répertoires de build neufs :

| Job | Durée GitHub hors attente |
| --- | --- |
| Windows requis | **34 min 34 s** |
| Linux requis | **43 min 48 s** |
| Windows manuel : deux presets de profilage | 13 min 08 s |
| Linux manuel : deux presets et tidy complet | 24 min 49 s |

Les deux jobs requis respectent l’objectif. Tidy ciblé : 114/134 sources depuis
main ; tidy complet : 134/134. Les configurations et charges concurrentes
diffèrent, donc leurs durées ne suffisent pas à isoler le gain du filtrage.
[Résultats, trois étapes les plus longues et rapports](validation/phase-6/closure/README.md).

Racines par défaut : `C:\SomniumCI` et `$HOME/somnium-ci` sous Linux ; override
`--root`/`SOMNIUM_CI_ROOT`. `tools/` contient les installations ; `cache/cpm/<hash>`,
`cache/shaders/<hash>` et `cache/sccache/<hash>` sont persistants. Le hash CPM porte
sur son bootstrap épinglé, l'OS et l'architecture ; CPM 0.43.2 distingue ensuite
chaque source par le dépôt, la révision et les paramètres de téléchargement.
Modifier une option ou une cible dans `Dependencies.cmake` ne déplace donc plus
toutes les sources et n'invalide plus leurs chemins dans le cache MSVC.
Les options de compilation restent dans les clés de sccache. Le hash shader
inclut le lock, son bootstrap et les versions hôtes. Le CLI installé est revalidé
à chaque run et n'est jamais transmis entre jobs. sccache est limité à 20 GiB
par espace de cache (OS/outils, et checkout sous Windows).
Les ports des serveurs sccache diffèrent entre Windows et WSL.
Sous Linux, les PCH sont désactivés par `CMAKE_DISABLE_PRECOMPILE_HEADERS=ON`
et sccache utilise `SCCACHE_DIRECT=false` : le mode direct hachait les chemins
éphémères des en-têtes SDL générés. Le prétraitement complet permet la réutilisation
du contenu tout en produisant les dépendances Ninja du build courant.
Sous MSVC, les sorties `/showIncludes` cachées peuvent conserver un ancien chemin
d'en-tête généré. Le lanceur `msvc_cache.py` isole ces unités par chemin de build
dans leur clé de cache ; les unités sans include généré restent partagées entre
runs. Les fichiers de réponse sont isolés par prudence. Windows conserve donc
les PCH de SDL, déjà non cachables (`/Yc`, `/Fp`), sans leur imposer le coût d'un
prétraitement ordinaire inutile. Aucun diagnostic du moteur n'est affaibli.
Le serveur a `SCCACHE_IDLE_TIMEOUT=0` pendant le job : les longues preuves GPU
ne doivent pas effacer les compteurs entre deux compilations.

Chaque build écrit `compilation/<preset>.json` avec les compteurs bruts avant/après,
les hits/misses, les requêtes non cachables et leurs causes, le parallélisme et la
durée. Deux taux sont distingués : hits parmi les requêtes cachables et hits sur
toutes les requêtes. Un build sans compilation n'est pas annoncé à 100 % ; une
régression de compteur échoue au lieu d'inventer une mesure après redémarrage.
`tools/ci/benchmark_compilation.py --build <build-debug> --output <répertoire>`
recompile huit unités réelles sans cache, avec 2/3/4 processus puis l'ordre
inverse. Il redirige objets et PDB dans son propre répertoire ; les objets du
build fourni restent intacts. Le contrôle d'espace libre précède la mesure.
Les résultats distinguent cette mesure du coût des tests, de tidy et des captures.
Sur les deux OS actifs simultanément, les deux passes à 4 processus donnent
12,563/12,422 s Windows et 16,038/14,212 s Linux, contre 19,218/18,516 s et
22,171/18,944 s à 2. La CI retient **4** par runner sur ce Ryzen 5800H
(8 cœurs, 16 threads ; WSL voit 16 CPU et 6,7 Gio de RAM). Ce microbenchmark
ne prédit pas la durée de tidy ou d'un job complet ; celles-ci restent mesurées.

`tools/ci/measure_compilation.py --source <checkout> --root <racine-CI>
--run-id <nouvel-id> --pch off --jobs 4` mesure la politique Linux corrigée par
preset sans les tests GPU ; Windows emploie `--pch on --jobs 4`. Le relevé avant
correction est archivé dans `docs/validation/phase-7/ci-budget/before` ; son pilote
est celui du commit `72ed62c`, avec `--pch on --jobs 2` sur les deux OS.
`--presets debug iteration release shipping asan-ubsan` inclut les sanitizers
sous Linux. Le shell doit avoir les outils épinglés et l'environnement du
compilateur, comme les wrappers CI ; le checkout reste inchangé. Utiliser un
nouvel identifiant à chaque mesure, jamais celui d'une preuve à conserver.

Le contrôle de cache vérifie aussi un second répertoire de build : hit conservé
pour une unité ordinaire, dépendances générées appartenant au nouveau build,
et recompilation effective après modification de cet en-tête. Une unité générée
doit être un hit sous Linux, un miss isolé sous Windows.

Le serveur est relancé sous verrou avant un build pour prendre le répertoire
du hash courant. Un probe compile un en-tête modifié deux fois pour vérifier
que Ninja recompile effectivement à travers sccache, y compris après retour au cache.
Le hash sccache Windows inclut le chemin résolu du checkout et VSLANG=1033 :
les sorties `/showIncludes` cachées contiennent des chemins absolus, qui ne
doivent pas être réutilisés par un autre arbre de travail. Après chaque build,
le contrôle Ninja refuse un en-tête Somnium extérieur au checkout courant,
même si le nombre de dépendances est non nul. Les sorties françaises de l'ancien
cache ne sont pas réutilisées. Après chaque build Windows, la CI refuse tout
objet du projet dont Ninja n'a enregistré aucune dépendance d'en-tête.

`runs/<run-id>/build/<preset>/bin` contient les outils et fixtures du moteur ;
`projects/courtyard/bin` sous ce même build contient l'hôte/lecteur de la cour,
son module et ses produits. `somnium-project.json` expose ces chemins aux scripts.
Les captures,
rapports GPU, logs et `SUMMARY.md` sont voisins. Le journal GitHub et le résumé du
job donnent leurs chemins ; aucune sauvegarde GitHub des artefacts ou caches.
Prévoir au moins 100 GiB disponibles pour les deux OS. La rétention supprime les
runs de plus de **14 jours**, identifiés par leur marqueur et bornés à la racine
des runs ; elle ne suit aucun lien/jonction et ne supprime jamais les caches.
Les pièces de phase retenues sont copiées explicitement dans `docs/validation/`
(PNG sous LFS) avant expiration.

### Builds jetables et espace libre

Autorisation permanente du propriétaire : les répertoires de build sous la racine
CI sont jetables et peuvent être purgés sans demande. Le nettoyage automatique
vise les arbres gérés `runs/<id>/build` et `runs/<id>/hot-reload-spike` portant le
marqueur `somnium-ci`. Il conserve au plus **24 Gio de builds inactifs** et supprime
ceux dont la dernière opération date de plus de **deux jours**, les plus anciens
en premier. Le run courant et tout run verrouillé restent exclus ; leur taille
peut donc s’ajouter au quota. Les annulations libèrent les verrous OS, ce qui rend
leurs builds récupérables au passage suivant. Une racine ou un build redirigé
par lien/jonction n’est jamais suivi. Le contrôle compare les chemins physiques,
y compris les alias de répertoires temporaires.

Le nettoyage garde **14 jours** les preuves/journaux voisins des builds. Avant
suppression, il archive aussi les rapports internes (CTest, clang-tidy, benchmark,
JSON, images et logs) sous `runs/<id>/logs/retired-builds/<build>-<horodatage>/`.
Un échec d’archivage interdit la purge. Les binaires sont reconstruisibles ; garder
une preuve durable dans `docs/validation/`. Aucun arbre de travail, checkout,
cache CPM/shaders/sccache, installation ni chemin hors racine CI n’est purgé.
L’arbre de travail, les preuves/journaux encore dans leur rétention et tout chemin
hors racine CI nécessitent toujours l’accord du propriétaire.

Doctor vérifie **12 Gio libres** ; chaque opération configure/build, sonde de
cache ou construction de chaîne refait ce contrôle avant de compiler.
Un manque de place déclenche une purge supplémentaire des plus anciens builds
inactifs, même récents, puis refuse la compilation si le seuil reste impossible.
Le diagnostic nomme le répertoire et la commande à exécuter :

```powershell
./tools/ci/windows.ps1 cleanup --root C:/SomniumCI
./tools/ci/windows.ps1 doctor --root C:/SomniumCI
```

```sh
bash tools/ci/linux.sh cleanup --root /home/foxti/somnium-ci
bash tools/ci/linux.sh doctor --root /home/foxti/somnium-ci
```

Le quota, l’âge et le seuil sont centralisés dans `tools/ci/storage.py`, sans
modifier les clefs des caches d’outils. Ce seuil est une marge de départ, pas une
réservation de disque ; l’espace Windows doit aussi absorber la croissance du
disque virtuel WSL. Prévoir toujours 100 Gio pour les deux OS et leurs caches.

Sur le poste Windows actuel, `C:/SomniumCI/runs` porte depuis le 2 décembre 2026
l’attribut de compression NTFS (`compact /C C:\SomniumCI\runs`). Les nouveaux
runs l’héritent ; les fichiers restent accessibles avec les mêmes octets et les
mêmes empreintes, sans extraction préalable. Cette mesure conserve les preuves
et ne change ni leur rétention ni le seuil de 12 Gio. Le quota de builds continue
à compter leur taille logique, donc la compression n’augmente pas la quantité de
builds conservée. Elle ne s’applique ni au dépôt de travail ni aux caches.
Lors de cette mise en place, 2 773 captures brutes `.rgba` de runs terminés ont
aussi été compressées, avec égalité de leur SHA avant/après ; aucune preuve n’a
été supprimée. Les runs actifs étaient exclus de cette opération ponctuelle.
Effectuer une telle compression initiale hors exécution des jobs : même sur
d’autres répertoires, sa charge disque peut perturber les mesures d’underrun
pendant un échange de module. La compression héritée des nouveaux fichiers
fait, elle, partie du coût normal de la passe mesurée.

## Sécurité et couverture

Configurer Settings → Actions → General → approbation des workflows de fork pour
**tous les contributeurs externes**, permissions du token en lecture seule.
Le réglage a été aligné sur `all_external_contributors` le 25 novembre, puis relu
par l'API. Cette approbation préalable ne remplace pas le refus des PR de forks
dans les jobs. Appliquer l'obligation de compte dédié ci-dessous avant toute
ouverture aux contributions externes ; la visibilité temporaire du dépôt ne
change pas le mode d'exploitation convenu avec le propriétaire.
Le token par défaut est vérifié en lecture, sans approbation de PR par Actions.
Chaque workflow garde aussi l'égalité du dépôt source d'une PR avec le dépôt
cible ; aucun `pull_request_target`. Checkout ne conserve pas son credential.
Aucun secret n'est injecté dans les jobs. Les credentials d'enregistrement du runner
restent locaux ; aucun PAT de développement n'est ajouté aux workflows. Restreindre
les ACL des caches et du runner à Foxti, SYSTEM et administrateurs ; sous Linux,
limiter l'accès aux credentials à foxti. Le provisionnement ne change pas les réglages GitHub.

Le risque résiduel est accepté sur cette machine personnelle : **tout code poussé
s'exécute avec les droits utilisateur de Foxti/foxti**, y compris l'accès aux fichiers
personnels et, depuis WSL, aux **disques Windows montés sous /mnt**. Le refus des
forks, l'absence de secrets CI et le token en lecture ne cloisonnent pas les données
déjà accessibles à ces comptes. Les caches persistants partagent ce niveau de confiance.

Un **compte dédié devient obligatoire avant** l'un des événements suivants :

- second contributeur disposant d'un droit d'écriture ;
- ajout de secrets à la CI ;
- dépôt public acceptant des PR.

Ce changement impose aussi de revoir les ACL, les montages Windows dans WSL et
l'approbation des contributeurs externes. Aucun de ces déclencheurs n'est supposé
couvert par le simple passage à un jeton non élevé.

Windows exige Radeon RX 6600M pour D3D12 et Vulkan, avec couches actives ; **WARP
n'est plus couvert**. Linux impose lavapipe. Les captures Windows sont produites
par le moteur à l'extent de la swapchain, avec rejeu neutre de platform. Elles
font partie du pipeline requis, utilisent le build debug du même run et ne
dépendent ni du focus ni des fenêtres superposées ; voir le [guide](DEMARRER_RUNNERS.md).
Aucun assouplissement de politique
de contrôle d'application. Un blocage doit être rapporté avec le message exact.
macOS est manuel, ses deux jobs indépendants utilisent des disques éphémères.
Les petits PNG de scène et les frames composées produites, même si la comparaison échoue, sont
aussi conservés dans le journal avec empreinte SHA-256 et données encodées, puis
archivés explicitement dans le dépôt sous LFS. Un arrêt avant production des images
ne fournit qu'un journal d'échec. Aucun service d’artefacts GitHub. Les anciens résultats Metal
restent historiques et ne prouvent pas un nouveau commit.

Sources : [runner GitHub](https://docs.github.com/en/actions/how-tos/manage-runners/self-hosted-runners/configure-the-application),
[approbations des forks](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/enabling-features-for-your-repository/managing-github-actions-settings-for-a-repository),
[installation Vulkan](https://vulkan.lunarg.com/doc/view/latest/windows/getting_started.html),
[bootstrapper VS fixe](https://learn.microsoft.com/en-us/visualstudio/releases/2026/release-history).

### Rejeu de présentation (phase 3)

Le rejeu neutre remplace toute injection système. `--capture-output` demande au
moteur une cible intermédiaire de même format et taille que la swapchain : scène,
UI, copie GPU vers swapchain, soumission, relecture par transfer buffer/fence.
Le script commun `tools/presentation/capture.py` produit les PNG et vérifie les
pas, marqueurs gameplay, témoins UI et différences entre poses. Aucun accès aux
pixels du bureau, aux titres de fenêtres ou au focus. Les captures redeviennent
requises sous Windows ; des fenêtres apparaissent toujours, mais les recouvrements
et décorations ne contaminent plus les preuves. La session doit rester ouverte
avec une swapchain utilisable. Metal emploie le même chemin dans son workflow
manuel non bloquant. Voir [INPUT.md](INPUT.md).

### Audio (phase 5)

Le preset ASan/UBSan garde les assertions et symboles Debug, avec `-O1`,
`-fno-omit-frame-pointer` et `-fno-optimize-sibling-calls`, conformément aux
[recommandations Clang](https://clang.llvm.org/docs/AddressSanitizer.html#usage).
L'instrumentation mémoire/UB et tous les tests restent actifs. Cela évite de
faire dépendre la preuve audio temps réel du surcoût des helpers non optimisés
de `-O0` ; aucun seuil, préremplissage ni contrôle d'underrun n'est augmenté.

Le pipeline requis utilise `SDL_AUDIO_DRIVER=dummy`, y compris pour les fenêtres
et captures ; il ne joue aucun son sur le périphérique de la session Windows.
CTest couvre le mixage, les voix, les décisions CPU du jeu et la continuité au
postmix pendant les transactions. Les preuves GPU et les captures restent requises.

Après bootstrap, `tools/ci/windows.ps1 audio-latency --preset debug` ou
`bash tools/ci/linux.sh audio-latency --preset debug` construit le programme
intégré et mesure le périphérique réel. C'est une commande locale explicite :
elle refuse GitHub Actions et retire les sélections de pilote factice de son
environnement enfant. Rapports, empreintes et journaux restent dans le run local ;
la mesure envoi → postmix SDL ne remplace pas la [fiche d'écoute](AUDIO_LISTENING.md).

La preuve Tracy utilise des ports dédiés : Windows **43270**, Linux **43271**,
macOS **43272**. Le collecteur reçoit `-p` et son hôte seul reçoit `TRACY_PORT` ;
les clients de profilage ordinaires conservent leur configuration. Cette séparation
évite qu'un collecteur Windows joigne un test WSL exposé sur localhost pendant
un job parallèle. Un port occupé échoue avant lancement ; `tracy_proof.py --port`
permet un choix local explicite. Le contrôle de connexion et des deux générations
reste obligatoire, sans répétition silencieuse.
