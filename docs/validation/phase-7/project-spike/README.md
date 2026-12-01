<!-- Mesures du spike externe ; les chemins des copies publiques sont anonymisés.
     Le protocole et ses limites sont séparés de la future preuve d'export graphique. -->
# Projet externe — preuves du point de contrôle

Protocole, tableau de temps et difficultés : [PROJECT_SPIKE](../../../PROJECT_SPIKE.md).
Le run local `phase7-project-no-launcher` valide les quatre cas sur Windows et
Linux : sources/installation CMake déplacée, shipping/iteration, même projet.
Le moteur épinglé est `4c78aeee8b6f80ff3ad5fc084e338a96b94df4c1` ; ses fichiers
de production restent identiques à main. Les empreintes avant/après sont dans
chaque `result.json`, avec celles du projet et le résultat déterministe commun.

Compilateurs : MSVC 19.51.36260.0 et Clang 18.1.3 ; Python 3.12.12,
CMake 3.31.6, Ninja paquet 1.11.1.3, versions/recettes sous `tools/ci/toolchain.json`.
Les launchers C et C++ sont vides dans chacun des huit CMakeCache vérifiés lors
de l'archivage. Aucun hit sccache n'entre dans ces mesures ; CPM et shadercross
étaient déjà installés. Quatre processus par OS sur le même poste, runs simultanés.

- [Windows](windows/result.json), [Linux](linux/result.json) : temps par étape,
  hashes et résultats ; `run.json` contient le contexte du lanceur.
- Journaux configure/build/install/run et imports hôte/module conservés ; les
  journaux `*-dependencies.log` enregistrent les chemins réellement utilisés par
  les consommateurs installés après déplacement du préfixe.
- [Provenance](provenance.json) : SHA256 des originaux (`raw_files`), des copies
  publiées (`files`) et des sources du spike. Les chemins locaux sont remplacés
  par `<ENGINE>`, `<WORKSPACE>` et `<CI_ROOT>`, les séparateurs normalisés ; les
  originaux restent sur les runners pendant leur rétention. Les builds sont jetables.

Le spike est aussi une étape obligatoire des jobs CI Windows/Linux de la branche.
Son rapport par run est sous `runs/<id>/project-spike`, résumé dans le job et
GITHUB_STEP_SUMMARY. Le bilan conversationnel donne le lien du run de remise.
La preuve reste CPU : ni édition graphique ni export du futur lecteur ne sont
revendiqués à ce point de contrôle.
