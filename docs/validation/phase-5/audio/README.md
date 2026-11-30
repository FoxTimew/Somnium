<!-- Archive les mesures intégrées d'audio, distinctes du spike et de l'écoute humaine.
     Les JSON restent les mesures brutes ; aucune mesure logicielle n'est acoustique. -->
# Preuves audio intégrées

Le [contrat audio](../../../AUDIO.md) décrit les bornes et les opérations.
Le loader WAV est livré par `8666672`, les voix et la sortie par `eb89c92`,
les composants et transactions par `900d3b2`.

## Voix et sortie

[CI des voix](https://github.com/FoxTimew/Somnium/actions/runs/46322099388) :
Windows **20 min 58 s**, Linux **33 min 39 s**, analyse et ASan/UBSan compris.
Les dossiers `windows/` et `linux/` contiennent les rapports des presets,
les résumés et les inventaires du run. Les tests couvrent :

- WAV PCM entiers 8/16/24/32 bits, mono/stéréo, erreurs de RIFF et demandes d’assets.
- Mix de contributions exactes, 96 000 échantillons de sortie factice contrôlés,
  gain source/général et coupure ; resampling vérifié séparément avec tolérance.
- 32 voix actives, refus de la 33e, générations périmées, bouclage et réutilisation.
- Zéro allocation C++/SDL après préchauffage ; retard injecté de 120 ms détecté,
  rattrapage borné et file normale de 2 048 frames à 48 kHz.

## Périphérique réel

`local-windows/real.json` et sa provenance proviennent du programme intégré,
sur WASAPI/Realtek : stéréo 48 kHz, tampon de 512 frames (**10,67 ms**).
Vingt mesures **envoi → postmix SDL** : min **0,206 ms**, médiane **1,038 ms**,
p95 **6,972 ms**, max **10,727 ms**. Ce n’est pas une mesure acoustique.
Le protocole réel est une opération locale explicite ; les jobs CI utilisent
le pilote SDL factice. L'écoute du jeu est validée par l'utilisateur (huit essais,
casque, direct3d12) ; voir le [bilan de clôture](../prefill/README.md).

La répétition après intégration (`1e418b5`, `real-integrated/`) conserve le même
device et tampon : min **0,122 ms**, médiane **0,759 ms**, p95 **1,696 ms**,
max **1,804 ms**, vingt mesures. Aucun allocateur C++/SDL n'est sollicité en
régime stabilisé ; le remplissage anticipé de 32 voix jusqu'à quatre secondes
coûte **194,86 ms** à cette frontière explicite. Le rapport et le binaire sont
identifiés par SHA-256 dans la provenance.

`command-final/` conserve la vérification du wrapper local `audio-latency`
après retrait du spike : build de `somnium_audio_output`, pilote réel et rapport
vérifiés. Même périphérique et tampon : min **0,252 ms**, médiane **0,843 ms**,
p95 **2,253 ms**, max **2,626 ms** ; allocations C++/SDL stabilisées **0/0**.
Cette exécution locale inclut le script de clôture encore non commité, indiqué
par `source_dirty` ; les hashes du binaire et du rapport restent explicites.

## Transactions et préremplissage

Les mesures initiales sans préremplissage sont conservées dans
`lifecycle-baseline/`. La scène émet un signal constant non nul, ce qui permet
de distinguer un trou de sortie d’un passage normal de forme d’onde par zéro.
La preuve échange réellement le module, force son rollback, reconstruit World
et exécute Jouer/Arrêter ; elle vérifie aussi les générations de voix.

| Opération Debug | Windows avant correction | Linux avant correction |
| --- | --- | --- |
| Échange du module | 2 261 ms ; 1 underrun, 106 496 frames silencieuses | 429 ms ; 1 underrun, 18 432 frames silencieuses |
| Rollback du module | 2 240 ms ; 1 underrun, 104 448 frames silencieuses | 544 ms ; 1 underrun, 24 576 frames silencieuses |
| Restauration de World | 21,6 ms ; aucun trou | 10,9 ms ; aucun trou |
| Arrêter/restaurer avant coupure | 15,4 ms ; aucun trou | 6,0 ms ; aucun trou |

La correction initiale préremplit les voix actives par tours d’un bloc, afin de ne pas
affamer les dernières voix pendant le remplissage des premières. Bornes : **4 s
pour le module**, **250 ms pour la scène**. Le signal déjà préparé peut donc
conserver temporairement ses anciens paramètres spatiaux ; gain général et
coupure restent immédiats au device. La file normale n’est pas augmentée.
La [calibration finale](../prefill/README.md) remplace ensuite ces quatre secondes
par deux fois le p95 de référence Windows/Linux, avec un plafond de **3 s**.

`lifecycle-local/` conserve les premières mesures corrigées sur les deux OS :
**zéro underrun et zéro frame silencieuse** pour les quatre transactions.
Chaque mesure commence après vidange du préremplissage précédent jusqu’à la
borne normale. L’échange et la restauration conservent la voix sans la relancer.
Arrêter la coupe volontairement ensuite ; Jouer remplit avant de reprendre le
device, et ne réinitialise pas les réglages d’application.

La première CI de l'intégration (`900d3b2`, run
[46328739929](https://github.com/FoxTimew/Somnium/actions/runs/46328739929)) a réussi
sur Windows mais échoué sous ASan Linux : le test reconstruisait un World actif
sans appeler stop/detach du module. L'abonnement EnTT de la fixture était alors
détruit après son signal. Le correctif `1e418b5` reproduit le cycle de vie utilisé
par le moteur et vérifie aussi qu'une nouvelle session audio repart au pas zéro.

`lifecycle-fix/` conserve les six tests ciblés verts sous Windows et ASan/UBSan
Linux, avec les mesures de continuité et les empreintes des sources corrigées.
Ce contrôle ciblé ne remplace pas la CI complète du même commit.

La [CI complète du correctif](https://github.com/FoxTimew/Somnium/actions/runs/46333567928)
est verte : Windows **18 min 30 s**, Linux **26 min 21 s**, clang-tidy et
ASan/UBSan inclus. `integration-fixed/` conserve les rapports de tous les presets
et le journal des sanitizers. Sur Windows, échange/rollback mesurés à 1,425/1,441 s,
restauration 19,33 ms, Arrêter/restaurer 13,71 ms : aucun underrun ni frame silencieuse.
