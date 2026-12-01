<!-- Protocole du spike de consommation externe, avant implémentation de la frontière.
     Les résultats doivent distinguer un build neuf d'un cache de compilation froid. -->
# Spike — consommer Somnium hors de son dépôt

Statut : comparaison locale validée ; la CI requise exécute aussi les quatre cas
sur Windows et Linux avant remise du point de contrôle. Le code expérimental reste
exclusivement sous `tools/project_spike/` et sera retiré à la clôture de phase 7.
Il ne constitue ni le modèle définitif ni l'implémentation du manifeste proposé.

## Question et périmètre

Le même projet C++ minimal doit pouvoir employer les sources épinglées du moteur
ou un paquet CMake installé, en iteration et shipping, sans modifier le moteur.
Le projet déclare son gameplay et son composant sérialisé à travers une même
fonction publique. Le choix du fournisseur appartient à la configuration de
l'outil, pas au CMake du projet.

La preuve ciblée est CPU : cycle Gameplay, World, codec de composant du projet,
pas fixes, sérialisation et restauration. Iteration charge réellement une
bibliothèque de jeu à travers le chargeur et le contrôle ABI existants ; shipping
lie le même jeu statiquement. L'ouverture de l'éditeur et l'export graphique du
second projet appartiennent aux lots autorisés après ce point de contrôle.

## Protocole

1. Relever le SHA complet du moteur, vérifier sa correspondance avec le verrou et
   inventorier les empreintes des fichiers suivis ; le projet est copié dans un
   répertoire hors du dépôt, avec espaces dans le chemin.
2. Construire via `find_package(Somnium CONFIG REQUIRED)` et la façade de projet
   du spike. Le fournisseur sources configure le moteur épinglé sans ses tests,
   construit le consommateur et l'exécute depuis un cwd extérieur.
3. Installer les bibliothèques et en-têtes dans un préfixe autonome avec un vrai
   paquet CMake ; déplacer ce préfixe avant de configurer le même consommateur.
   Aucune référence aux objets/en-têtes du checkout ou du build fournisseur dans
   la compilation ou les liens du consommateur installé.
4. Répéter pour iteration et shipping. Contrôler les entrées de lien du module
   iteration : image moteur partagée importée, aucun objet ni archive logique
   du moteur incorporés au module. Publier les dépendances dynamiques réelles.
5. Comparer les résultats déterministes des quatre exécutions, les empreintes
   du projet et celles du moteur avant/après ; une différence fait échouer le
   spike. Le projet ne copie aucune implémentation moteur.

## Mesures et limites

Premier build, launchers désactivés, quatre compilateurs par OS, moteur
`4c78aeee8b6f80ff3ad5fc084e338a96b94df4c1`. Les deux runners de la même machine
fonctionnent simultanément ; dépendances CPM et outils déjà présents. Temps en
secondes, aucune modification de sources moteur entre les fournisseurs :

| OS / preset | Configure sources | Build sources | SDK complément + installation | Configure installé | Build installé |
| --- | ---: | ---: | ---: | ---: | ---: |
| Windows shipping | 17,313 | 74,875 | 0,672 + 2,375 | 3,890 | 6,828 |
| Windows iteration | 17,875 | 76,344 | 0,609 + 2,125 | 3,110 | 6,187 |
| Linux shipping | 36,957 | 112,887 | 0,091 + 0,738 | 0,989 | 5,884 |
| Linux iteration | 28,279 | 79,951 | 0,103 + 0,633 | 0,693 | 4,973 |

Les quatre exécutions par OS réussissent (0,002 à 0,235 s). Tidy 18 des sources
du spike ajoute 26,947 s puis 30,062 s sous Linux. La préparation du SDK réemploie
les bibliothèques du build sources : son coût total comprend **aussi** ce build.
Le consommateur installé ne recompile que son module et son hôte CPU.
Les rapports détaillés conservent chaque étape et les imports réels.

Pour chaque OS et preset, séparer configuration, premier build dans un répertoire
neuf, préparation/installation du SDK, build du consommateur installé et exécution.
La préparation du SDK n'est pas gratuite : son coût de compilation est celui du
fournisseur sources et doit figurer dans la comparaison. Consigner l'état du
cache ; un build neuf avec sccache alimenté n'est pas présenté comme un build
depuis une machine vierge. Les versions d'outils sont celles des runners épinglés.

