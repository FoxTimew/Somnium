<!-- Mesures du préalable de phase 7, séparées des preuves fonctionnelles.
     Les compteurs bruts permettent de distinguer cache et parallélisme. -->
# Budget CI — préalable de phase 7

Mesuré le 1 décembre 2026 sur `fed1e47` (cadrage seul), sources propres.
[CI de référence](https://github.com/FoxTimew/Somnium/actions/runs/46720108095) :
Windows **36 min 06 s**, Linux **27 min 01 s**, toutes preuves conservées,
ASan/UBSan vert. Ce push documentaire sélectionne **zéro unité pour tidy** :
la différence avec les 45 min 22 s de main n'est pas un gain de compilation.

## Cache avant correction

Répertoires neufs, cache persistant déjà alimenté par cette CI, PCH actifs,
deux compilateurs par OS. Relevés par preset dans une passe sans les preuves
GPU : `measure_compilation.py --pch on --jobs 2`. Les durées ci-dessous sont
celles du build seul ; configuration et garde shipping figurent dans run.json.
Le taux affiché couvre **toutes** les requêtes, y compris les non cachables.

| OS | Preset | Build (s) | Hits/requêtes | Taux | Non cachables |
| --- | --- | ---: | ---: | ---: | ---: |
| windows | debug | 115.188 | 94/397 | 23.68 % | 267 |
| windows | iteration | 141.281 | 158/446 | 35.43 % | 242 |
| windows | release | 122.547 | 94/397 | 23.68 % | 267 |
| windows | shipping | 135.922 | 87/386 | 22.54 % | 267 |
| linux | asan-ubsan | 207.188 | 153/449 | 34.08 % | 0 |
| linux | debug | 105.188 | 113/400 | 28.25 % | 0 |
| linux | iteration | 137.041 | 153/449 | 34.08 % | 0 |
| linux | release | 128.564 | 113/400 | 28.25 % | 0 |
| linux | shipping | 115.867 | 102/389 | 26.22 % | 0 |

Sous MSVC, les motifs `/Fp` et `/Yc` viennent des PCH de SDL ; ils interdisent
la mise en cache de ces compilations. Sous Clang, le PCH lié au chemin de build
éphémère empêche sa réutilisation entre runs. Correction dans le pilote CI :
`CMAKE_DISABLE_PRECOMPILE_HEADERS=ON`. Aucun drapeau du moteur ni niveau de
diagnostic n'est affaibli. Le serveur sccache reste actif entre les preuves
longues (`SCCACHE_IDLE_TIMEOUT=0`) et chaque build archive ses compteurs bruts.

## Parallélisme

Ryzen 7 5800H : 8 cœurs / 16 threads, RAM Windows 13,85 Gio ; WSL voit
16 CPU et 6,7 Gio de RAM, swap 2 Gio. Deux runners sur la même machine.
Huit unités Debug réelles, cache contourné, sorties isolées, ordre 2/3/4 puis
4/3/2 ; les deux OS exécutent la mesure simultanément.

| Processus par OS | Windows, deux passes (s) | Linux, deux passes (s) |
| --- | --- | --- |
| 2 | 19,218 / 18,516 | 22,171 / 18,944 |
| 3 | 14,875 / 15,312 | 17,719 / 15,394 |
| 4 | 12,563 / 12,422 | 16,038 / 14,212 |

Choix : **4 compilateurs par runner**, sans modifier la mémoire ni les réglages
de la machine. Ce microbenchmark est reproductible via
`tools/ci/benchmark_compilation.py` ; il ne prédit pas la durée de tidy,
des tests ou des captures. Les durées de jobs restent la mesure de sortie.

Les rapports bruts et leurs SHA sont dans [before](before/provenance.json).
Le premier passage corrigé peut remplir de nouvelles entrées sans PCH ; le
contrôle à cache chaud doit être distingué de cette initialisation.
