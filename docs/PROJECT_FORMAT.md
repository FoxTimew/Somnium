<!-- Defines the project inputs shared by command-line tooling and CMake.
     Engine locations belong to invocation/local IDE state, never versioned metadata. -->
# Contrat de projet v1

Le manifeste `project.json` est relatif à son propre répertoire, indépendamment
du répertoire courant. Le validateur commun est `tools/projects/contract.py`.
Les objets refusent les champs inconnus et les clés JSON répétées. Les chemins
utilisent `/`, respectent la casse et désignent des fichiers existants dans le
projet ; `..`, chemins absolus, liens symboliques et jonctions sont refusés.
Espaces et caractères accentués sont admis dans les chemins et le nom affiché.

| Champ | Contrat |
| --- | --- |
| `schema` | Entier `1` |
| `id`, `executable` | Lettre initiale, puis lettres ASCII/chiffres/`_`/`-`, 63 caractères au plus ; noms Windows réservés refusés |
| `name` | Nom affiché non vide |
| `version` | `major.minor.patch`, suffixe de préversion facultatif |
| `assets_root` | Répertoire relatif au projet |
| `scene`, `input` | Fichiers JSON logiques relatifs à `assets_root` |
| `module` | `sources` : liste explicite de `.cpp` ; `include_dirs` : répertoires ; `entry` : `.cpp` de factory, distinct des sources |
| `tests` | Liste d'objets `name`, `sources`, `include_dirs` facultatif ; noms uniques |
| `fonts` | Liste non vide d'objets `id`, `source`, `charset`, `license` ; identifiants de sortie uniques |
| `shaders` | Substitutions facultatives sous forme de liste, avec `role`, `source`, `stage`, `entrypoint`, `include_dirs` |
| `export` | `assets` : liste explicite de chemins logiques incluant scène et mapping initiaux ; espaces `shaders/` et `fonts/` réservés aux produits hors ligne |

Les listes facultatives sont des tableaux vides, pas des champs implicites. Les
chemins de code, polices et HLSL sont relatifs au projet. Les rôles HLSL admis
sont `model.vertex`, `model.skinned`, `model.lambert`, `model.ambient`, `ui.vertex`
et `ui.fragment`. Les deux rôles de vertex utilisent `vertex`/`vsMain`, ainsi que
`model.skinned` ; les autres utilisent `fragment`/`psMain`. La validation du
manifeste précède la compilation et la vérification des signatures réfléchies.

`somnium.lock.json` contient `schema: 1`, `contract: 1` et `mode`. Sous
`examples/` du moteur fourni, `mode: "workspace"` n'a aucun SHA ; ailleurs,
`mode: "commit"` exige `sha`, le SHA complet de 40 caractères. Copier un exemple
hors dépôt ne transforme pas implicitement son verrou. Un écart de contrat ou
de SHA affiche attendu/fourni et refuse le build. Toute modification Git suivie
ou non suivie et non ignorée du moteur interdit le verrou externe ; elle produit
un avertissement pour un exemple interne. Une montée de version est explicite,
avec remplacement atomique du verrou : un échec conserve le précédent.

Vérification indépendante du build :

```text
python tools/projects/contract.py <projet>/project.json --engine <moteur>
python tools/projects/contract.py <projet>/project.json --engine <moteur> --upgrade-lock
```

Le chemin du moteur ne figure ni dans le manifeste ni dans le verrou. Les
presets locaux d'IDE et le descripteur généré appartiennent à l'état local ou au
build ; leur génération fait partie de la façade CMake et de la commande de projet.
