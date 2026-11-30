<!-- Résultats historiques des expériences isolées avant acceptation des ADR.
     Les mesures de transport et de sortie ne remplacent pas les tests intégrés. -->
# Phase 5 — Palette de skinning et audio

Ce rapport conserve les mesures et la proposition initiale du spike (64 mat4).
L'[ADR-0012 accepté](adr/0012-animation-squelettale.md) retient ensuite 85 matrices
affines ; le [contrat intégré du lot 1](ANIMATION.md) décrit cette implémentation
et la correction de la borne GPU à 4 096 octets.

Point de contrôle initial, avant tout code dans engine/ ou game/. SDL **3.4.18**, cgltf
**1.15** pour l'étude d'import, nlohmann/json **3.12.0** ; compilateurs et chaîne
HLSL déjà épinglés. Les deux exécutables autonomes sous
[tools/content_spikes à 7b784ce](https://github.com/FoxTimew/Somnium/tree/7b784ce8ee896ee9e81d4c3b6361805f4cc1de7a/tools/content_spikes)
ne liaient aucun objet du moteur. Ils sont retirés à la clôture ; leurs sources
restent dans l'historique, leurs preuves dans ce rapport et son archive.

## Palette : résultat et limite retenue

Le chemin prouvé utilise `SDL_GPU_VERTEXELEMENTFORMAT_USHORT4`, quatre poids float,
trois uniforms vertex denses (frame b0, draw b1, palette b2/space1) et
`SDL_PushGPUVertexUniformData`. Les shaders sont compilés hors ligne en SPIR-V,
DXIL et MSL ; le spike exécute les deux premiers formats.

La lecture du cache CPM épinglé distingue **quatre slots par étage**
(`src/gpu/SDL_sysgpu.h`, `MAX_UNIFORM_BUFFERS_PER_STAGE`) et **4 096 octets par
binding Vulkan** (`src/gpu/vulkan/SDL_gpu_vulkan.c`, `MAX_UBO_SECTION_SIZE`, utilisé
comme `VkDescriptorBufferInfo.range`). La réserve de 32 Kio de SDL n'est pas une
limite par binding. Un premier essai visuellement exact à 128 matrices sur Radeon
n'était donc pas une base portable valide : la proposition retient **64 mat4**.
Cette lecture révèle aussi une validation trop permissive dans le moteur actuel :
`gpu::validUniforms` accepte 32 768 octets. Les uniforms existants sont plus petits
que 4 Kio ; le lot 1 corrigera cette borne et testera 4 096 acceptés/4 112 refusés.
Aucun code de gpu n'est modifié avant validation de ce point de contrôle.

L'oracle indépendant, détaillé dans le README du spike, utilise quatre influences
dont le joint 63, trois poses et leur miroir. Deux draws par image vérifient aussi
le changement de l'uniforme de draw ; six images 64×64 par backend, comparaison
exacte de tous les canaux/pixels. Windows D3D12 et Vulkan/RX 6600M et Linux/lavapipe
sont validés localement et dans la [CI du spike](https://github.com/FoxTimew/Somnium/actions/runs/46271661182)
avec **zéro pixel différent**, soit 18 images. Les
[images, résultats et journaux](validation/phase-5/checkpoint/README.md) sont archivés.

La fixture est synthétique : elle démontre le transport et le skinning des
positions, pas encore le loader glTF, les normales, les clips ni les fondus.
Le [plan de tests](PHASE_5_TEST_PLAN.md) exige ces preuves intégrées au lot 1.
Metal reste non validé pour ce jalon, hors couverture requise.

## Audio : preuves séparées

- **Hors périphérique** : 32 streams float stéréo 48 kHz, 16 tours de préchauffage
  puis 64 tours instrumentés. Gains et mix de deux signaux binaires exacts :
  **5 244 928 échantillons**, **zéro allocation SDL** après préchauffage.
- **Périphérique factice** : one-shot consommé, boucle entretenue pendant 250 ms,
  gain source/général, mute exact ; deux voix simultanées donnent exactement
  `(1/4×1/2 + 1/2×1/4)×1/2 = 1/8` sur **2 048 échantillons**.
- **Périphérique réel Windows** : WASAPI, haut-parleurs Realtek, stéréo 48 kHz,
  tampon de 512 frames (**10,67 ms**). Vingt mesures entre enqueue et première
  contribution au postmix SDL avec le binaire exact de la CI : **min 0,5373 ms,
  médiane 2,8553 ms, p95 3,5424 ms, max 3,8275 ms**. Les valeurs brutes sont
  [archivées](validation/phase-5/checkpoint/local-windows-audio/result.json),
  avec le binaire et les sources identifiés par SHA dans la provenance locale.

Le callback de mesure n'existe que dans cet outil : scan borné, atomiques
lock-free, pas d'allocation ni d'attente ; retrait synchronisé avant destruction.
Le chemin de production proposé n'a aucun callback applicatif sur le fil audio.
Les hooks globaux d'allocation sont eux aussi uniquement de l'instrumentation.

La mesure réelle est **logicielle**, selon l'accord utilisateur : elle ne mesure
ni sortie acoustique ni latence de bout en bout. Le préremplissage de la future
file de deux blocs ajoute sa latence propre. L'oracle d'allocation actuel ne couvre
pas le driver, le resampling ni le chemin de voix complet ; ceux-ci restent au lot 2.
L'écoute de la cible complète reste un contrôle humain de fin de phase.

## Reproduction et CI historiques

Sur le commit historique ci-dessus, après provisionnement et `shader-toolchain`, lancer `content-spikes` avec le wrapper
Windows ou Linux ; mêmes arguments qu'en CI. `audio-latency` est une opération
locale explicite et refuse `GITHUB_ACTIONS=true`. Aucun accès au vrai périphérique
audio en CI. Les processus sont bornés à 60 s ; un device requis absent, un
erreur de validation GPU ou un résultat non exact fait échouer le job.
L'avertissement SDL sur WinPixEventRuntime absent n'est pas une erreur de
validation ; les marqueurs PIX ne sont pas requis, conformément à l'arbitrage existant.

La commande construit en Release avec warnings en erreurs, réutilise CPM/sccache
et le CLI installé, contrôle l'espace libre, écrit journaux/JSON/PNG/provenance sous
la racine CI. Le pipeline l'exécute avant les builds moteur ; workflows inchangés.
`check_shipping` rejette les deux cibles et leurs sources, avec tests de régression.
Coût des nouvelles étapes, caches chauds (secondes) :

| Runner | Configure | Build | Audio | Palette |
| --- | ---: | ---: | ---: | ---: |
| Windows | 11,328 | 32,032 | 2,390 | D3D12 1,828 + Vulkan 1,156 |
| Linux | 23,481 | 44,039 | 2,063 | lavapipe 0,213 |

Les durées complètes des jobs et la couverture sont conservées dans
l'[archive du point de contrôle](validation/phase-5/checkpoint/README.md).

Décisions acceptées depuis ce point de contrôle : [ADR-0012](adr/0012-animation-squelettale.md),
[ADR-0013](adr/0013-audio.md), [extensions par module et plan de tests](PHASE_5_TEST_PLAN.md).
La CI actuelle exécute les preuves intégrées de skinning, de mixage, de continuité
et de gameplay. `audio-latency` conserve son rôle local explicite, avec le
programme intégré `somnium_audio_output` décrit dans [AUDIO.md](AUDIO.md).
