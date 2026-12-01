<!-- Provenance des assets source livrés avec le sandbox. -->
# Licences des assets

`fonts/noto/NotoSans-Regular.ttf` : Noto Sans 2.015, SIL Open Font License 1.1,
texte intégral `fonts/noto/OFL.txt`. Source, archive et SHA-256 sont épinglés dans
`fonts/noto/provenance.json` (mêmes octets que le spike UI approuvé). Les atlas
natifs 1× à 4× et leurs métriques sont générés hors ligne par `tools/fonts/` avec
stb_truetype épinglé ; produits et licence installés, aucune police TTF ouverte
par le moteur.

`models/orbit-cube.glb` : création originale du projet Somnium, 2026, dédiée
au domaine public sous [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).
Géométrie, atlas de six couleurs et matériaux produits analytiquement par
`tools/gpu/cube_reference.py`, sans image ni modèle tiers. Il s'agit du cube de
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

`engine/assets/tests/fixtures/third_party/UAL1_Standard.glb` (chemin depuis la
racine du dépôt) : humanoïde de la **Universal Animation Library**, Quaternius,
édition Standard, [CC0 1.0](https://quaternius.com/packs/universalanimationlibrary.html).
Fichier fourni par l'utilisateur le 29 novembre 2026 sous
`assets/models/UAL1_Standard.glb`, copié à l'identique comme fixture ; aucun
réexport ni correction. Générateur inscrit : `Khronos glTF Blender I/O v4.5.48`.
SHA-256 : `69591853d817488edaa8fd9bf8fc1d821eaeaf789f8627b3cd23b41c4ed67997`
(7 618 436 octets). Un skin de 65 articulations, 43 clips LINEAR. La version
exacte de l'archive amont n'est pas fournie ; cette empreinte identifie les octets
testés. [Page de distribution de l'auteur](https://quaternius.itch.io/universal-animation-library).
La fixture reste distincte du personnage original du sandbox, qui est inchangé.

`engine/assets/tests/fixtures/audio/pcm{8,16,24,32}-{mono,stereo}.wav` : fixtures
originales Somnium, 2026, CC0 1.0. Cinq frames d'extrema entiers connus,
sans enregistrement ni source tierce, produites par
`tools/assets/generate_wav_fixtures.py`. Le fichier `provenance.json` adjacent
consigne les échantillons attendus et les SHA-256 ; régénération explicite.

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
