<!-- Plan accepté et suivi des preuves de la phase 5.
     Les expériences isolées et les tests intégrés sont distingués explicitement. -->
# Phase 5 — Plan de tests et extensions

Les [ADR-0012](adr/0012-animation-squelettale.md) et
[ADR-0013](adr/0013-audio.md) sont acceptés.
Le [rapport des spikes](PHASE_5_SPIKES.md) distingue acquis et preuves restantes.
Lot 1 validé, quatre compléments vérifiés en CI ; lots 2 et 3 implémentés.
Les [preuves de la cible](validation/phase-5/cible/README.md) détaillent les
tests de gameplay, la continuité et les captures ; l'écoute physique reste humaine.

## Extensions par module

| Module | Extension nécessaire | Frontière préservée |
| --- | --- | --- |
| gpu | Format vertex uint16×4 ; corriger la borne de validUniforms de 32 768 à 4 096 octets/binding ; trois slots existants réutilisés | SDL GPU seul, handles et libération différée inchangés |
| assets | Sous-ressources skin/clip, vertex riggé, topology/liaison ; loader WAV PCM et SoundHandle/état/lease | Données CPU immuables, ByteReader injecté, aucun SDL |
| scene | AnimationPlayer, AudioSource/Listener, codecs de sources/auditeur ; sampling/blending/palette purs, avance des temps au pas | Aucun renderer/GPU/audio device, identités persistantes |
| renderer | Pipeline skinné et miroir, vertex 56 octets, palettes bornées fournies dans DrawList ; normales inverse-transposées | Aucun scene/audio ; ressources GPU créées depuis assets |
| audio (nouveau) | Device/32 voix SDL, cache de conversion PCM hors chemin chaud, paramètres spatiaux et remplissage borné | core/assets seulement ; aucun World, aucun callback de jeu sur fil audio |
| runtime | Extraction des temps interpolés et palettes ; propriété audio et réglages d’application gain/mute, réconciliation par PersistentId, service ponctuel, modes et échange de module | Le jeu garde toutes les décisions, aucune logique de personnage |
| game | Repos/marche, vitesse et orientation progressive, phase de pas, sons de portes | Ni SDL ni renderer ; tout état persistant dans World |
| debug_ui | Gain/mute via le service d’application runtime, hors World, compteurs transmis par runtime et diagnostic animation | Absent de shipping ; commandes appliquées à la frontière de pas, aucune dépendance audio |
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
   85 joints acceptés/86 refusés, influences secondaires/CUBICSPLINE refusées,
   canaux manquants, ancêtres intermédiaires animés inclus dans la topologie,
   erreurs contextualisées ; canaux hors topologie ignorés avec un seul avertissement
   par modèle, durée limitée aux canaux de squelette. Personnage original CC0
   `courtyard-animated.glb` (7 joints, clips idle/walk LINEAR, quatre slots)
   vérifié par le vrai loader, jamais par un assouplissement des règles.
2. **Maths CPU** : clés exactes et entre clés, STEP/LINEAR, arc quaternion court,
   durée nulle, fin non bouclée, passages de boucle multiples, vitesse nulle,
   fondu aux bornes/milieu et retour repos/marche pendant fondu sans rupture de
   pose, hiérarchie/IBM, transform du nœud mesh skinné ignoré,
   échelle non uniforme et repli de normale en cas de singularité.
   Interpolation à alpha 0/0,5/1, au franchissement de boucle et début/fin de fondu.
3. **Preuve riggée** : fixture analytique minimale, positions fermées à trois
   temps, influence multiple et joint 84, variante miroir, normals/éclairage
   connus. JSON de géométrie/sondes/seuils et générateur indépendant versionnés ;
   même PNG par pose pour tous les backends, sous engine/renderer/tests/reference
   et LFS, provenance SHA.
   D5 : centres exacts, budget global 2/255 et 0,1 % ; objectif zéro différence.
   Le spike n'est que la preuve de transport, pas ce test d'import intégré.
   Palette affine : trois float4/joint, offsets/stride/tailles statiquement contrôlés,
   dernière ligne reconstruite ; 85 × 48 = 4 080 octets. Contrat GPU : 4 096 octets acceptés, 4 112 refusés avant appel SDL ; les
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

