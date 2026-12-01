<!-- Preuves du premier jouable : contenu enregistré par l’éditeur et parcours shipping.
     Les images sont des relectures du moteur ; l’essai humain reste distinct. -->
# Phase 6 — Lot 3 : premier jouable

Branche `phase/6-premier-jouable`, [PR #10](https://github.com/FoxTimew/Somnium/pull/10).
Le niveau est désormais le scénario par défaut de tous les presets, shipping compris.
La [fiche de jeu](../../../PLAYTEST.md) reste à valider par Matthieu : clavier/souris
puis manette, chacun en 1280×720 et 1920×1080, puis shipping sans aucun argument.

## Contenu et preuve d’édition

Les 39 commandes de `assets/replays/build-playable.json` construisent les pièces,
ajoutent clé, verrou, sortie et session, puis enregistrent avec l’éditeur réel.
Le [rapport](authoring/result.json) contrôle chaque commande acceptée et l’égalité
des octets enregistrés avec le World canonique et `assets/scenes/playable.json`.
[Capture de l’éditeur](authoring/authored-level.png). Modèles et sons ajoutés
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

| État | D3D12 / Radeon | Vulkan / Radeon |
| --- | --- | --- |
| Titre 720p | [image](windows-direct3d12/keyboard-1280x720-title.png) | [image](windows-vulkan/keyboard-1280x720-title.png) |
| Porte verrouillée | [image](windows-direct3d12/keyboard-1280x720-locked.png) | [image](windows-vulkan/keyboard-1280x720-locked.png) |
| Invite de ramassage | [image](windows-direct3d12/keyboard-1280x720-key-prompt.png) | [image](windows-vulkan/keyboard-1280x720-key-prompt.png) |
| Clé acquise | [image](windows-direct3d12/keyboard-1280x720-inventory.png) | [image](windows-vulkan/keyboard-1280x720-inventory.png) |
| Pause 720p | [image](windows-direct3d12/keyboard-1280x720-pause.png) | [image](windows-vulkan/keyboard-1280x720-pause.png) |
| Fin 720p | [image](windows-direct3d12/keyboard-1280x720-finished.png) | [image](windows-vulkan/keyboard-1280x720-finished.png) |
| Fin 1080p/manette | [image](windows-direct3d12/gamepad-1920x1080-finished.png) | [image](windows-vulkan/gamepad-1920x1080-finished.png) |

Rapports détaillés : [D3D12](windows-direct3d12/result.json),
[Vulkan](windows-vulkan/result.json). Ils incluent Rejouer, Titre, Quitter,
extent, nombre de quads, témoins du titre et empreintes des images.

## CI et durées

Le bilan de CI du lot est complété après l’exécution du commit, avec la durée
de chaque job et ses trois étapes internes les plus longues. Aucune preuve
requise n’est déplacée sans accord ; iteration-profiling reste manuel exigé
à la clôture. L’essai humain et l’écoute finale ne sont pas déclarés validés.
