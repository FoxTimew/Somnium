<!-- Contrats de l’interface immédiate et des preuves de phase 6.
     Les écrans complets du premier jouable sont livrés au lot 3. -->
# Interface de jeu et composition

L’interface de jeu existe dans tous les presets. `ui` dépend de core/input/assets,
game le reçoit par runtime, renderer ne reçoit que `core::QuadList` et des bindings
neutres. Aucun ImGui, SDL ou handle GPU dans le jeu ou le module ui.

## Émission et état

`Gameplay::emitInterface(const World&, ui::Context&) const` décrit panneaux,
images, labels et boutons depuis World. Les hooks de services portent l’ABI à 5.
`applicationUpdate` reçoit l’extent pour employer les mêmes rectangles au hit-test,
même quand la simulation et son `fixedUpdate` sont suspendus.
Runtime réémet après les pas fixes ou un changement d’extent ; la liste précédente
reste utilisable entre deux pas. Émission et rendu ne modifient aucun état de jeu.

`GameSession` conserve écran, police, sélection, bouton armé, époque d’annulation
et répétition. Son codec utilise les lecteurs vérifiés, dont `readUnsigned64`
pour préserver exactement l’époque sans passage par un flottant. Snapshot,
Arrêter et échange du module reconstruisent cet état ; les polices sont demandées
par chemin logique via World, avec rollback et libération comme les modèles.
Les IDs neutres de texture et la liste de quads sont dérivés, jamais sérialisés.

Le scénario par défaut est `scenes/playable.json` : Titre (Jouer/Quitter), HUD
(clé, temps et invitation contextuelle), Pause (Reprendre/Recommencer/Titre), Fin
(temps/Rejouer/Titre). `input/playable.json` v2 sépare Menu/Game. Le titre isolé
`scenes/title.json` et son mapping v1 restent une preuve historique explicite.
`GameSession` v2 sérialise aussi le temps, l’inventaire et les sons ; v1 migre avec
ces données initiales. Les [services](GAME_SERVICES.md) capturent le départ avant
simulation et restaurent exactement cette valeur après Rejouer. Les chaînes
statiques et les chiffres du temps sont vérifiés contre le charset en CI.

## Layout, interaction et bornes

Référence 960×540, minimum imposé à la fenêtre. Échelle entière
`min(4,max(1,floor(min(width/960,height/540))))`. Neuf ancres sur l’extent réel,
piles explicites, rectangles/marges multipliés par l’échelle. Rectangles en
pixels entiers semi-ouverts ; le clipping conserve la correspondance des texels.
Polices [Noto précalculées](FONTS.md) aux quatre tailles natives, glyphes toujours
pixel pour pixel, nearest sans mipmaps. UTF-8 Latin précomposé et charset vérifiés ;
un glyphe absent échoue explicitement. Les chaînes de game viennent d’un catalogue
unique couvert par un test contre le charset et les métriques réellement générées.

La navigation suit l’ordre déclaré, boucle entre premier et dernier et répète
après 18 pas, puis tous les 6 pas. Le pointeur neutre inclut position, présence
et extent ; les transitions conservent leur position et époque d’annulation.
Survol mobile, pression puis relâchement sur le même bouton ; le dernier bouton
déclaré gagne en cas de superposition. Perte de focus/capture ImGui invalide
l’armement même si pression et relâchement arrivent au cours du même pas.
Une interaction refusée ne modifie pas le ControlState fourni par le jeu.

Bornes centralisées : 4 096 quads, 64 boutons, 32 bindings d’image résidents
(le texel blanc et les quatre atlas d’une police comptent dans cette réserve).
Listes, cache et buffers sont préalloués ; dépassement = Result. `UiImageId`
contient index et génération, vérifiés avant une passe. Runtime réconcilie les
leases avant l’enregistrement ; aucun chargement ni upload implicite par draw.

## Composition

