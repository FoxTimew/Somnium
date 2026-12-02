Les fixtures sont générées explicitement par `python tools/assets/generate_fixtures.py --confirm-regeneration`.
`model.gltf` référence `mesh.bin` et `texture.png` ; `model.glb` embarque les mêmes données,
et `embedded.gltf` utilise des URI base64. Les fichiers binaires sont sous Git LFS.

Le mesh 0 contient deux primitives partageant un matériau (indices uint16 puis uint32).
Le mesh 1 contient une primitive sans matériau, avec le repli blanc. Les positions,
normales et UV sont entrelacés sur 32 octets. Le PNG 2×2 est rouge/vert puis bleu/blanc.
La hiérarchie applique une rotation de 90° autour de Z, une translation et une échelle :
la translation monde attendue du mesh 0 est `(1, 6, 3)`, sans conversion de repère.

`skin.gltf` / `skin.bin` : fixture originale CC0 de 85 articulations, produite par
`tools/assets/generate_skin_fixture.py --confirm-regeneration` (`--verify` en CI).
Quatre influences égales, indices 0/1/2/84, translations 0, t/4, t/2, 5t/4 :
la translation du quad est exactement t/2. Le transform du nœud mesh est
volontairement différent et doit être ignoré pour le skin. La preuve du personnage
charge séparément le véritable le personnage original de son propre répertoire d’assets.
L'échelle X de l'articulation 1 vaut 2 : la matrice mélangée vaut diag(1,25, 1, 1),
ce qui vérifie l'inverse-transposée des normales. Le second clip STEP donne à cette
articulation une échelle Z de −3 ; le mélange devient singulier et vérifie le repli
sur la normale de liaison. Géométrie, échelles et poses proviennent du JSON de preuve.
