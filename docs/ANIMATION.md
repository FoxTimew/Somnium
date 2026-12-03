<!-- Contrat du lot 1 de phase 5 : données, horloges et transfert de palettes.
     Les références de rendu sont produites analytiquement, indépendamment du moteur. -->
# Animation squelettale

[ADR-0012](adr/0012-animation-squelettale.md) fixe le contrat. Le personnage
original CC0 `examples/courtyard/assets/models/courtyard-animated.glb` possède sept articulations,
un clip `idle` de 2 s et un clip `walk` de 0,8 s. Son générateur est reproductible
et le vrai loader est testé contre ce fichier, en plus des fixtures adverses.

## Données et temps

`assets::Model` conserve une topologie parent avant enfant, les skins et les clips
dans l'ordre des indices glTF. Les ancêtres nécessaires au squelette font partie
de cette topologie CPU ; aucune articulation ne crée d'entité. Les influences
JOINTS_0/WEIGHTS_0 ont quatre slots, des indices uint16 et des poids normalisés au
chargement. Les buffers restent immuables une fois Ready. Une primitive partagée
entre instances statiques et skinnées obtient les deux layouts GPU nécessaires.

Les canaux TRS LINEAR et STEP sont retenus ; les canaux hors topologie sont
ignorés avec un avertissement agrégé par modèle. Leur durée n'allonge pas le clip.
CUBICSPLINE, morphs sur le squelette, influences supplémentaires et skins invalides
échouent explicitement. Les canaux absents conservent la pose de liaison.

`AnimationPlayer` appartient à World. Les horloges sont des doubles non rebouclés,
avec états précédent/courant. Le pas fixe copie l'historique, appelle le jeu puis
avance les horloges ; l'extraction interpole les temps avant modulo/clamp. Les
quaternions se mélangent sur l'arc court. La fin d'un fondu est consolidée au début
du pas suivant pour préserver l'interpolation du dernier pas.

Le retour vers le clip source pendant un fondu échange les deux horloges et
complémente le poids, sans saut de pose. Un troisième clip pendant ce fondu est
refusé : il faut finir le fondu ou demander une coupure de durée nulle après sa
consolidation. Ce choix borne l'état à deux clips pour la cible repos/marche.
Les codecs conservent paramètres, horloges et historique dans les instantanés ;
sur disque, `targetClip = 4294967295` signifie qu'aucun fondu n'est actif.

## Extraction et transfert

Runtime emprunte le modèle par handle, échantillonne la pose, recompose les mondes
du squelette et multiplie chaque monde par son inverse de liaison. Le monde de
l'entité s'applique ensuite ; le transform du nœud mesh skinné n'est pas appliqué.
Le renderer ne reçoit que ses handles, le monde et une vue de la palette.

| Bloc | Taille / disposition |
| --- | --- |
| Vertex statique | 32 octets : position 0, normale 12, UV0 24 |
| Vertex skinné | 56 octets : mêmes attributs, joints uint16×4 à 32, poids float×4 à 40 |
| Articulation | 48 octets alignés sur 16 : trois lignes float4, offsets 0/16/32 |
| Palette, uniforme vertex b2/space1 | 85 articulations, 4 080 octets ; dernière ligne affine reconstruite |
| Réserve de frame | 64 palettes, 261 120 octets (255 Kio), partagées entre draws d'une même instance/skin |

Tailles et offsets sont vérifiés statiquement. `gpu` limite un uniforme à
4 096 octets. Un dépassement du nombre de joints ou de palettes est une erreur,
jamais une troncature. Poses temporaires et draws sont réservés à la préparation.
Les normales utilisent l'inverse-transposée du mélange affine ; une matrice
singulière (|déterminant| ≤ 1e-8) reprend la normale de liaison. Les constantes
C++ sont transmises au compilateur HLSL par CMake et surveillées comme dépendances.

Huit pipelines couvrent statique/skinné × Lambert/ambiant × winding normal/miroir.
Le programme rechargeable publie ses quatre stages ensemble. Un changement de
disposition de palette exige un redémarrage ; un artefact invalide garde la
génération précédente. Shipping conserve import, animation, codecs et shader.

