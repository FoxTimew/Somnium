<!-- Point de contrôle préalable : contrats à implémenter après validation.
     Les deux expériences sous tools ne constituent pas l'implémentation du moteur. -->
# Phase 5 — Plan de tests et extensions

Les [ADR-0012](adr/0012-animation-squelettale.md) et
[ADR-0013](adr/0013-audio.md) restent proposés jusqu'à validation.
Le [rapport des spikes](PHASE_5_SPIKES.md) distingue acquis et preuves restantes.
Aucune modification de phase 5 dans engine/ ou game/ à ce jalon.

## Extensions par module

| Module | Extension nécessaire | Frontière préservée |
| --- | --- | --- |
| gpu | Format vertex uint16×4 ; corriger la borne de validUniforms de 32 768 à 4 096 octets/binding ; trois slots existants réutilisés | SDL GPU seul, handles et libération différée inchangés |
| assets | Sous-ressources skin/clip, vertex riggé, topology/liaison ; loader WAV PCM et SoundHandle/état/lease | Données CPU immuables, ByteReader injecté, aucun SDL |
| scene | AnimationPlayer, AudioSource/Listener, gain général/mute de scène et codecs ; sampling/blending/palette purs, avance des temps au pas | Aucun renderer/GPU/audio device, identités persistantes |
| renderer | Pipeline skinné et miroir, vertex 56 octets, palettes bornées fournies dans DrawList ; normales inverse-transposées | Aucun scene/audio ; ressources GPU créées depuis assets |
| audio (nouveau) | Device/32 voix SDL, cache de conversion PCM hors chemin chaud, paramètres spatiaux et remplissage borné | core/assets seulement ; aucun World, aucun callback de jeu sur fil audio |
| runtime | Extraction des temps interpolés et palettes ; propriété audio, réconciliation par PersistentId, service ponctuel, modes et échange de module | Le jeu garde toutes les décisions, aucune logique de personnage |
| game | Repos/marche, vitesse et orientation progressive, phase de pas, sons de portes | Ni SDL ni renderer ; tout état persistant dans World |
| debug_ui | Gain/mute via World, compteurs transmis par runtime et diagnostic animation | Absent de shipping ; commandes appliquées à la frontière de pas, aucune dépendance audio |
| platform/input | Aucun nouveau mécanisme requis | Rejeu neutre et service de fichiers existants |

Les nouvelles dépendances audio sont ajoutées à l'allowlist CMake/scanner au lot 2,
avec tests négatifs : SDL_audio interdit ailleurs, renderer → audio/scene interdit,
game → SDL/renderer interdit. L'audio initialise/arrête son sous-système SDL sans
posséder le système vidéo. Les codecs du jeu restent sur les lecteurs vérifiés.

## Lot 1 — Animation, puis point de contrôle

1. **Import CPU** : glTF et GLB originaux sous engine/assets/tests, binaires sous
   LFS ; modèle statique sans skin, IBM absentes remplacées par l'identité selon
   glTF, indices et tailles invalides,
   poids uint8/uint16 normalisés et float, somme nulle/non finie, joint hors borne,
   64 joints acceptés/65 refusés, influences secondaires/CUBICSPLINE refusées,
   canaux manquants, ancêtres intermédiaires animés inclus dans la topologie,
   erreurs contextualisées.
2. **Maths CPU** : clés exactes et entre clés, STEP/LINEAR, arc quaternion court,
   durée nulle, fin non bouclée, passages de boucle multiples, vitesse nulle,
   fondu aux bornes/milieu et retour repos/marche pendant fondu sans rupture de
   pose, hiérarchie/IBM, transform du nœud mesh skinné ignoré,
   échelle non uniforme et repli de normale en cas de singularité.
   Interpolation à alpha 0/0,5/1, au franchissement de boucle et début/fin de fondu.
3. **Preuve riggée** : fixture analytique minimale, positions fermées à trois
   temps, influence multiple et joint 63, variante miroir, normals/éclairage
   connus. JSON de géométrie/sondes/seuils et générateur indépendant versionnés ;
   PNG unique sous engine/renderer/tests/reference et LFS, provenance SHA.
   D5 : centres exacts, budget global 2/255 et 0,1 % ; objectif zéro différence.
   Le spike n'est que la preuve de transport, pas ce test d'import intégré.
   Contrat GPU : 4 096 octets acceptés, 4 112 refusés avant appel SDL ; les
   uniforms existants, plus petits, gardent leurs preuves inchangées.