Au démarrage, UiRenderer vérifie RGBA16F comme cible échantillonnable et effectue
un probe réel de mélange d’un pixel ; erreur explicite hors tolérance de 1/255.
La scène est dessinée dans une cible RGBA16F linéaire à l’extent acquis, avec D32.
Le paramètre de sortie de chaque shader de scène choisit l’ancien encodage ou la
sortie linéaire bornée, sans dupliquer les sources. La passe UI recharge la couleur,
sans profondeur/culling, et prémultiplie une fois sa sortie : ONE,
ONE_MINUS_SRC_ALPHA, ADD, alpha compris. Images couleur décodées sRGB,
couverture de glyphes R8 linéaire.

Un blit SDL vers SDR_LINEAR encode une fois la composition ; debug_ui conserve
son pipeline et dessine ensuite. Captures après cette étape, copie inchangée vers
la swapchain, puis relecture par transfer buffer. Redimensionnement : recréation
couleur/profondeur et réémission ; texture NULL : aucun rendu, attente d’événements.
Les shaders UI participent au reload iteration : remplacement atomique valide,
rollback d’artefact invalide, diagnostic « redémarrage requis » si layout incompatible.

D5/cube/scène/skinning gardent leur ancien chemin d’encodage pour préserver les
preuves. Seuls les SHA HLSL concernés ont changé dans les provenances du cube et
de la scène, avec accord explicite. Unification des chemins, échelle fractionnaire
et DPI restent reportés.

## Exécution et preuves

Après build, l'hôte de la cour ouvre le premier jouable ; `--width` et `--height`
fixent la taille initiale. Shipping possède son niveau dans sa racine unique.
Le titre isolé se choisit explicitement et garde sa preuve historique :

```sh
python tools/projects/proof_script.py examples/courtyard/tests/presentation/title.py --executable build/shipping/projects/courtyard/bin/Somnium --backend vulkan --shipping --gpu-debug off --output .cache/title
python tools/gpu/run_ui.py --executable build/debug/bin/somnium_ui_offscreen --backend vulkan --output .cache/ui
python tools/gpu/run_game_ui.py --executable build/debug/projects/courtyard/bin/courtyard_composition_proof --backend vulkan --assets examples/courtyard/assets --scenario examples/courtyard/tests/composition.json --min-quads 25 --output .cache/game-ui
```

Ajouter `.exe` sous Windows. Les wrappers `tools/ci/windows.ps1` et
`tools/ci/linux.sh` proposent `gpu`, `captures`, `title-captures`,
`playable-authoring` et `playable-captures`, avec
`--preset`, `--backend`, `--run-id` identiques en local/CI. Ils règlent les couches
natives et lavapipe. Windows exige la RX 6600M ; aucun repli silencieux.

La référence analytique UI est composée par script depuis le même atlas : exact
aux pixels entiers, tolérance d’un niveau par canal uniquement sur le masque
fractionnaire versionné, zéro violation admise. Trois extents : 960×540 et
1280×720 à 1×, 1920×1080 à 2×. Géométrie, PNG et masques sous
`engine/renderer/tests/reference/ui/`, provenance et tests de mutation de l’oracle ;
régénération uniquement par
`python tools/gpu/ui_reference.py --products build/debug/bin/assets/fonts/noto --confirm-regeneration`.

La preuve `courtyard_composition_proof` charge le vrai titre et mesure 120 frames
stabilisées game→ui→runtime→renderer, avec texte de temps/compteur variable.
Le compteur C++ new doit rester à zéro ; sous Windows l’hôte est Debug statique
pour intercepter tout ce chemin. Le coût compare scène directe, scène+résolution,
puis scène+UI+résolution, 60 lots alternés de huit frames avec relecture commune
amortie. Ce sont des temps de rendu hors écran par frame, sans VSYNC ni timestamps GPU ; les mesures
optimisées séparées ne remplacent pas les preuves Debug avec validation native.

`check_shipping` exige UI, code du titre, codec, shaders et produits de police,
et continue de refuser ImGui/debug_ui, iteration, baker, TTF et compilateurs.
Les captures shipping vérifient dimensions, absence d’ImGui, quads et témoins
visuels du titre/bouton. [Plan de tests](PHASE_6_TEST_PLAN.md) et
[preuves du lot 1](validation/phase-6/lot-1/README.md).
