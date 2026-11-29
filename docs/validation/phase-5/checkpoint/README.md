<!-- Preuves du point de contrôle, pas une validation de l'implémentation future.
     Les rapports originaux sont identifiés avant normalisation des fins de ligne. -->
# Phase 5 — Point de contrôle avant implémentation

[PR #9](https://github.com/FoxTimew/Somnium/pull/9), branche `phase/5-contenu`.
Le code des spikes est `7c5c8d9e5761c705762d268d83d51c1f412a2585` ; la
[CI de PR](https://github.com/FoxTimew/Somnium/actions/runs/46271661182) teste le
merge virtuel `c9ce86e5d3a71287da7f9ee655b262db81192932` avec main, sans fusion
de phase 5 dans main. Les provenances nomment ce commit effectivement exécuté.

## Palette

| Exécution | Device | Résultat | Preuves |
| --- | --- | --- | --- |
| Windows / D3D12 | Radeon RX 6600M | 6 images, zéro pixel différent | [Rapport](windows/palette-spike-direct3d12/result.json), [journal](windows/palette-spike-direct3d12/execution.log) |
| Windows / Vulkan | Radeon RX 6600M | 6 images, zéro pixel différent | [Rapport](windows/palette-spike-vulkan/result.json), [journal](windows/palette-spike-vulkan/execution.log) |
| Linux / Vulkan | lavapipe, llvmpipe LLVM 20.1.2 | 6 images, zéro pixel différent | [Rapport](linux/palette-spike-vulkan/result.json), [journal](linux/palette-spike-vulkan/execution.log) |

Chaque dossier contient les trois poses normales et miroir en PNG sous LFS.
Exemples à t=0,5 : [D3D12](windows/palette-spike-direct3d12/pose-1-normal.png),
[Vulkan Radeon](windows/palette-spike-vulkan/pose-1-normal.png),
[lavapipe miroir](linux/palette-spike-vulkan/pose-1-mirror.png).
L'oracle utilise quatre influences dont le joint 63 et 4 096 octets d'uniforme,
avec deux draws/image. Le [protocole](../../../../tools/content_spikes/README.md)
donne la formule de chaque rectangle. Validation native activée ; PIX non requis.

## Audio

[Windows dummy](windows/audio-spike/result.json) et
[Linux dummy](linux/audio-spike/result.json) : 5 244 928 échantillons exacts
hors périphérique, zéro allocation SDL après préchauffage de 32 streams ;
2 048 échantillons exacts du mix simultané sur device. One-shot, boucle et mute validés.

[Mesure locale Windows](local-windows-audio/result.json) : binaire construit par
la même CI, lancé explicitement hors Actions sur les haut-parleurs Realtek/WASAPI.
Vingt essais, envoi → postmix SDL : médiane **2,8553 ms**, p95 **3,5424 ms**,
min 0,5373 ms, max 3,8275 ms. Tampon 512 frames à 48 kHz : **10,6667 ms** séparément.
Pas de mesure acoustique ; l'écoute de la cible reste à faire à la clôture.

Les `provenance.json` de chaque dossier contiennent SHA des sources, exécutable
et preuves. `capture_files` conserve les SHA originaux ; `files` vérifie les
fichiers archivés après normalisation CRLF → LF, PNG inchangés. Les exécutables
et RGBA bruts restent sur les runners selon la rétention ; seuls PNG/JSON/journaux
sont versionnés. Aucun artefact GitHub n'est utilisé.

## Non-régression et profilage

La CI requise est verte. Durées à cache chaud : **Windows 14 min 43 s**
(864,031 s de script), **Linux 20 min 25 s** (1 215,733 s de script),
donc sous l'objectif de 60 minutes chacun. Horodatages GitHub dans [ci-runs.json](ci-runs.json).

Les bilans complets [Windows](windows/run.json) et [Linux](linux/run.json), avec
leurs `SUMMARY.md`, conservent chaque commande, code de sortie et durée. Debug,
release et profiling : 29 tests CTest ; shipping : 28 ; iteration : 35. Le
pipeline conserve D5/cube/scène, captures composées, édition/enregistrement,
rechargement de shaders et de game, clang-tidy 18 et ASan/UBSan Linux.
Le [journal sanitizer](linux/sanitizers.log) confirme **35/35 tests** (33 CPU/outils
et deux tests fenêtrés), avec la détection de fuites activée par le script CI.
Les rapports D5/cube/scène sont aussi archivés sous `windows/baseline` et
`linux/baseline` : toutes leurs comparaisons ont une erreur maximale nulle,
zéro pixel différent et des sondes exactes.

Le [contrôle manuel iteration + Tracy](https://github.com/FoxTimew/Somnium/actions/runs/46270328606)
est vert sur les deux runners, avec 35 tests et échange réel de module connecté
à Tracy. [Windows](profiling-windows/run.json) : 286,735 s de script, 5 min 05 s
de job ; [Linux](profiling-linux/run.json) : 238,841 s de script, 4 min 06 s de job.
Il exécute `5785b93` ; engine/, game/ et les shaders du moteur sont identiques
au commit des spikes et au commit documentaire de ce point de contrôle.

## Portée et décisions proposées

Le spike prouve le transport de palette, pas encore l'import/sampling glTF
intégré ni les normales. L'audio ne prouve pas encore le loader WAV, les décisions
de jeu, le resampling ni les allocations sur device actif. Metal n'est pas requis
à ce jalon. Les références et provenances historiques restent inchangées.

[ADR-0012](../../../adr/0012-animation-squelettale.md),
[ADR-0013](../../../adr/0013-audio.md) et
[plan de tests/extensions](../../../PHASE_5_TEST_PLAN.md) restent soumis à validation.
La correction de la borne d'uniforme du moteur à 4 Kio fait partie du lot 1,
après cette validation. Aucun code de phase 5 n'est entré dans engine/ ou game/.
