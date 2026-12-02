<!-- Licences et provenance des données autonomes des tests du moteur. -->
# Fixtures d’assets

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


`original/character.glb` : copie inchangée du personnage original
Somnium, 2026, CC0 1.0 ; sept articulations, clips LINEAR idle/walk.
Les autres modèles analytiques de tests sont des créations originales
Somnium, 2026, CC0 1.0 ; leurs provenances adjacentes identifient les générateurs.