4. **Persistance** : snapshot en plein fondu, sérialisation canonique v2, arrêt
   exact, échec transactionnel sans changement d'assets, échange de game v1/v2
   conservant les deux horloges et le fondu. États externes adressés par ID.
   Rechargement des shaders : publication cohérente des variantes statique,
   skinnée et miroir ; changement de signature de palette → redémarrage requis.
5. **Coût** : 64 palettes actives, dépassement explicite, instrumentation des
   allocations après préchauffage ; captures moteur du personnage repos/marche.
   CI D3D12/RX 6600M, Vulkan/RX 6600M et Linux/lavapipe avec validation native.
   Arrêt pour validation du lot 1, avec iteration-profiling manuel et durées CI.

## Lots 2/3 — Audio et cible

1. **Assets** : WAV mono/stéréo 8/16/24/32 PCM entier, RIFF tronqué/chunks inconnus,
   alignement impair, fréquence/tailles invalides, extensible/float/compression
   refusés (seul PCM tag 1 accepté) ; mêmes
   tests de handle, Failed et leases que les autres assets. Conversion audio vers
   stéréo float 48 kHz préparée via SDL dans audio, jamais dans assets.
   Fixtures binaires sous engine/assets/tests ; règle LFS pour les WAV de tests
   ajoutée avec elles au lot 2, en complément de celle déjà présente pour assets/.
2. **Décisions CPU** : rejeu de pas fixes attendu (identité, tick, son, boucle,
   cursor, gain, pan), plusieurs rattrapages sans événement perdu/rejoué ; murs
   empêchant les faux pas, cadence proportionnelle à la marche, porte hors portée
   silencieuse. Distances validées `0 <= min < max` ; source confondue avec
   l'auditeur : pan nul. Atténuation aux bornes, centre/gauche/droite, mute/master/source,
   32 voix/33e refusée, arrêt et génération périmée. Backend CPU sans device.
   Durée et réutilisation logiques calculées au pas fixe : un device retardé ne
   change pas le rejeu des décisions. Une nouvelle génération purge l'ancienne
   queue du slot ; sans réutilisation, le one-shot peut finir de se vider.
3. **Sortie** : signaux simples à fréquence identique, mix analytique et périphérique
   dummy ; one-shot fini, boucles sur plusieurs frontières, gain/mute exacts.
   Resampling testé séparément avec tolérance annoncée, jamais confondu avec
   l'oracle exact. Réserve/préchauffage et contrôle des allocations sur device
   actif ; retards injectés → underruns comptés, files et travail bornés.
4. **Modes/rechargement** : Édition muette ; Stop vide toutes les voix ; boucle
   continue à l'échange de module réussi et au rollback, sans nouveau front de
   lecture ; World reconstruit, assets équilibrés ; chargement/snapshot conservent
   paramètres et cursors. Service audio survit à game, pas de callback d'ancienne DLL.
   Gain général/mute : édition, JSON, snapshot, Stop et échange de module ; le
   silence imposé en Édition ne modifie pas le réglage sérialisé de l'utilisateur.
   Minimisation/restauration : suspension du device avec la simulation, mêmes
   voix à la reprise, aucune boucle relancée ; CI moteur avec driver dummy au lot 2.
5. **Cible** : modèles et sons originaux/CC0 sous assets, licences/LFS ; inspecteur
   générique édite les composants puis enregistre/recharge ; captures moteur des
   poses et réglages sur D3D12/Vulkan. Écoute réelle par l'utilisateur à la clôture.

## CI et shipping

Les spikes sont des projets autonomes sous tools, exécutés avant les builds moteur
sur Windows/Linux ; aucun include ni objet du moteur. Cache CPM/sccache existant,
preuves et journaux par run, aucun service d'artefacts GitHub. Délai maximal 60 s
par expérience, doctor/espace libre avant build, rétention inchangée. Les workflows
restent de simples appels aux scripts ; macOS reste manuel et non requis.

Tous les presets existants et ASan/UBSan Linux restent requis. Les PNG/provenances
D5, cube, scène et rechargement sont inchangés. L'extension de check_shipping
rejette les cibles/sources des deux spikes et teste ces rejets ; au lot 1/2,
elle vérifiera positivement la présence d'animation/audio dans le graphe et les
binaires, ainsi que l'absence de leurs diagnostics. Tests CPU de codecs/snapshot
et animation/audio également en shipping ; pas de nouvelle option cachant ces capacités.

À la fin de phase : retrait des deux spikes et de leur commande CI, archive
des résultats dans docs/validation, documentation/ADR alignés, CI verte et résumé.
Pas de fusion ni tag de phase 5 avant validation explicite.
