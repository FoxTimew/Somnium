<!-- Le projet cour consomme la façade publique, en place ou après copie hors dépôt.
     Ses fichiers versionnés ne mémorisent jamais l'emplacement du moteur. -->
# Cour : projet d'exemple Somnium

Personnage animé, clé, portes, sortie et interface du premier jouable. Le code,
les données originales CC0, les mappings et les attentes de tests appartiennent
à ce projet. Les noms persistants `game.*` sont conservés sans migration de scène.
[Licences des données](assets/LICENSES.md).

Depuis un terminal avec la chaîne épinglée, remplacer `<moteur>` par son chemin :

```text
python <moteur>/tools/projects/somnium.py build . --engine <moteur> --preset iteration
python <moteur>/tools/projects/somnium.py test . --engine <moteur> --preset iteration
python <moteur>/tools/projects/somnium.py open . --engine <moteur> --preset iteration -- --mode edit
```

Le bootstrap shadercross doit déjà être installé ; `--shadercross` sélectionne
son CLI. Les presets locaux de l'IDE sont générés et ignorés par Git. Sans
`--mode edit`, le titre du jeu s'ouvre. `shipping` produit le lecteur `Somnium`
avec les ressources déclarées ; son export autonome appartient au lot suivant.

Copier le projet hors du moteur puis appeler explicitement
`python <moteur>/tools/projects/somnium.py upgrade . --engine <moteur>` convertit
le verrou workspace en verrou au SHA complet. Le moteur fourni doit être propre.
Les mêmes commandes build/test fonctionnent ensuite sans modifier ce CMake.

Les tests CPU couvrent déplacements, collisions, portes, animation, audio,
interface, partie, codecs et transactions d'édition/module via l'hôte de test
public. Les tests de mécanismes du moteur utilisent leurs propres fixtures.
Les générateurs sous `tools/assets` vérifient les sources sans réécriture avec
`--verify` ; la régénération reste explicite. Les scripts de présentation sous
`tests/` sont lancés par l'API d'outil `tools/projects/proof_script.py` du moteur.
