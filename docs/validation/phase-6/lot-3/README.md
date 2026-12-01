<!-- Preuves du premier jouable : contenu enregistré par l’éditeur et parcours shipping.
     Les images sont des relectures du moteur ; l’essai humain reste distinct. -->
# Phase 6 — Lot 3 : premier jouable

Branche `phase/6-premier-jouable`, [PR #10](https://github.com/FoxTimew/Somnium/pull/10).
Le niveau est désormais le scénario par défaut de tous les presets, shipping compris.
La [fiche de jeu](../../../PLAYTEST.md) est **validée par Matthieu le 1 décembre
2026** sur le contenu final `4d0c180` : clavier/souris 1080p complet, manette 720p
complet, passages rapides dans les deux autres combinaisons, puis lancement
shipping sans argument. Casque et Xbox Wireless Controller ; backend non précisé.
Les passages rapides ne sont pas assimilés à deux parcours complets supplémentaires.
L’[allègement CI accepté et les mesures de clôture](../closure/README.md) confirment
des jobs requis verts en 34 min 34 s (Windows) et 43 min 48 s (Linux), et le contrôle
manuel complet vert sur les deux OS.

## Contenu et preuve d’édition

Les 39 commandes de `assets/replays/build-playable.json` construisent les pièces,
ajoutent clé, verrou, sortie et session, puis enregistrent avec l’éditeur réel.
Le [rapport](authoring/result.json) contrôle chaque commande acceptée et l’égalité
des octets enregistrés avec le World canonique et `assets/scenes/playable.json`.
[Capture de l’éditeur](authoring/authored-level.png),
[preuve Linux/lavapipe](authoring-linux/result.json). Modèles et sons ajoutés
originaux CC0 ; générateurs et licences versionnés, binaires sous LFS.

`GameSession` v2 porte écrans, clé, sélection et temps ; KeyPickup et ExitTrigger
emploient des volumes AABB dans game et des références résolues par les codecs.
La porte reste bloquante jusqu’à la fin de sa rotation. L’instantané initial est
canonique et temporel ; Rejouer, Recommencer et Titre→Jouer le restaurent sans
recapturer la progression. L’ABI du module passe à 5 pour la disponibilité de ce
départ dans GameCommands. Aucun état de partie supplémentaire dans le moteur.

## Contrôles CPU et shipping

- Deux rejeux neutres, clavier/souris et manette, aux deux résolutions : refus
  sans clé, contact du mur, ramassage unique, invitation, temps et glyphes émis,
  pause sans avance ni sons Gameplay, sons Interface actifs, sortie conditionnée
  à la clé et à la porte ouverte, Rejouer et retour au titre exacts, Quitter.
- Le parcours termine en **922 pas simulés** (15,37 s, affichage `0:15`), pause
  exclue ; les **1 122 pas d’application** incluent les menus et le retour final.
  Aucune allocation sur le segment stabilisé instrumenté, ramassage compris.
- Codecs : aller-retour, références invalides et volumes malformés rejetés,
  édition/enregistrement, Arrêter/annulation, progression et départ conservés
  pendant un échange du vrai module. MSVC : [7 suites ciblées vertes](tests/context-tests.log) ;
  Linux : [4 suites ciblées vertes](tests/linux-cpu.log). Clang-tidy 18 vert sur
  les unités modifiées. La CI complète reste le contrôle de tous les presets.
- `check_shipping` exige UI, services, composants, police et manifeste installé,
  tout en refusant ImGui, iteration et outils. [Installation/binaire](tests/shipping-binary.log)
  et [fenêtre historique](tests/shipping-window.log) contrôlés. Les preuves de la
  cour sélectionnent scène et mapping explicitement ; leurs oracles sont inchangés.

Les rapports locaux portent `source_dirty: true`, car produits avant le commit du
lot, ainsi que l’empreinte du binaire. `SHA256SUMS.json` identifie les fichiers
archivés ; les jobs reproduisent les mêmes commandes depuis le commit poussé.
Les captures sont produites après encodage par le moteur, sans lecture du bureau
ni injection d’entrée système. L’audio des rejeux est factice ; la continuité sur
périphérique réel à la pause/reprise est mesurée dans le [lot 2](../lot-2/README.md).

La première [CI du lot](https://github.com/FoxTimew/Somnium/actions/runs/46641130445)
a détecté **33 allocations Linux, 35 Windows Debug au ramassage** en liaison statique. La sonde de
l’exécutable local en iteration ne couvre pas les allocations du moteur partagé.
Cause : `World::rebuildOrder()` effaçait puis recréait tous les nœuds de son index.
La correction conserve les entrées vivantes, retire les identités détruites et
actualise les positions sans allocation ; le test mesure désormais chaque pas
individuellement. Les deux allocations supplémentaires de MSVC Debug venaient
des proxys STL créés au déplacement des chaînes par la suppression compacte EnTT.
`Name` et `PersistentId` utilisent son trait de suppression sur place : aucun
déplacement de chaîne à la destruction, cases réutilisées aux créations suivantes.
Les tests scène contrôlent aussi reparentage et recyclage.
La vérification statique complète les premières mesures locales ; aucun seuil
n’est relâché et le ramassage reste dans la zone instrumentée.
Contrôles scène/gameplay : [Windows Debug](tests/windows-debug-order.log) 2/2,
[Windows shipping](tests/windows-shipping-order.log) 2/2 et
[Linux Debug](tests/linux-debug-order.log) 2/2 ; empreintes des sources dans
[la provenance](tests/order-provenance.json). L’empreinte ABI du moteur inclut
ces en-têtes et refuse donc un ancien module compilé avec l’autre politique
de stockage, sans changer les données de scène.

## Captures

Les images ci-dessous emploient le cadrage final : pitch initial et de reset
**0,75 rad** au lieu de 0,45, pour montrer le personnage entier au-dessus du mur
d'entrée. Seuls ces deux champs du nouveau niveau changent, via les mêmes
39 commandes et un enregistrement par l'éditeur réel. Aucun changement de yaw,
déplacement, temps du parcours, scène historique ou oracle analytique.
Le [rapport d'édition Windows](final-camera/authoring-windows/result.json) et
[celui de Linux](final-camera/authoring-linux/result.json) vérifient le fichier
canonique publié. Les premières captures, avant cette correction visuelle,
restent archivées dans `windows-direct3d12/`, `windows-vulkan/` et `linux-vulkan/`.

| État | D3D12 / Radeon | Vulkan / Radeon | Vulkan / lavapipe |
| --- | --- | --- | --- |
| Titre 720p | [image](final-camera/windows-direct3d12/keyboard-1280x720-title.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-title.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-title.png) |
| Porte verrouillée | [image](final-camera/windows-direct3d12/keyboard-1280x720-locked.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-locked.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-locked.png) |
| Invite de ramassage | [image](final-camera/windows-direct3d12/keyboard-1280x720-key-prompt.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-key-prompt.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-key-prompt.png) |
| Clé acquise | [image](final-camera/windows-direct3d12/keyboard-1280x720-inventory.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-inventory.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-inventory.png) |
| Pause 720p | [image](final-camera/windows-direct3d12/keyboard-1280x720-pause.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-pause.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-pause.png) |
| Fin 720p | [image](final-camera/windows-direct3d12/keyboard-1280x720-finished.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-finished.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-finished.png) |
| Fin 1080p/manette | [image](final-camera/windows-direct3d12/gamepad-1920x1080-finished.png) | [image](final-camera/windows-vulkan/gamepad-1920x1080-finished.png) | [image](final-camera/linux-vulkan/gamepad-1920x1080-finished.png) |
| Après Rejouer | [image](final-camera/windows-direct3d12/keyboard-1280x720-replayed.png) | [image](final-camera/windows-vulkan/keyboard-1280x720-replayed.png) | [image](final-camera/linux-vulkan/keyboard-1280x720-replayed.png) |

Rapports détaillés : [D3D12](final-camera/windows-direct3d12/result.json),
[Vulkan Radeon](final-camera/windows-vulkan/result.json), [lavapipe](final-camera/linux-vulkan/result.json).
Ils incluent Rejouer, Titre, Quitter,
extent, nombre de quads, témoins du titre et empreintes des images.
Les 13 images finales D3D12 et Vulkan/Radeon sont identiques octet pour octet.

Les binaires de cette vérification locale sont ceux de la CI `990e0e7`, sans
modification de code ; seule la scène existante a été mise à jour dans une copie
privée du paquet shipping. Provenances explicites :
[Windows](final-camera/windows-content-provenance.json),
[Linux](final-camera/linux-content-provenance.json). La CI du commit de clôture
reconstruit et prépare ce contenu normalement ; son résultat et la comparaison
avec ces captures sont consignés dans la PR et le résumé de fin de phase.

## CI et durées

Code du lot : `ce91d63`, puis correction d’allocations `990e0e7`.
[CI requise](https://github.com/FoxTimew/Somnium/actions/runs/46648366984) et
[profilage manuel](https://github.com/FoxTimew/Somnium/actions/runs/46649896605).
Le run de PR utilise le commit de fusion virtuel `ad9caa1` ; le profilage utilise
directement `990e0e7`, avec le même code moteur/jeu.

| Job | Durée GitHub, hors attente | Trois étapes internes les plus longues |
| --- | --- | --- |
| Windows requis | 42 min 31 s | captures shipping Vulkan 240,766 s ; captures shipping D3D12 239,938 s ; build profiling 232,953 s |
| Linux requis | 65 min 30 s | clang-tidy 1 252,540 s ; build ASan/UBSan 472,066 s ; build iteration 296,572 s |
| Windows iteration-profiling | 11 min 7 s | build 463,157 s ; tests 137,735 s ; configure 20,453 s |
| Linux iteration-profiling | 9 min 30 s | build 425,667 s ; tests 95,789 s ; configure 24,952 s |

Sources : [jobs requis, première tentative](ci/required-attempt-1-jobs.json),
[relance Windows et résultat global vert](ci/required-attempt-2-jobs.json),
[jobs manuels](ci/iteration-profiling-jobs.json), [mesures Linux](ci/linux-run.json),
[mesures Windows](ci/windows-run.json),
[profilage Windows](ci/windows-iteration-profiling-run.json) et
[profilage Linux](ci/linux-iteration-profiling-run.json).
Les mesures des scripts excluent le checkout ; les durées GitHub mesurent le job.

Windows et Linux : 44/44 CTest en debug/release/profiling, 43/43 en shipping, 51/51 en
iteration. [ASan/LSan/UBSan](ci/linux-sanitizers.log) : 49/49 tests hors fenêtre
et 2/2 fenêtrés, aucun diagnostic. Les deux jobs iteration-profiling passent
51/51 tests et exportent les zones Tracy des deux générations du jeu, avec
64 images de module retenues. Les rapports GPU et de rechargement sont dans `ci/`.

La première tentative Windows s’est arrêtée **avant** shipping : 11,94 Gio libres
pour le seuil de 12 Gio, après des tests verts. [Diagnostic](ci/windows-attempt-1-diagnostic.json)
et [journal](ci/windows-attempt-1-summary.log). Le propriétaire a libéré de l’espace ;
seul ce job a été relancé, avec succès. L’ADR-0006, le seuil et la protection du run actif restent
inchangés ; aucune preuve sous rétention n’a été supprimée.

Ce premier run Linux dépassait 50 minutes. À la clôture, le propriétaire a accepté
le profilage statique en manuel exigé aux points de contrôle et fins de phase,
ainsi que tidy limité aux unités touchées depuis main, via les depfiles, à chaque
push ; tidy complet reste exigé dans le job manuel. Les autres preuves restent
requises. Objectif inchangé : chaque job requis sous 50 minutes à cache chaud.
Le spike exploratoire est retiré, remplacé par les preuves intégrées. L’essai
humain et l’écoute finale sont validés selon la couverture détaillée en tête.
