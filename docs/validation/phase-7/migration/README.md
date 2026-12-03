<!-- Inventaire du déplacement de la cour ; les références ne sont pas régénérées.
     Les mesures de rendu restent rattachées à leurs commits et à leurs runners. -->
# Phase 7 — Point de contrôle des lots 1 et 2

Le moteur se construit seul ; la cour est consommée comme projet par la façade
publique et l'hôte générique. Ce bilan accompagne leur remise pour validation.

L’inventaire [avant déplacement](before.json) correspond à `394a4e8`.
L’inventaire [après déplacement](after.json) décrit `7632f7c` : **325 fichiers
contrôlés, dont 318 strictement identiques** après normalisation CRLF/LF des
textes. Les images, modèles, sons, données de référence, sondes et rejeux ne sont
pas recalibrés. Les huit noms de composants persistants `game.*` et tous les
noms/ordres d’actions, d’axes et de contextes restent identiques.

Les sept écarts de texte sont limités par une
[liste d’empreintes examinées](approved-path-changes.json) : trois oracles dont
seuls les chemins changent, trois provenances contenant les cinq SHA dépendants
explicitement autorisés, et le générateur du cube de la cour. Ce dernier lit
désormais le PNG original extrait dans les assets du projet au lieu d’importer
l’encodeur du moteur ; ses modèles générés restent identiques octet pour octet.
Les notices et le README des assets sont répartis selon leurs nouvelles racines.

La garde s’exécute dans les vérifications courtes de la CI et se reproduit ainsi :

```sh
python tools/projects/check_migration.py --engine . --project examples/courtyard --output .cache/migration.json
```

[Comparaison du nouvel hôte de composition](composition-host.json) : mêmes octets
RGBA que l’ancien hôte sur D3D12 et Vulkan. Les captures avec overlay contiennent
des mesures variables (FPS, compteurs, tailles de modules) ; leurs empreintes
complètes ne sont pas des références déterministes. Les images de référence
analytiques restent strictement inchangées, avec les mêmes seuils de comparaison.
Les captures shipping sans overlay sont comparées octet pour octet.

## Séparation du moteur et du projet

`SOMNIUM_BUILD_EXAMPLES=OFF` construit et teste le moteur seul (45 tests CPU).
Le module de la cour, ses composants, ses tests et ses données appartiennent à
`examples/courtyard`. Son code et ses tests C++ consomment uniquement l'API jeu ;
les scénarios de sessions, d'édition et d'échange utilisent l'hôte CPU générique.
Le scanner, les dépendances du compilateur et la garde de liaison vérifient
qu'aucun accès privé ou objet moteur n'entre dans le module de projet.

La [preuve Windows de façade](ci/windows/project-facade/result.json) et son
[équivalent Linux](ci/linux/project-facade/result.json) créent un projet hors du
dépôt, avec chemins de projet et utilisateur accentués. Elles construisent et
ouvrent iteration/shipping, utilisent directement les presets locaux d'IDE,
vérifient le build à vide, rechargent un include HLSL du projet et refusent un
layout incompatible. L'échec attendu est suivi d'un retour à l'artefact valide.
Les configurations qui ajoutent un lien privé ou une source non déclarée échouent.

La cour est également [copiée hors dépôt sous Windows](ci/windows/project-copy/result.json)
et [sous Linux](ci/linux/project-copy/result.json), puis son verrou workspace est
converti explicitement en SHA complet par `upgrade`. La commande publique la
construit et exécute ses tests CPU : **6/6 en iteration, 5/5 en shipping**.
La différence est la garde du module dynamique, absent de shipping. Le moteur
reste propre et inchangé ; aucun chemin moteur n'est ajouté aux sources copiées.

## Édition et rendu

| Backend | Ouverture, édition, enregistrement et réouverture | Duplication, annulation et rétablissement | Échange du vrai module |
| --- | --- | --- | --- |
| D3D12 / RX 6600M | [Validé](ci/windows/iteration-direct3d12/result.json) | Même rapport | [Validé](ci/windows/gameplay-direct3d12/result.json) |
| Vulkan / RX 6600M | [Validé](ci/windows/iteration-vulkan/result.json) | Même rapport | [Validé](ci/windows/gameplay-vulkan/result.json) |
| Vulkan / lavapipe | [Validé](ci/linux/iteration-vulkan/result.json) | Même rapport | [Validé](ci/linux/gameplay-vulkan/result.json) |

Les trois backends enregistrent la même scène canonique :
`3e1b93d5a2257b6fbf6881574d5f556dcc5a3192e2f8903e9152cd2f6710a919`.
La région témoin présente zéro pixel différent après Jouer/Arrêter et après
réouverture du fichier. La vraie porte dupliquée conserve ses références internes
vers le nouveau pivot et son enfant ; Annuler la retire, Rétablir retrouve
exactement le même état canonique et la même région rendue.

![Cour éditée et enregistrée sur D3D12](ci/windows/iteration-direct3d12/edited-saved.png)
![Cour réouverte sur Vulkan](ci/windows/iteration-vulkan/reloaded.png)
![Porte rétablie sur lavapipe](ci/linux/iteration-vulkan/door-redone.png)