Les [résultats du lot 1](validation/phase-5/lot-1/README.md) rassemblent les preuves
intégrées, les captures du personnage et les durées CI. Les
[compléments](validation/phase-5/complements/README.md) couvrent le rig tiers inchangé,
la résolution des clips par nom, la vitesse de référence éditable et la présentation.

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
   Gain général/mute : options sandbox et UI agissent sur le service runtime,
   sans JSON/World/snapshot/annulation ni statut modifié ; restent identiques après
   restauration, Stop, annulation et échange de module. Gain source : codec/édition.
   Mesurer les underruns pour échange de module, restauration et Jouer/Arrêter.
   Si présents, préremplissage anticipé borné et documenté avant ces opérations ;
   vérifier sa borne et la file normale inchangée, puis répéter les mesures.
   Minimisation/restauration : suspension du device avec la simulation, mêmes
   voix à la reprise, aucune boucle relancée ; CI moteur avec driver dummy au lot 2.
5. **Cible** : modèles et sons originaux/CC0 sous assets, licences/LFS ; inspecteur
   générique édite les composants puis enregistre/recharge ; captures moteur des
   poses et réglages sur D3D12/Vulkan. Écoute réelle par l'utilisateur à la clôture.

### Détail des tests CPU du jeu sonore

La sortie est remplacée par un enregistreur de commandes `AudioCommands` dans les
tests de game : aucun device, SDL, GPU ou horloge murale. Une fixture synthétique
à cycle de marche d'une seconde permet des pas de 1/8 s représentables exactement.
Le rejeu ordinaire à 60 Hz vérifie séparément la répétabilité des décisions.

| Cas | Attendu |
| --- | --- |
| Repos, marche, vitesse réelle divisée par la vitesse de référence | Horloges/fondu cohérents, impacts aux franchissements de phase `(début, fin]` ; aucun front dupliqué. |
| Mur bloquant et glissement | Zéro nouveau pas sans déplacement ; cadence liée au déplacement résolu le long du mur. |
| Grand pas franchissant plusieurs impacts | Tous les impacts dans l'ordre avec ordinaux distincts, dépassement de capacité explicite. |
| Interact près/loin, porte déjà en mouvement ou ouverte | Un son au passage fermé → ouverture, aucun dans les autres cas. |
| Orientation | Arc quaternion court, vitesse angulaire bornée, direction du déplacement résolu, aucune rotation contre un mur sans mouvement. |
| Instantané et redémarrage en plein fondu | Même suite d'impacts et mêmes paramètres après restauration ; aucune décision émise par start. |
| Codec courant et migrations | Chemins de WAV logiques, paramètres éditables conservés, ancien contenu sans son encore lisible ; erreur explicite sur son invalide. |
| Édition/enregistrement/Arrêter | Réglages de source et du jeu sauvegardés/restaurés ; gain général/coupure hors instantané. |
| Régime stabilisé | Zéro allocation C++ dans les pas de jeu après préchauffage, commandes et buffers de preuve réservés. |

La [fiche d'écoute](AUDIO_LISTENING.md) distingue ce protocole déterministe du
contrôle humain de la sortie physique. Le package shipping doit contenir les WAV
référencés ; son test vérifie aussi l'échec sans repli vers le dépôt si un son manque.

## CI et shipping

Les spikes autonomes ont été retirés après leur remplacement par les tests
intégrés ; leurs résultats restent archivés. Cache CPM/sccache existant, preuves
et journaux par run, aucun service d'artefacts GitHub. Doctor/espace libre avant
build et rétention inchangés. Les workflows restent de simples appels aux
scripts ; macOS reste manuel et non requis.

Tous les presets existants et ASan/UBSan Linux restent requis. Les PNG/provenances
D5, cube, scène et rechargement sont inchangés. L'extension de check_shipping
rejette les cibles/sources des deux spikes et teste ces rejets. Au lot 1,
elle vérifie positivement import, échantillonnage et codec dans le graphe,
AnimationPlayer dans le binaire et le manifeste skinné installé ; ses tests
négatifs retirent chaque capacité. Elle vérifie également la présence de l'audio
et l'absence de ses diagnostics. Tests CPU de codecs/snapshot
et animation/audio également en shipping ; pas de nouvelle option cachant ces capacités.

Les [preuves audio intégrées](validation/phase-5/audio/README.md) conservent
mixage, mesures de latence et continuité pendant les transactions. La commande
locale `audio-latency` utilise désormais le programme de test intégré ; elle
refuse GitHub Actions et enlève le pilote factice de son environnement enfant.
L'écoute humaine est validée par l'utilisateur : huit essais au casque,
backend direct3d12. La clôture mesure aussi vingt échanges complets du vrai
module avec historique maximal : p95, maximum, aucune frame silencieuse ni
underrun avec le préremplissage réduit. Fusion et tag autorisés après CI verte.