Le paquet du spike est limité au compilateur, CRT, architecture, options et preset
mesurés. Les difficultés de découplage du CMake actuel, des données de la cour et
des exports doivent alimenter l'ADR-0017 et le plan de déplacement ; aucune
adaptation ne doit être cachée dans `engine/`, `game/` ou `sandbox/`.

Les journaux, temps, résultats et empreintes sont conservés sous
[validation/phase-7/project-spike](validation/phase-7/project-spike/) ; les builds
restent jetables sous la racine CI. Le bilan annonce séparément le résultat des
jobs requis, leurs durées et ceux du profilage/tidy complet manuel.

## Difficultés constatées

- Le CMake actuel configure encore la cour, ses shaders et la police du sandbox,
  même pour un consommateur CPU. Le spike désactive ses tests et ne construit
  que les dépendances du consommateur ; le lot 1 doit rendre la configuration
  moteur autonome et déplacer les ressources génériques hors des assets de cour.
- Un export brut de toutes les cibles échoue : les collecteurs SDL contiennent des
  listes privées de sources, pas des bibliothèques liées. Le spike les exclut,
  puis utilise `install(TARGETS)`/`install(EXPORT)`, avec noms de cibles uniques.
- Les en-têtes générés et ceux des sources ne sont pas interchangeables. Chaque
  cible reçoit son répertoire installé, en conservant l'ordre de recherche
  d'origine (notamment la révision SDL) ; deux tests CPU couvrent précédence,
  réinstallation et erreur de racine absente. La visualisation natvis exposée par
  nlohmann/json sur MSVC fait également partie de son interface installée.
- Le SDK est déplacé avant consommation. Les commandes de lien et les dépendances
  réellement enregistrées par Ninja ne doivent plus référencer moteur, build
  fournisseur, ancien préfixe, spike ou cache CPM. Cela teste une installation,
  pas un export du build qui fonctionne seulement tant que ses sources existent.
- MSVC iteration exige le format de debug `Embedded`, déjà utilisé par la CI,
  pour éviter les conflits de PDB observés avec les compilations parallèles.
  Le cache Windows garde la protection des chemins d'en-têtes générés ; celui
  du consommateur installé est isolé par build pour la même raison.
- La mesure sans cache retire les launchers CMake explicitement. Une première
  tentative utilisant `SCCACHE_DISABLE` ne désactivait pas le cache ; elle a été
  écartée des mesures sans cache. CPM et la chaîne shader restent préinstallés :
  les temps ne représentent pas l'installation d'une machine vierge.

## Dépendances et portée

Les imports réels sont joints pour l'hôte et le module iteration. Sous Windows,
le consommateur CPU shipping `/MT` n'importe que `KERNEL32.dll` ; iteration dépend
du moteur partagé et du CRT de développement. Sous Linux, shipping conserve les
bibliothèques système C/C++ ; iteration ajoute le moteur partagé. Ces observations
ne constituent **pas** la liste blanche du lecteur graphique final : le lien
statique élimine les fonctions GPU/fenêtre inutilisées par cet hôte CPU.

Le module iteration importe réellement l'image moteur, sans code objet moteur
incorporé ; le contrôle de graphe existant le vérifie. Il est chargé par le vrai
`ReloadableGame`, avec contrôle de version/empreinte. La preuve valide 60 pas,
le codec propre au projet, la restauration exacte, l'interface immédiate, le
contrat de reprise et l'arrêt. Elle ne prétend pas démontrer une session d'éditeur,
un échange de génération, un paquet graphique ou une API finale déjà restreinte.

## Conclusion proposée

Les deux fournisseurs donnent le même résultat et le même CMake de projet.
Retenir les **sources épinglées** pour cette phase : premier build amorti par le
cache, sans distribuer un SDK par couple compilateur/CRT/configuration. Le SDK
installé accélère fortement les builds du consommateur une fois préparé, mais
sa préparation et sa validation restent à payer. L'interface proposée dans
l'[ADR-0017](adr/0017-projets-manifeste-interface.md) conserve ce choix réversible.

Reproduction via les scripts de [CI_RUNNER](CI_RUNNER.md) : `project-spike`
avec un run neuf ; `--spike-no-compiler-cache` pour la mesure sans launchers.
Les quatre cas échouent explicitement à la première erreur. Le job ne saute
jamais un fournisseur ou un preset ; il conserve chaque journal localement.
