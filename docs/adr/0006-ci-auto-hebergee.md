<!-- Infrastructure et compromis de sécurité du poste personnel ; exploitation dans CI_RUNNER.md. -->
# ADR-0006 — CI auto-hébergée

Date : 5 novembre 2026, amendé le 2 décembre 2026. Statut : **accepté**.

## Contexte

Le poste personnel héberge Windows x64/Radeon RX 6600M et Ubuntu 24.04/WSL2.
Le propriétaire est le seul contributeur ayant le droit de pousser. Utiliser ses
comptes existants simplifie l'exploitation de cette machine personnelle.

## Décision

Windows fonctionne sous **Foxti**, tâche planifiée **non élevée en session
interactive** ; Linux utilise un service systemd **User=foxti**, jamais root.
Aucun compte dédié à ce stade. Tout code poussé s'exécute avec les droits du
propriétaire et peut accéder à ses fichiers ; **WSL peut aussi accéder aux disques
Windows montés sous /mnt**. WSL ne constitue donc pas une isolation du poste.

Garde-fous conservés : exécution non élevée, PR de forks refusées, jamais
pull_request_target, token contents: read, credentials checkout non persistés,
aucun secret injecté dans la CI. Ces règles ne protègent pas les données déjà
accessibles au compte personnel. Un **compte dédié devient obligatoire avant**
l'arrivée d'un second contributeur avec droit d'écriture, l'ajout de secrets à
la CI, ou l'ouverture d'un dépôt public acceptant des PR. Il faudra alors revoir
aussi les ACL et l'accès aux disques Windows depuis WSL.

Windows/D3D12/Vulkan matériel et Linux/lavapipe sont requis : debug, release,
shipping et iteration ; format, architecture, fenêtre, D5/cube/scène/skinning/UI,
édition/rechargements ; ASan/UBSan Linux. Tidy 18 analyse à chaque push les unités
touchées depuis main, via les depfiles conservés par Ninja, variantes comprises.
Configuration tidy, version de l'outil ou suppression d'en-tête imposent l'analyse
complète ; dépendances manquantes/périmées = échec. Profiling statique,
iteration-profiling avec Tracy connecté au module réel et tidy complet Linux sont
**manuels, exigés aux points de contrôle et fins de phase**. Objectif requis :
chaque job sous **50 minutes à cache chaud**, sans déplacement d'autre preuve.
Les captures utilisent un rejeu neutre dans platform et une relecture GPU de la
frame composée scène + UI, copiée vers la swapchain. Sans injection système ni
lecture du bureau, elles redeviennent **requises** sous Windows interactif et
Linux/Xvfb : focus, recouvrement et décorations ne déterminent plus les pixels.
macOS reste best effort, manuel : build macos-latest, build/Metal macos-15, cible
13.3. **WARP n'est plus prouvé** ; les anciens résultats restent historiques.

Scripts locaux/CI communs, un runner par OS, vérifications courtes avant longues,
timeouts et annulation des runs dépassés par branche. Versions/SHA épinglés ;
caches CPM/shaders/sccache/outils Tracy par hash, preuves par run, rétention 14 jours,
résumé dans le journal et GITHUB_STEP_SUMMARY. Aucun cache/artefact GitHub ni
transfert de chaîne entre jobs. WSL construit sur ext4 ; le test shader utilise
CMake/Ninja natifs et garde son timeout de 120 s.
Le cache source CPM est indexé par bootstrap/OS/architecture ; CPM indexe chaque
révision en interne. Une option CMake ne déplace plus toutes les dépendances.
Linux : PCH désactivés et prétraitement sccache complet pour réutiliser SDL entre
runs. Windows : PCH conservés, unités avec includes générés isolées par build dans
la clé de cache pour ne pas réutiliser d'anciens chemins `/showIncludes` ; autres
unités partagées. Test d'invalidation après déplacement. Compteurs par preset,
serveur actif entre preuves longues ; tidy et compilation chronométrés séparément.
Quatre compilateurs par runner sont retenus après comparaison à deux/trois/quatre
sur huit unités réelles, avec les deux OS actifs simultanément.

**Stockage** : autorisation permanente de purger les builds jetables sous la
racine CI, sans demande. Nettoyage des `runs/*/{build,hot-reload-spike}` inactifs :
quota commun 24 Gio, ancienneté deux jours, plus anciens d’abord ; run courant
et verrous actifs exclus. Rapports internes archivés avant suppression ; preuves
et journaux gardent leurs 14 jours. Doctor et chaque opération de compilation
exigent 12 Gio libres ; sous ce seuil, purge puis erreur nommant le répertoire
et la commande cleanup. Arbre de travail, preuves dans leur rétention et chemins
hors racine CI restent soumis à accord ; caches/installations ne sont pas purgés.

## Alternatives

Compte dédié immédiat : meilleure séparation des fichiers, mais gestion de comptes
supplémentaire sur un poste utilisé seul. Runner Windows en service : pas de preuve
de présentation. CI hébergée requise : coûts et indisponibilité précédemment subis.

## Conséquences

La disponibilité dépend du poste, de la session Windows et de WSL. Les captures
nécessitent encore une swapchain utilisable ; aucun input global n'est injecté.
Le risque d'accès aux données personnelles est accepté dans le périmètre ci-dessus.
Installation : [CI_RUNNER.md](../CI_RUNNER.md) ; démarrage : [guide](../DEMARRER_RUNNERS.md).
Les contrats scène/input sont dans ADR-0007/0008.

Preuves : WARP hors couverture ; macOS/Metal de phase 4 non validé, manuel non bloquant.
