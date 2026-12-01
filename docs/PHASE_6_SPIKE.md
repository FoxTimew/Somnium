<!-- Mesures du point de contrôle avant code moteur de phase 6.
     La preuve de composition ne prétend pas démontrer un système UI complet. -->
# Phase 6 — Atlas et composition 2D

Le projet autonome [tools/ui_spike, source archivée](https://github.com/FoxTimew/Somnium/tree/990e0e79756633b797090359e3550e84965de9b8/tools/ui_spike)
compilait SDL GPU et le baker offline, sans objet de engine/ ou game/. Il est
retiré à la clôture : les preuves intégrées UI, fonts et shipping le remplacent
dans la CI ; les résultats ci-dessous restent archivés. Versions : SDL **3.4.18**,
json **3.12.0**, stb **a7d4c2175630e1ea5b6f8dd00ab96fed0b97b96d** ; HLSL
compilé par la chaîne shadercross/DXC/SPIRV-Cross déjà épinglée du projet.

## Police et chaîne de couleur

[Noto Sans 2.015](https://github.com/notofonts/latin-greek-cyrillic/releases/tag/NotoSans-v2.015),
Regular statique non hinté, est utilisé sans modification. La licence SIL OFL
1.1 est versionnée à côté du TTF sous LFS, avec URL d'origine, membre de
l'archive et SHA-256 calculés du téléchargement et du fichier extrait.
L'archive d'origine n'est pas une dépendance réseau des jobs : Git LFS fournit
le TTF épinglé. Le baker utilise stb_truetype du même cache CPM que le projet.

127 caractères déclarés (ASCII et français précomposé), hauteur source 32,
atlas **R8 512×256**, métriques/crénage entiers. Une empreinte de référence
contrôle les octets de l'atlas et des métriques dans chaque job ; la police
n'est pas ouverte par le programme GPU. nearest au centre du pixel, calcul
entier du texel pour éviter les égalités flottantes à l'échelle 1,5.

La couverture R8 est linéaire. La couleur et l'opacité sont multipliées par
la couverture une fois dans le fragment shader ; blend **ONE / ONE_MINUS_SRC_ALPHA**,
ADD pour couleur et alpha. Aucune profondeur. Trois chemins sont mesurés :
RGBA8 UNORM linéaire, RGBA8 sRGB direct, et **RGBA16F linéaire puis blit SDL vers
RGBA8 sRGB**. Ce dernier ne quantifie en sRGB qu'une seule fois et correspond
à la sortie SDR_LINEAR de l'ADR-0005. Les futures images couleur seront
décodées sRGB avant multiplication ; la couverture reste linéaire.

## Oracle et résultat

Le manifeste versionné décrit les panneaux, leurs opacités, textes et positions.
Trois extents **480×270, 720×405, 960×540**, trois chemins : neuf images/backend.
Le script compose directement les texels de l'atlas avec source-over, décodage/
encodage sRGB IEC 61966-2-1 et quantification après chaque draw. Le rendu GPU
ne sert jamais à construire la référence ou le masque de tolérance. Pour la
cible intermédiaire, quantification IEEE binary16 après chaque draw, puis
encodage sRGB unique. Les neuf références sont identiques sur les trois backends.

Critère dur : fond, aplats primaires opaques et couvertures entières exacts ;
écart ≤**1/255 par canal** seulement si la contribution finale est fractionnaire.
Alpha nul ne change rien, alpha un masque les contributions antérieures.
**Zéro pixel** peut dépasser son seuil. Corruption volontaire d'une région
exacte et d'une région fractionnaire rejetée pour chacune des neuf images.

Les deux backends Radeon sont d'abord validés localement. La première CI
lavapipe révèle cependant **15/25/60 pixels à 2/255** en sRGB direct selon
l'extent. Ce chemin est **rejeté**, conservé comme diagnostic explicite dans
le rapport (`direct_srgb_status`). Le seuil n'est pas élargi : les six images
requises/backend sont le témoin UNORM linéaire et le chemin RGBA16F→sRGB.
La CI corrigée [46439264860](https://github.com/FoxTimew/Somnium/actions/runs/46439264860)
valide ces deux chemins sur les trois backends. Résultats à 960×540 :

| Backend | Pixels exacts imposés / erreur max | Fractionnaires | Différents en RGBA16F→sRGB | Écart max / violations |
| --- | --- | --- | --- | --- |
| Windows D3D12, RX 6600M | 460 528 / 0 | 57 872 | 1 076 | 1 / 0 |
| Windows Vulkan, RX 6600M | 460 528 / 0 | 57 872 | 1 076 | 1 / 0 |
| Linux Vulkan, lavapipe | 460 528 / 0 | 57 872 | 23 548 | 1 / 0 |

Les sorties D3D12/Vulkan Radeon sont identiques. Les écarts lavapipe restent
strictement dans le masque fractionnaire, sans budget global de pixels erronés.
Atlas et métriques sont byte-identiques Windows/Linux : empreintes dans
`bake_reference.json`, vérifiées avant tout lancement GPU.
[Captures, rapports, journaux et durées](validation/phase-6/checkpoint/README.md).

**Proposition** : composer scène+UI en RGBA16F, résoudre par blit vers sRGB,
puis dessiner debug_ui. Coût : une cible de 8 octets/pixel et un blit, pas de
sortie HDR ni de render graph. Aucun code moteur correspondant n'est écrit
avant acceptation de l'ADR-0014.

## Limites et suites

Le spike mesure transport, sampling et blend, pas encore navigation, hit-test,
AssetManager, absence d'allocation du chemin moteur ou menu interactif. Le
[plan de tests](PHASE_6_TEST_PLAN.md) exige ces preuves au lot 1. Les anciens
D5/cube/scène/skinning ne sont ni régénérés ni modifiés. WARP et Metal ne font
pas partie de cette preuve requise.

Un premier passage D3D12 a signalé un clear optimisé différent du clear réel :
la propriété de création est maintenant alignée (alpha 1), puis les deux
backends ont été relancés. Aucun avertissement de validation GPU après correction ;
le message SDL de disponibilité de WinPixEventRuntime reste informatif, PIX
n'étant pas exigé. Aucune API graphique native ni modification du moteur.
