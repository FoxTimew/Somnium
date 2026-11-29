<!-- Décision de phase 5, fondée sur le spike isolé de palette SDL GPU.
     Les protocoles détaillés restent dans le plan de tests et le rapport du spike. -->
# ADR-0012 — Animation squelettale

Date : 29 novembre 2026. Statut : **accepté**.

## Contexte

Le personnage exige repos, marche et fondu sans graphe d'animation. Le
[spike](../PHASE_5_SPIKES.md) vérifie le transport SDL GPU ; le
[contrat intégré](../ANIMATION.md) décrit import, animation et preuve analytique.

## Décision

- **Import** : cgltf 1.15, quatre slots `JOINTS_0`/`WEIGHTS_0` (uint16/float),
  poids normalisés au chargement. Poids négatifs/non finis, somme nulle, indices
  hors skin, données de skin invalides ou influences supplémentaires : `Failed`.
  Skins/clips identifiés par indice glTF ; persistance par chemin logique + indice.
  TRS `LINEAR`/`STEP` ; `CUBICSPLINE` ou morphs sur la topologie du squelette :
  `Failed`. Canaux extérieurs ignorés avec un avertissement agrégé par modèle ;
  durée limitée aux canaux de squelette. Personnage choisi au début du lot :
  `courtyard-animated.glb`, original CC0, **7 articulations**, repos/marche LINEAR,
  quatre slots, importé sans assouplissement.
- **Pose** : données immuables dans assets ; primitives pures dans scene :
  échantillonner, mélanger deux poses, calculer les mondes parent avant enfant.
  Ancêtres intermédiaires conservés, aucune entité d'articulation. Canaux absents :
  pose de liaison ; lerp translation/échelle, slerp quaternion sur l'arc court,
  STEP conserve la clé précédente. Palette = monde joint du modèle × inverseBind ;
  draw applique le monde de l'entité. Transform du nœud mesh skinné ignoré
  conformément à [glTF §3.7.3](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html#skins).
  Aucun changement de repère, mouvement racine ni événement moteur.
- **État** : composant AnimationPlayer par modèle, codecs vérifiés : clips
  source/destination, temps non rebouclés précédent/courant, vitesse ≥ 0,
  boucle et progression/durée du fondu. Le jeu décide des transitions ; scene
  avance les horloges au pas fixe. Extraction runtime : interpolation des temps
  non rebouclés, puis modulo/clamp et échantillonnage ; progression interpolée
  du fondu. Instantanés/restauration préservent ces états.
  Un retour au clip source inverse le fondu sans rupture ; un troisième clip
  attend la fin du fondu courant, avec erreur explicite si demandé trop tôt.
- **GPU** : vertex position/normale/UV0 + uint16×4 + float×4 (56 octets).
  Palette de **85 matrices affines maximum, 4 080 octets/draw**, uniforme vertex b2/space1,
  après frame b0 et draw b1 ; 86 refusées. SDL offre quatre slots/étage,
  4 096 octets/slot. Trois float4 lignes affines, 48 octets/joint, disposition
  contrôlée ; dernière ligne (0,0,0,1) reconstruite en HLSL. Normale :
  inverse-transposée par cofacteurs ; |déterminant| ≤ 1e-8 → normale de liaison,
  seuil centralisé dans conventions.hpp. Pipelines dédiés, miroir compris.
- **Bornes** : 64 palettes de frame préallouées (255 Kio), réutilisées par les
  primitives partageant instance/skin ; dépassement explicite.
  DrawList contient des spans immuables de palettes ; renderer ne lit
  jamais World. Les poses de travail sont réservées lors du chargement.

## Alternatives

Storage buffer : extensible mais inutile pour cette borne ; skinning CPU :
uploads de sommets par frame ; entités par joint : coûts et identité superflus.
CUBICSPLINE et graphe : aucun besoin de la cible, reports explicites.

## Conséquences

Animation présente en shipping, diagnostics exclus. Cette décision étend le
périmètre d'import de l'ADR-0005 ; les références statiques restent inchangées.

Preuves : orientation progressive et calage des pas au lot 3 ; Metal hors couverture requise.