## Protocole de preuve

`engine/renderer/tests/skinning_scene.json` décrit géométrie, caméra, lumière,
poses, seuils et sondes. La fixture utilise quatre influences égales 0/1/2/84 ;
sa translation vaut t/2. Une échelle non uniforme vérifie les normales, un second
clip STEP rend le mélange singulier. Deux instances vérifient le miroir. L'oracle
Python calcule directement projection, Lambert et sRGB : aucun pixel capturé ne
sert de référence. Les quatre PNG et leurs empreintes sont sous LFS.

```sh
python tools/assets/generate_skin_fixture.py --verify
python tools/gpu/skinning_reference.py --verify
python tools/gpu/run_skinning.py --executable build/debug/bin/somnium_skinning_offscreen --backend vulkan --output build/proofs/skinning
```

Ajouter `.exe` sous Windows ; sous Linux sans affichage, préfixer l'exécution
GPU par `xvfb-run -a`. La régénération exige `--confirm-regeneration` sur
les générateurs concernés. Le test passe par l'import réel, World, l'extraction,
le renderer et la relecture GPU. Les centres des sondes sont exacts ; l'image
entière garde le budget D5 de 2/255 et 0,1 %, avec zéro différence comme objectif.
La mesure d'allocations C++ du thread principal utilise 64 palettes actives,
32 frames de préchauffage puis 128 frames : avance des horloges, préparation,
extraction, enregistrement et soumission. Elle porte sur le moteur lié statiquement
dans l'exécutable Debug ; bibliothèques natives et workers du pilote sont exclus.
Sous ELF, les opérateurs instrumentés restent locaux à l'exécutable : ils ne
remplacent pas ceux du pilote ou des couches de validation dynamiques.
Les journaux natifs, device, manifestes, images et différences restent dans le run CI.

D3D12/Radeon, Vulkan/Radeon et Vulkan/lavapipe sont requis. Les références D5,
cube, scène et rechargement antérieures ne sont pas régénérées. Metal reste hors
preuve requise pour cette phase. Les captures du sandbox sont des relectures de
la frame composée scène/UI, commandées par le rejeu neutre, sans pixels du bureau.

Les [preuves du lot 1](validation/phase-5/lot-1/README.md) conservent résultats,
captures, journaux de validation et durées des jobs requis et manuels.

## Compatibilité avec un rig tiers

La fixture CC0 `engine/assets/tests/fixtures/third_party/UAL1_Standard.glb`
reste byte à byte celle fournie : 65 articulations, 66 nœuds de topologie,
43 clips LINEAR et deux primitives. Le test énumère skins/clips et échantillonne
`Walk_Loop` sur toute sa durée, avec contrôle de finitude de la palette.
Une capture hors écran non vide sur D3D12, Vulkan/Radeon et lavapipe complète
ce contrôle ; elle n'est pas une référence analytique. Aucune règle d'import
n'a été assouplie et le sandbox conserve le personnage original à sept joints.
Les [résultats de compatibilité](validation/phase-5/complements/README.md)
consignent empreinte, provenance, captures et CI.

## Décisions du personnage

`game::Character` sérialise la vitesse de référence du cycle de marche, la durée
de fondu et la vitesse angulaire. Le jeu résout `idle` et `walk` par leur nom glTF
dans start, avec erreur sur nom absent ou ambigu. Après collision, la vitesse
réelle divisée par la vitesse de référence règle la cadence. Le mesh enfant se
tourne par l’arc court vers ce déplacement résolu ; le volume AABB ne tourne pas.
Un personnage bloqué ne tourne pas et revient au repos.

Les sons de pas sont une décision de game, aux deux contacts du cycle et avec
une phase de départ éditable. Ils utilisent le temps de destination pendant un
fondu vers la marche. Aucun événement d’animation ni son n’est ajouté aux clips
du moteur ; les preuves CPU isolent la décision de la sortie sonore.
