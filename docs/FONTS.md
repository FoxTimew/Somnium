<!-- Contrat des produits de police et de leur validation hors ligne.
     Le runtime ne dépend d'aucune bibliothèque de rastérisation. -->
# Polices précalculées

`examples/courtyard/assets/fonts/noto/` contient Noto Sans 2.015, sa licence OFL 1.1, sa provenance
et le charset latin précomposé (127 caractères, dont les accents français,
œ/Œ et æ/Æ). Le SHA de la police est vérifié avant tout appel à stb_truetype.

`cmake/Fonts.cmake` lance `tools/fonts/build.py` au build. Celui-ci construit un
petit outil isolé avec les en-têtes stb/nlohmann du cache CPM, puis rastérise
quatre atlas indépendants à 32, 64, 96 et 128 pixels. Les dimensions sont
512×256, 1024×512, 1536×768 et 2048×1024, soit 3,75 Mio de couverture R8 au total.
Aucun atlas n'est agrandi. Arrondi des métriques et du crénage à l'entier le
plus proche ; contraction flottante désactivée pour la reproductibilité.

Les produits `font.json`, `atlas-{1,2,3,4}.r8` et `OFL.txt` sont sous
`<build>/projects/courtyard/bin/assets/fonts/noto/` dans le build du dépôt,
ou `<build>/bin/assets/fonts/noto/` pour le projet externe, jamais commités.
Les tests autonomes du moteur utilisent leur copie sous
`engine/runtime/tests/fixtures/fonts/noto/` et leurs produits sous
`<build>/bin/assets/fonts/noto/`. TTF, charset, provenance,
licence et sources du générateur sont des dépendances incrémentales explicites.
L'installation copie uniquement ces six produits ; l'outil et le TTF ne font
pas partie du moteur ni du paquet shipping.

Le manifeste v1 contient le SHA source, la taille de base, le charset trié et
les quatre échelles. Chaque échelle déclare dimensions, ascendant, hauteur de
ligne, rectangles/bearings/avances des glyphes et triplets de crénage triés.
Le loader vérifie types et bornes avant publication : 256 glyphes, 16 384 paires,
4 096 pixels par dimension, 4 Mio de JSON. Chaque échelle contient exactement
le charset déclaré. Chemins d'atlas canoniques relatifs au dossier du manifeste,
dimensions et taille binaire exactes ; erreurs contextualisées dans `Result`.

`AssetManager<Font>` partage les requêtes par chemin logique. `World` retient
fonts et images via `AssetContext` et les codecs ; snapshot/restauration utilisent
les mêmes chemins, avec rollback et libération au déchargement. Les emprunts
CPU restent courts. `Font::validateText` refuse UTF-8 invalide et glyphe absent,
y compris un accent décomposé ; aucun remplacement silencieux. Lookup et
validation réussie n'allouent pas.

CTest vérifie les SHA des quatre atlas et du manifeste contre `products.json`,
les données invalides, les générations de handles, les transactions de scène,
le build sans changement, chaque dépendance et la régénération d'un atlas absent.
La mise à jour des SHA attendus de la fixture moteur exige explicitement :

```sh
python tools/fonts/verify.py --products build/debug/bin/assets/fonts/noto --confirm-regeneration
```

Cette commande accompagne une modification intentionnelle de la police ou du
générateur ; elle ne corrige jamais une différence de rendu GPU.
