<!-- Provenance des assets source du projet cour. -->
# Licences des assets

`fonts/noto/NotoSans-Regular.ttf` : Noto Sans 2.015, SIL Open Font License 1.1,
texte intégral `fonts/noto/OFL.txt`. Source, archive et SHA-256 sont épinglés dans
`fonts/noto/provenance.json` (mêmes octets que le spike UI approuvé). Les atlas
natifs 1× à 4× et leurs métriques sont générés hors ligne par l’outil de polices du moteur avec
stb_truetype épinglé ; produits et licence installés, aucune police TTF ouverte
par le moteur.

`models/orbit-cube.glb` : création originale du projet Somnium, 2026, dédiée
au domaine public sous [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
Géométrie, atlas de six couleurs et matériaux produits analytiquement par
l’oracle analytique du cube de Somnium (copie de données, pas de code moteur), sans image ni modèle tiers. Il s'agit du cube de
fixture approuvé, avec son petit témoin de profondeur entièrement intérieur.
Le GLB contient les buffers et le PNG ; aucun téléchargement n'est requis.

Le modèle source est versionné sous LFS et lu directement depuis cette racine
en développement. Il n'est pas copié dans le build par CMake. Le conditionnement
automatique et les formats cuits restent reportés au futur cuiseur d’assets.

`models/courtyard-{ground,wall,door,character}.glb` : créations originales Somnium,
2026, dédiées au domaine public sous CC0 1.0. Boîtes, personnage non animé et
texture damier sont construits par `tools/assets/generate_sandbox.py` ; aucune
source tierce. `--verify` contrôle les octets ; seule l’option explicite
`--confirm-regeneration` réécrit ces modèles. La scène `scenes/courtyard.json`
les instancie ; ses dimensions et colliders sont exprimés en mètres.

`models/courtyard-animated.glb` : personnage original Somnium, 2026, CC0 1.0.
Géométrie issue du personnage ci-dessus ; rig de sept articulations et clips
LINEAR `idle` (2 s) / `walk` (0,8 s) écrits dans
`tools/assets/generate_character.py`, sans source tierce. Quatre slots
JOINTS_0/WEIGHTS_0 ; régénération explicite et vérification byte à byte.

`audio/courtyard-{step,door,ambience}.wav` : créations originales Somnium, 2026,
CC0 1.0. Impacts courts, grincement et ambiance bouclée synthétisés par
`tools/assets/generate_audio.py` (oscillateurs triangulaires, bruit déterministe
et enveloppes entières), sans enregistrement ni matériau tiers. PCM mono 16 bits,
48 kHz ; durées 0,12 s, 0,6 s et 4 s. `audio/provenance.json` identifie chaque
fichier par SHA-256 ; `--verify` ne modifie rien, régénération explicite seulement.

`models/playable-{key,exit}.glb` : créations originales Somnium, 2026, CC0 1.0.
Clé dorée et portail vert composés de boîtes par `tools/assets/generate_playable.py`,
sans matériau tiers. Le même outil produit les commandes d’édition du niveau ;
`scenes/playable.json` est le fichier canonique enregistré par l’éditeur réel.

`audio/ui-{navigate,confirm,refuse}.wav` et `audio/key-pickup.wav` : créations
originales Somnium, 2026, CC0 1.0. Notes synthétisées en arithmétique entière par
`tools/assets/generate_audio.py`, PCM mono 16 bits à 48 kHz ; aucune prise de son.
Empreintes et durées dans `audio/provenance.json`. Les trois WAV de la cour
conservent leurs octets et leurs empreintes.

`textures/courtyard-checker.png` : source originale CC0 1.0, extraite sans
modification du PNG incorporé dans `models/courtyard-ground.glb`. Le générateur
local utilise ces octets pour préserver exactement les modèles historiques.
