<!-- Décrit les contrats audio livrés, séparés de la décision de gameplay et de la sortie.
     Les bornes, formats et preuves détaillées complètent l'ADR-0013. -->
# Audio — Contrats et vérification

## Sources WAV

`assets::SoundLoader` lit les octets par `core::ByteReader`. Il accepte RIFF/WAVE
little-endian, PCM entier tag 1, 8/16/24/32 bits, un ou deux canaux. PCM 8 bits
est non signé ; les autres profondeurs sont signées. Les canaux restent entrelacés
dans l'ordre du fichier. Aucun appel SDL ni accès au système de fichiers n'entre
dans le décodeur.

Les tailles RIFF et des chunks sont contrôlées avant lecture, y compris le padding
des chunks impairs. Les chunks inconnus sont ignorés dans les limites du conteneur.
Un unique `fmt ` et un unique `data` sont requis, indépendamment de leur ordre.
Le format contrôle fréquence positive représentable par un entier SDL, profondeur,
alignement d'une frame et débit cohérent, avec calcul en 64 bits pour éviter les
débordements. Le PCM doit contenir des frames complètes et non vides. Les règles
de structure suivent [RIFF](https://learn.microsoft.com/en-us/windows/win32/xaudio2/resource-interchange-file-format--riff-)
et [WAVEFORMATEX](https://learn.microsoft.com/en-us/windows/win32/api/mmeapi/ns-mmeapi-waveformatex).

Float, compression et WAVE_FORMAT_EXTENSIBLE sont refusés explicitement. Les
octets encodés et la taille du résultat décodé sont bornés séparément par
`core::kMaxResourceBytes` (256 Mio). Une petite représentation 8 bits ne peut donc
pas contourner la borne en s'étendant en float. La normalisation produit des
échantillons float CPU ; la conversion de fréquence ou de canaux appartient
au module audio.

`assets::Sound` contient fréquence, nombre de canaux et échantillons immuables ;
`frames()` et `duration()` dérivent leurs valeurs de ces données. `SoundHandle`
est un handle typé à génération. Les états et erreurs suivent `AssetManager` :
une requête acceptée peut aboutir à `Failed`, avec sa cause consultable.
`acquire(handle)` maintient une ressource déjà identifiée sans recherche de chemin.
Chaque demande doit être libérée ; la dernière libération invalide sa génération.

Les huit WAV originaux sous `engine/assets/tests/fixtures/audio/` couvrent toutes
les profondeurs et les deux nombres de canaux. Leur provenance décrit les extrema
attendus et leurs empreintes. Le générateur vérifie les octets sans les modifier :

```sh
python tools/assets/generate_wav_fixtures.py --verify
```

La régénération exige `--confirm-regeneration`. Les tests CPU ajoutent troncatures,
formats refusés, tailles contradictoires, duplications de chunks, padding, limites
d'allocation, `Failed`, demandes comptées et handles périmés. Les fixtures binaires
sont sous LFS et leur [licence CC0](../examples/courtyard/assets/LICENSES.md) est consignée.

## Voix et sortie

`audio::Device` possède 32 streams SDL précréés et démarre en pause. Le fil
principal gère les handles à génération, les horloges, les paramètres et le
remplissage. Aucun callback applicatif ne s'exécute sur le fil audio en production :
SDL convertit vers le périphérique, mélange et présente les échantillons.
Le service doit être détruit avant le gestionnaire de sons et avant platform.

`prepare(handle)` convertit le son en float stéréo 48 kHz, hors chemin chaud.
Le cache contient au plus 64 sons et 256 Mio de PCM converti ; ses entrées
périmées sont récupérées à la prochaine préparation. Préparer ne prend aucune
demande d'asset et ne joue rien. Une voix retient le son jusqu'à son arrêt, sa
réutilisation ou la fin de vidage du one-shot. Réutiliser un slot purge les
échantillons de l'ancienne génération ; la 33e voix échoue sans vol implicite.

Les horloges non rebouclées avancent uniquement avec `advance(seconds)`.
La durée logique est celle de la source ; la fin logique invalide le handle même
si le périphérique n'a pas encore fini de vider sa file. Le device ne change donc
ni l'ordre de réutilisation ni les décisions de gameplay. Une boucle conserve
son temps non borné ; seul le curseur de lecture des échantillons reboucle.

Le remplissage normal vise deux blocs de 1 024 frames, soit 42,67 ms. Un appel
ajoute au plus deux blocs par voix. Une file vide alors qu'une voix primée a encore
du contenu incrémente un compteur d'underrun ; la reprise se recale sur le temps
logique, sans rattrapage non borné. Ce compteur constate une file vide, il ne
remplace pas la mesure de silence au postmix utilisée par les tests de continuité.
Les streams sont préchauffés ; la preuve mesure ensuite toutes les allocations
SDL et les allocations C++ du fil principal, y compris pendant la réutilisation
de voix sur un périphérique actif.

Les gains de source et d'application sont finis dans `[0,4]` ; le maximum permet
une amplification explicite sans accepter de valeurs démesurées. SDL applique le
gain de source au stream, et le gain général/coupure au device logique. Couper ne
change pas le gain mémorisé. Seules les sources mono peuvent être spatiales.
L'atténuation est linéaire entre les distances minimale et maximale ; le pan est
la projection sur la droite unitaire de l'auditeur. Les gains de canaux sont
`atténuation × (1 ∓ pan)/2`, avec pan nul si les positions sont confondues.
Un son stéréo non spatial conserve ses canaux.

## Preuves intégrées de sortie

Les tests CPU vérifient les horloges, handles, saturation, paramètres invalides,
limite du cache, demandes d'assets et spatialisation. Les streams hors périphérique
utilisent le code de préparation/remplissage du device : deux contributions
donnent exactement les valeurs binaires attendues, sur plusieurs rebouclages.
Le resampling 24 → 48 kHz est une preuve séparée : sinus 200 Hz, erreur absolue
inférieure à 0,002, exclusion de 64 frames aux deux extrémités, longueur contrôlée.

`somnium_audio_output dummy result.json` ouvre un vrai device logique SDL avec le
pilote factice : 96 000 échantillons de mix exact, gain/coupure, pause, 32 voix,
allocations après préchauffage et retard injecté de 120 ms. Ce test est exécuté
par CTest dans tous les presets. Les journaux CI indiquent le chemin du JSON local.
`somnium_audio_output real result.json` répète la lecture et mesure 20 latences
entre `play/refill` et le callback postmix de test, avec durée du tampon séparée.
Le callback utilise des atomiques lock-free ; son retrait est synchronisé avant
la destruction du contexte. Il est compilé uniquement dans les tests.

La [mesure par la commande Windows intégrée](validation/phase-5/audio/command-final/result.json)
utilise WASAPI/Realtek, stéréo 48 kHz, tampon de 512 frames (10,67 ms) : médiane
0,843 ms, p95 2,253 ms. Elle ne mesure pas la sortie acoustique. L'écoute humaine
de la cible est un contrôle distinct, validé par l'utilisateur : huit essais
sur huit au casque, backend direct3d12, le 30 novembre 2026.

## Scène, runtime et transactions

`AudioSource` conserve chemin logique, gain de source, min/max d’atténuation,
spatialisation, boucle, lecture et temps dans le codec. `AudioListener` active
un auditeur unique ; sa droite monde est normalisée, sans multiplier les rayons
par l’échelle. Les acquisitions de sons appartiennent au World candidat et sont
libérées en cas d’échec. La fin d’un son non bouclé tolère seulement 1 ns d’arrondi
de l’accumulation des pas ; un pas nul ne modifie jamais l’état.

`SceneAudio` retrouve les sources par PersistentId, son et temps logique. Un
échange identique conserve la génération de voix et la file SDL. Les événements
ponctuels sont bornés à 32 par pas, dédupliqués par (pas, identité, ordinal) ;
un doublon contradictoire échoue. Le jeu prépare ses sons au démarrage, mais ne
peut en émettre que pendant son pas fixe. Aucun identifiant EnTT ne survit dans
le service.

Le gain général [0,4] et la coupure appartiennent au device : `--gain`, `--mute`
et le panneau « Application audio » les modifient sans modifier World, JSON,
instantané, historique ou indicateur d’enregistrement. Édition est muette ;
Arrêter vide les voix ; une fenêtre minimisée suspend le device avec la simulation.

Les mesures initiales sont archivées sous
[validation/phase-5/audio/lifecycle-baseline](validation/phase-5/audio/lifecycle-baseline).
Un échange/rollback Debug atteignait 2,27 s sous Windows et 0,55 s sous Linux,
avec une file normale de 42,67 ms : un trou était effectivement observé.
La [calibration de clôture](validation/phase-5/prefill/README.md) mesure vingt
échanges du vrai module avec la scène du sandbox, seize instantanés d'historique
et celui de Jouer : p95 Debug Windows 813,8517 ms, Linux 248,027583 ms après
suppression des copies/appels auxiliaires des rounds SHA-256 en Debug.
La valeur commune aux OS et presets prend le plus élevé de ces p95, arrondi
vers le haut à la microseconde : `min(2 × p95, 2 000 ms)`, soit **78 130 frames
(1,628 s)**. Le plafond limite le retard spatial ; chaque échange de la répétition
et de la CI doit conserver zéro underrun et zéro frame silencieuse. Une évolution
du module ou de la scène exige de recontrôler cette calibration.
Les transactions de scène gardent 12 000 frames (250 ms). Seules les voix déjà
actives sont préremplies ; ce point peut allouer et occuper au plus 23,4375 Mio
de PCM supplémentaire pour 32 voix. Le remplissage normal garde sa
cible de 2 048 frames. Après l’opération, l’excédent se vide normalement : les
paramètres spatiaux déjà écrits dans cette file peuvent donc rester audibles
jusqu’à 1,628 seconde après leur calcul (plafond de 2 s). Gain général et coupure agissent
sur le device, sans attendre cette vidange.

La preuve `somnium_audio_lifecycle` compare aussi les frames silencieuses du
postmix, pas seulement le compteur de files vides. Elle ramène la file à sa
borne normale avant chaque mesure indépendante, vérifie l’identité de la voix,
et distingue le silence voulu de l’Édition/Arrêter d’un underrun.

La reconstruction d'un World actif suit le cycle de vie du jeu : préparer le
candidat, arrêter/détacher le jeu de l'ancien World, échanger, puis redémarrer
sur le candidat. Le service audio reste vivant et réconcilie ses voix. Les
abonnements EnTT appartenant au module sont ainsi retirés avant leur registry.
Arrêter réinitialise également la séquence de déduplication ; une nouvelle
session peut commencer au pas zéro, sans accepter de pas répété en cours de jeu.

## Sons de la cible

Les trois WAV mono originaux CC0 sont produits de façon déterministe par
`python tools/assets/generate_audio.py --verify` : impact de pas de 120 ms,
ouverture de porte de 600 ms et ambiance bouclée de quatre secondes. Leur
provenance et leurs empreintes sont versionnées sous `examples/courtyard/assets/audio/`.

Character v3 et Door v3 portent leurs sons ponctuels, gain et distances ; un
chemin vide les désactive pour les anciennes scènes migrées. Start prépare ces
sons sans les jouer. Les pas franchissent deux contacts par cycle sur `(début,
fin]`, à cadence déterminée par la vitesse après collision. La porte émet au
premier Interact à portée seulement. L’ambiance est une AudioSource de scène,
l’auditeur est la caméra de suivi. Les codecs permettent édition, annulation,
enregistrement et restauration sans code d’inspecteur propre au jeu.

La [fiche d’écoute](AUDIO_LISTENING.md) donne la commande et les résultats à
contrôler sur le périphérique réel. Les décisions CPU, le mix exact et les
compteurs automatiques restent distincts de cette validation humaine.
