<!-- Consigne l'écoute humaine et la calibration de clôture de phase 5.
     Les mesures brutes distinguent la calibration, l'essai refusé et la borne retenue. -->
# Clôture de phase 5 — écoute et préremplissage

Les **huit essais** de [la fiche d'écoute](../../../AUDIO_LISTENING.md) sont
validés par l'utilisateur le **30 novembre 2026**, au **casque**, backend
**direct3d12** : porte au déclenchement, pas, blocage/glissement, continuité au
rechargement, panoramique, atténuation, gain/coupure et Arrêter/Jouer.

## Protocole de mesure

`somnium_audio_lifecycle` ouvre le device SDL factice et charge le vrai module
du jeu avec `assets/scenes/courtyard.json`. Vingt échanges alternent `game.json`
et `v2.json` (le même gameplay, variante de preuve), chaque fois dans une nouvelle
image native ; les symboles Windows sont inclus. La transaction conserve seize
instantanés d'historique et celui de Jouer. Chronométrage : `replace`, puis
préparation/réconciliation audio ; préremplissage et attente de vidange séparés.
Le pas logique est suspendu pendant l'opération, comme dans le sandbox.

P95 au rang le plus proche (`ceil(0,95 × 20)`), aucun échantillon de chauffe
retiré. Chaque mesure commence après retour à la file normale. Le signal constant
permet de compter les frames silencieuses au postmix ; on contrôle aussi les
underruns et la conservation de la voix. Les scripts CI exécutent ce test dans
`iteration`, `iteration-profiling` et la passe sanitizers, avec timeout de 240 s.

| Calibration Debug, 20 échanges | Windows | Linux/WSL2 |
| --- | ---: | ---: |
| P95 | 1 765,6203 ms | 538,675001 ms |
| Maximum | 1 796,7813 ms | 549,481155 ms |
| Underruns / frames silencieuses | 0 / 0 | 0 / 0 |

Rapports `*-baseline.json`, journaux et `baseline-provenance.json` : base
`2d3c63e`, patch de mesure explicite, hashes des binaires et des fichiers archivés.
Ces exécutions locales utilisent les outils épinglés des runners ; elles ne
sont pas présentées comme des exécutions GitHub Actions.

## Premières bornes, avant correction du SHA-256

La valeur commune aux OS et presets utilise le p95 le plus élevé, arrondi vers
le haut à la microseconde : `min(2 × 2 422,598 ms, 3 000 ms)` = **3 s**, soit
**144 000 frames** à 48 kHz. Le plafond réduit de 25 % la réserve initiale de
quatre secondes et borne le retard des paramètres spatiaux déjà calculés.
La file normale reste à 2 048 frames (**42,67 ms**) ; les transactions de scène
gardent 12 000 frames (**250 ms**). Gain général et coupure restent immédiats.

Le plafond de **2 s a été refusé** : après reconstruction, un échange Windows a
pris **2 486,9223 ms**, avec **1 underrun et 22 784 frames silencieuses**.
`windows-cap-2s-failed.json` et son journal conservent cet échec. Le plafond de
3 s laisse une marge au-delà de cet échange ; aucun échantillon n'est retiré
des preuves pour masquer un dépassement.

La répétition après reconstruction confirme **zéro underrun et zéro frame
silencieuse** sur les vingt échanges, le rollback, la restauration et Arrêter
sur chaque OS. Rapports `*-final.json`, journaux et `validated-provenance.json` :

| Borne de 3 s, 20 échanges Debug | Windows | Linux/WSL2 |
| --- | ---: | ---: |
| P95 | 2 422,5976 ms | 488,684934 ms |
| Maximum | 2 461,3406 ms | 505,643359 ms |
| Underruns / frames silencieuses, 23 opérations | 0 / 0 | 0 / 0 |

Le p95 de référence est relevé à 2 422 598 microsecondes après cette répétition ;
la formule reste plafonnée à 144 000 frames, sans changement de la réserve
effectivement testée. Le patch archivé distingue cette calibration finale des
octets exacts ayant produit la mesure.

## Correction du coût et calibration retenue

La vérification supplémentaire sur `main`, commit `4bdb540`, a invalidé la
borne de 3 s : le rollback Windows a pris **3 224,9748 ms**, avec **1 underrun
et 10 624 frames silencieuses**. La CI [46412059959](https://github.com/FoxTimew/Somnium/actions/runs/46412059959)
et `windows-cap-3s-failed.*` conservent ce cas ; le job Linux restant a été
annulé car la correction exigeait une nouvelle qualification complète.

Le benchmark isolé sur les mêmes DLL/PDB montre le coût de SHA-256 en Debug :
le PDB de 13 832 192 octets passe d'environ **1 170 ms à 204 ms**. Les rounds
utilisent désormais des scalaires et des accès bornés sans copie de tableau ni
helpers non inlinés. Algorithme, vérification de tous les octets et digests sont
inchangés, contrôlés par les vecteurs standards et neuf frontières de padding
binaires indépendantes. `hash-*.log`, le petit programme de mesure et
`hash-diagnostic.json` rendent cette comparaison reproductible.

| Nouvelle calibration Debug, 20 échanges | Windows | Linux/WSL2 |
| --- | ---: | ---: |
| P95 | 813,8517 ms | 248,027583 ms |
| Maximum | 873,3121 ms | 250,210041 ms |
| Underruns / frames silencieuses, 23 opérations | 0 / 0 | 0 / 0 |

Rapports `*-scalar-calibration.*`, patch `scalar-calibration.patch` depuis
`4bdb540`, provenance et hashes : les mêmes transactions, historique plein,
aucun échantillon écarté. La réserve retenue devient
`min(2 × 813,852 ms, 2 000 ms)` = **78 130 frames, soit 1,627708 s** à 48 kHz.
Le plafond est **2 s** ; la réserve effective diminue de **59,3 %** par rapport
aux quatre secondes initiales. File normale et réserve de scène inchangées.

La répétition avec cette réserve (`*-scalar-final.*`, `scalar-final.patch` et
`scalar-final-provenance.json`) conserve zéro underrun et zéro frame silencieuse
sur les **23 opérations par OS**, sans modifier le p95 de calibration à chaque
répétition. Les suites `iteration` locales passent **43/43** sur chaque OS.

| Répétition à 78 130 frames, Debug | Windows | Linux/WSL2 |
| --- | ---: | ---: |
| P95 des 20 échanges | 883,8234 ms | 209,884934 ms |
| Maximum | 892,4853 ms | 211,658484 ms |
| Rollback | 1 117,2773 ms | 303,29 ms |

Les résultats de la CI de clôture sont consignés dans la
[PR #9](https://github.com/FoxTimew/Somnium/pull/9).
Une évolution du module, de la scène ou de la machine doit recontrôler cette
calibration : le p95 est une mesure, pas une garantie de temps réel du système.
