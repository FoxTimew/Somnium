<!-- Proposition des outils et du paquet autonome ; aucune nouvelle fonctionnalité de jeu.
     La preuve d'export est distincte de la preuve de consommation du moteur. -->
# ADR-0018 — Outils du moteur et export de projet

Date : 1 décembre 2026, amendé le 2 décembre 2026. Statut : **accepté**.

## Contexte

Le développeur ouvre un projet, puis livre son jeu autonome. Le manifeste décrit
le projet ; les assets restent des sources validées, sans cuiseur.

## Décision

- **Outils** : CLI Python 3.12 `somnium` sous `tools/projects` : create/build/open/
  test/export ; modèle sous `templates/minimal`. Hôte C++ sous `tools/host`,
  lecteur générique sous `tools/player`. Un validateur Python partagé avec CMake
  transforme le manifeste en descripteur de lancement versionné ; l'hôte vérifie
  ce contrat, charge le module et configure Engine. Le guide de démarrage porte
  les commandes exécutées telles quelles par la preuve CI du second projet ;
  toute divergence échoue. Builds externes séparés par
  empreinte moteur/outils/preset, via la façade ADR-0017.
- **Données** : développement = produits de build puis assets du projet, et
  produits génériques du moteur par espace logique réservé ; collisions refusées.
  Export = une racine à côté du lecteur, assemblée par liste blanche. platform
  résout les chemins ; l'enregistrement atomique vise uniquement les sources du
  projet. World ne reçoit aucun état d'installation.
- **Export natif** : `windows-x64` et `linux-x64`, lecteur nommé par le manifeste,
  jeu statique, assets déclarés, atlas précalculés et licences, shaders compilés
  SPIR-V+DXIL Windows / SPIR-V Linux ; descripteur runtime figé, sans Python.
  Aucun HLSL, outil, fixture, UI de debug ou compilateur. Fichiers/SHA contrôlés ;
  symboles séparés par build. Contenu et métadonnées d'archive déterministes pour
  les mêmes sources/outils, vérifiés par deux builds indépendants ; aucun réseau.
- **Liaison** : shipping Windows `/MT`, SDL statique ; iteration reste `/MD[d]`
  avec SDL/moteur partagés. Tous les rejeux/captures shipping restent identiques
  après `/MT`, iteration inchangée. Linux shipping SDL statique, libstdc++/libgcc et
  glibc dynamiques fournies par le socle Ubuntu 24.04, sans copie depuis un SDK.
  Imports/DT_NEEDED contrôlés récursivement contre une liste système : aucun SDK
  ni redistribuable supplémentaire, pilotes graphiques requis. Pas de promesse
  de portabilité inter-distributions.
- **Diagnostic minimal** : version déclarée, SHA moteur, empreinte des sources/
  manifeste du projet et identifiant de build embarqués ; journal utilisateur
  via platform (deux fichiers de 1 Mio), système/backend/GPU/pilote sans chemins personnels.
  Démarrage/fatal = dialogue natif via service neutre, code non nul et journal ;
  repli stderr si le dialogue échoue. Aucune écriture dans l'installation.
- **Validation** : [plan complet](../PHASE_7_PLAN.md), second projet créé/édité/
  rechargé/exporté hors dépôt, paquet exécuté ailleurs en environnement dépouillé,
  installation non modifiable, empreintes moteur intactes ; preuves de cour conservées.
  Création/build/ouverture/enregistrement/export/journal sont testés avec chemins
  projet et utilisateur contenant espaces et accents sur Windows et Linux.

## Alternatives

Cuiseur maintenant : inutile à cette frontière. Export du sandbox : dépendances
et valeurs propres à la cour. CRT dynamique à installer : contredit l'autonomie.
SDL/glibc entièrement statiques sous Linux : confond autonomie et portabilité.

## Conséquences

Le développeur installe la chaîne épinglée ; le joueur reçoit le paquet et ses
prérequis système. Signature, installeur, macOS et services de lecteur restent reportés.

Preuves : hôte générique, paquet déterministe, dépendances autorisées, diagnostic natif et parcours externe complet restent à démontrer.