Les inventaires [Windows](windows-images.json) et [Linux](linux-images.json)
comparent les captures à la CI précédant le déplacement : **177 PNG déterministes
identiques octet pour octet**, sur 231 images examinées. Les 54 captures
instrumentées ont des panneaux variables (FPS, compteurs, taille des modules et
état de défilement de l'inspecteur). Leurs SHA complets et rectangles de différences
sont conservés ; les 45 régions de scène déjà définies dans les preuves donnent
zéro pixel différent. Aucun masque ni seuil supplémentaire n'est introduit.
Les neuf autres captures instrumentées restent contrôlées par leurs preuves et
leur revue confirme des différences limitées aux panneaux de gauche : FPS,
compteurs de rendu et taille des fichiers du module. Leurs rectangles de
différences restent entre x=24..256 et y=74..398 ; ce constat ne devient pas
un nouveau masque de validation.

## Couverture et limites du point de contrôle

La [CI requise](https://github.com/FoxTimew/Somnium/actions/runs/47128755635) est
verte sur `5d94c7b` : **49 min 05 s Windows**, **48 min 07 s Linux**, checkout
compris. Les [mesures détaillées](METRICS.md) donnent les trois étapes les plus
longues et le taux de cache de chaque preset, y compris les projets externes.
Le budget est respecté sans retirer de preuve ; sa marge Windows reste de 55 s.
Les corrections d'outillage et les tentatives précédentes au-dessus du budget
sont consignées dans le [journal du préalable CI](../ci-budget/README.md).

Les jobs requis couvrent debug/release (47 tests CTest chacun), shipping (46),
iteration (54), tests de fenêtre compris, les preuves D5/cube/scène/skinning/interface,
les rejeux complets du premier jouable et les rechargements de shader/module.
Linux ajoute ASan/UBSan : 52 tests CPU et deux tests fenêtrés, sans diagnostic.
Les [journaux Windows](ci/windows/logs) et [Linux](ci/linux/logs) conservent les
comptes exacts. La garde shipping reste appliquée au graphe, au binaire et à
l'installation ; aucun ImGui ni outil d'édition n'est admis.
Les totaux CTest additionnent le lot `-tools` (deux contrats hors ligne isolés)
et le lot séquentiel ; aucun test audio, de fenêtre ou d'instantané n'est mis
en concurrence avec les contrats de polices et de shaders.

La [passe manuelle de jalon](https://github.com/FoxTimew/Somnium/actions/runs/47139438381)
est verte : **26 min 50 s Windows**, **30 min 58 s Linux**. Chaque OS passe
54 tests en iteration-profiling et 47 en profiling statique. Linux analyse les
138 sources/169 objets et variantes avec clang-tidy 18, sans diagnostic.
Les rapports Tracy [Windows](profiling/windows/gameplay-tracy/result.json) et
[Linux](profiling/linux/gameplay-tracy/result.json), accompagnés de leurs CSV,
contiennent `game.fixed_update` et `game.v2.fixed_update` après un échange réussi.
La [provenance du profilage](profiling/provenance.json) conserve aussi les SHA
et tailles des traces brutes gardées sur les runners sous rétention.

La mesure audio du vrai module de la cour est conservée sur les deux runners,
avec périphérique SDL factice : zéro underrun lors des échanges, restaurations,
Jouer/Arrêter et pause/reprise. Elle prouve les transactions et la continuité du
mixeur dans ces conditions, pas une nouvelle écoute physique. Aucun seuil audio
ni préremplissage n'a été changé pendant ce déplacement.

L'hôte CPU générique mesure aussi 200 captures et restaurations de la scène de
22 entités après 20 tours d'échauffement. En Debug, les p95 capture/restauration
sont **7,620 / 18,935 ms Windows** et **4,445 / 8,151 ms Linux** ; la pile de
16 états retient respectivement 552 432 et 556 032 octets. Les
[mesures Windows](ci/windows/snapshot-iteration.json) et
[Linux](ci/linux/snapshot-iteration.json) gardent médianes et maxima. Ce coût
reste payé par édition validée, jamais par frame ; aucune nouvelle limite de
temps n'est déduite de cette mesure sur le poste partagé.

En iteration-profiling optimisé, les p95 capture/restauration sont
**0,415 / 0,767 ms Windows** et **0,257 / 0,420 ms Linux**. Les mêmes 16 états
retiennent 552 176 / 556 032 octets ; les rapports
[Windows](profiling/windows/snapshot-iteration-profiling.json) et
[Linux](profiling/linux/snapshot-iteration-profiling.json) restent associés à
la passe manuelle du point de contrôle.

Les copies publiques de rapports remplacent les racines personnelles par des
marqueurs et normalisent leurs fins de ligne en LF ; [provenance](ci/provenance.json) conserve les empreintes des originaux
et des copies. Les images sont copiées sans modification. Les originaux et
l'ensemble des captures restent sous rétention sur les runners.

Ce point de contrôle s'arrête aux lots 1 et 2. L'export autonome, le passage
shipping Windows à `/MT`, les diagnostics natifs du lecteur et le parcours
complet du second projet depuis le guide appartiennent aux lots 3 et 4.
macOS n'est pas revalidé par ces deux jobs ; il reste manuel et non bloquant.
