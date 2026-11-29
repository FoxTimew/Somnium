<!-- Proposition de phase 5, fondée sur le spike isolé de palette SDL GPU.
     Les protocoles détaillés restent dans le plan de tests et le rapport du spike. -->
# ADR-0012 — Animation squelettale

Date : 29 novembre 2026. Statut : **proposé, en attente de validation**.

## Contexte

Le personnage exige repos, marche et fondu sans graphe d'animation. Le
[spike](../PHASE_5_SPIKES.md) vérifie le transport SDL GPU ; il ne prouve pas
encore l'import ni l'animation intégrés au moteur.

## Décision

- **Import** : cgltf 1.15, quatre influences `JOINTS_0`/`WEIGHTS_0`, indices
  convertis en uint16 et poids float normalisés une fois au chargement ; poids
  négatifs/non finis, somme nulle, indices hors skin : `Failed`. Skins/clips
  identifiés par indices glTF stables pour le fichier, références persistées par
  chemin logique + indice, jamais par handle. TRS `LINEAR`/`STEP` ;
  `CUBICSPLINE`, morphs, canaux hors squelette et influences supplémentaires
  refusés explicitement pour un modèle animé, sans animation partielle silencieuse.
- **Pose** : données immuables dans assets ; primitives pures dans scene :
  échantillonner, mélanger deux poses, calculer les mondes parent avant enfant.
  Les ancêtres intermédiaires du skin sont conservés dans sa topologie CPU,
  sans entités d'articulations. Valeurs de liaison pour les canaux absents,
  lerp translation/échelle et slerp quaternion sur l'arc court ; STEP conserve
  la clé précédente. Palette = monde joint dans le modèle × inverseBind ; draw
  applique le monde de l'entité. Le transform du nœud mesh skinné est ignoré
  conformément à [glTF §3.7.3](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins).
  Aucun changement de repère, mouvement racine ni événement moteur.
- **État** : composant AnimationPlayer par modèle, codecs vérifiés : clips
  source/destination, temps non rebouclés précédent/courant, vitesse ≥ 0,
  boucle et progression/durée du fondu. Le jeu décide des transitions ; scene
  avance les horloges au pas fixe. Extraction runtime : interpolation des temps
  non rebouclés, puis modulo/clamp et échantillonnage ; le fondu interpole aussi
  sa progression. Instantanés/restauration préservent le fondu et ses deux temps.
- **GPU** : vertex position/normale/UV0 + uint16×4 + float×4 (56 octets).
  Palette de **64 mat4 maximum, 4 096 octets/draw**, uniforme vertex b2/space1,
  après frame b0 et draw b1 ; rejet au chargement au-delà. SDL épinglé offre
  quatre slots/étage ; sa plage Vulkan par slot est de 4 Kio ; le spike couvre l'indice 63.
  Matrices column-major. Normale transformée par l'inverse transposée du 3×3
  skinné (cofacteurs) ; si |déterminant| ≤ 1e-8, repli sur la normale de liaison.
  Ce seuil rejoint conventions.hpp au lot 1. Pipelines dédiés, y compris miroir.
- **Bornes** : 64 palettes de frame préallouées (256 Kio), réutilisées par les
  primitives partageant instance/skin ; dépassement explicite.
  DrawList contient des offsets/spans immuables de palettes ; renderer ne lit
  jamais World. Les poses de travail sont réservées lors du chargement.

## Alternatives

Storage buffer : extensible mais inutile pour cette borne ; skinning CPU :
uploads de sommets par frame ; entités par joint : coûts et identité superflus.
CUBICSPLINE et graphe : aucun besoin de la cible, reports explicites.

## Conséquences

Animation présente en shipping, diagnostics exclus. L'ADR-0005 est étendu au
lot 1 ; les modèles statiques et leurs références analytiques restent inchangés.

Preuves : import riggé, poses/fondus, normales, preuve analytique intégrée, instantanés/rechargement et absence d'allocation du chemin complet restent à démontrer au lot 1 ; Metal non requis.
