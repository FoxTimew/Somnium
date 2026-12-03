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
la mise en cache de ces compilations. La première correction (`72ed62c`) retire
les PCH sur les deux OS ; le passage suivant révèle que le mode direct Clang
continue à hacher les chemins des en-têtes générés. La sonde SDL release/shipping
donne deux misses en mode direct et un miss/un hit en prétraitement complet,
à contenu prétraité identique. Linux retient donc PCH désactivés et
`SCCACHE_DIRECT=false`.

La sonde d'invalidation révèle aussi que MSVC conserve l'ancien chemin généré
dans les sorties `/showIncludes` d'un objet réutilisé. Windows garde ses PCH et
isole par build les seules unités avec includes générés ; les autres gardent
leurs hits entre builds. Un test prouve les deux cas et modifie l'en-tête généré
du second build pour vérifier sa recompilation. Aucun diagnostic n'est affaibli.
Le serveur sccache reste actif entre les preuves longues
(`SCCACHE_IDLE_TIMEOUT=0`) et chaque build archive ses compteurs bruts.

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

## Politique complète : mesures à cache chaud

Sources moteur inchangées (`72ed62c`, uniquement outils/mesures différents du
cadrage). Répertoires neufs ; quatre compilateurs par runner. Windows conserve
son cache des unités ordinaires déjà alimenté ; PCH et unités générées isolées
restent volontairement recompilés. Linux a d'abord alimenté les nouvelles clés
dans `phase7-cache-prime`, puis recommencé dans `phase7-cache-warm`.

| OS | Preset | Build (s) | Hits/requêtes | Taux | Non cachables |
| --- | --- | ---: | ---: | ---: | ---: |
| windows | debug | 94.078 | 94/397 | 23.68 % | 267 |
| windows | iteration | 213.656 | 71/446 | 15.92 % | 242 |
| windows | release | 108.672 | 94/397 | 23.68 % | 267 |
| windows | shipping | 106.578 | 87/386 | 22.54 % | 267 |
| linux | asan-ubsan | 115.698 | 431/448 | 96.21 % | 0 |
| linux | debug | 51.260 | 383/399 | 95.99 % | 0 |
| linux | iteration | 56.971 | 431/448 | 96.21 % | 0 |
| linux | release | 45.385 | 383/399 | 95.99 % | 0 |
| linux | shipping | 51.143 | 372/388 | 95.88 % | 0 |

Les mesures brutes distinguent [première CI](first-ci), [alimentation](prime)
et [cache chaud Linux](warm/linux), avec [empreintes](after-provenance.json).
Le [contrôle de dépendances](header-dependencies/provenance.json) prouve le hit
des unités ordinaires sur les deux OS et la recompilation d'un en-tête généré
modifié dans le nouveau build. Les compteurs ne masquent pas les PCH MSVC.

La première CI (`72ed62c`) est verte : Windows **34 min 37 s**, Linux
**25 min 28 s** côté GitHub (scripts : 2042,093 / 1519,389 s), avec les mêmes
preuves et ASan/UBSan. Elle précède le second correctif de prétraitement et de
dépendances : elle ne démontre pas à elle seule son gain. Une partie de sa fin
Windows a coïncidé avec l'alimentation du nouveau cache Linux ; la mesure finale
de pipeline doit être faite sans cette activité supplémentaire.

## CI après correction complète

[Run requis 46741859193](https://github.com/FoxTimew/Somnium/actions/runs/46741859193),
commit `4c78aee` : deux runners verts, toutes preuves conservées, ASan/UBSan vert.
Aucun autre build local n'a tourné pendant cette mesure. Les outils du spike
n'étaient pas encore dans ce push. Tidy incrémental sélectionne zéro unité
(changement d'outillage), donc cette durée ne représente pas un changement de
tous les en-têtes moteur. Le tidy complet reste exigé au point de contrôle.

| OS | Script complet (s) | Trois étapes les plus longues |
| --- | ---: | --- |
| windows | 2147.390 | `build-iteration` 245.734 s ; `playable-shipping-direct3d12` 239.562 s ; `playable-shipping-vulkan` 239.438 s |
| linux | 1383.662 | `playable-shipping-vulkan` 221.026 s ; `test-iteration` 122.182 s ; `build-asan-ubsan` 121.679 s |

Les compteurs et durées exacts par preset sont dans [final-ci](final-ci).
Ces copies publiques anonymisent les chemins locaux ; leur provenance conserve
les SHA256 originaux et publiés. Les originaux restent sur les runners sous rétention.
Durées des jobs GitHub, checkout compris : **36 min 23 s Windows** et
**23 min 11 s Linux** (20:48:43–21:25:06 / 20:48:43–21:11:54 UTC).
Le budget de 50 minutes porte sur le job requis, y compris les futures preuves
de projet ; il sera contrôlé de nouveau après ajout du spike.

## Décodage des captures — 3 décembre 2026

L'inventaire avant/après a identifié un coût de l'outil de preuve : le lecteur
PNG calculait tous les prédicteurs, dont Paeth, même pour les lignes sans filtre
produites par le moteur. Ces lignes sont désormais copiées à l'identique ; CRC,
format, dimensions, autres filtres et critères de comparaison restent inchangés.
Un test indépendant mêle une ligne sans filtre et une ligne Up, avec débordement
de canal et d'alpha, pour vérifier la dépendance à la ligne précédente.

[Mesure locale Windows](png-reader.json), trois lectures alternées par image,
sur les captures shipping du run `47083826441-1` ; médianes :

| Extent | Avant (s) | Après (s) |
| --- | ---: | ---: |
| 960×540 | 1,280 | 0,0042 |
| 1280×720 | 2,265 | 0,0063 |
| 1920×1080 | 4,995 | 0,0141 |

Tous les octets RGBA décodés sont identiques. L'inventaire de 154 PNG produit
exactement le même rapport avec les deux lecteurs ; les oracles cube, scène et
skinning sont vérifiés sans modifier leurs références ni leurs provenances.
Cette micro-mesure ne remplace pas la durée du pipeline complet et ne retire
aucune preuve du job requis.

## Chemins longs Windows — 3 décembre 2026

La preuve IDE du projet externe a exposé une recompilation à vide de deux
objets. Avec Ninja 1.11.1.3, `ninja -d explain` déclarait absent un en-tête
existant : son chemin relatif joint au répertoire de build atteignait 270
caractères avant normalisation. Ninja 1.13.2 corrige cette recherche ; il est
désormais épinglé sur les deux runners. Le probe natif couvre un chemin long
accentué, une modification d'en-tête et un build sans modification : il échoue
avec l'ancienne version et passe avec la nouvelle. La preuve IDE complète
contrôle également les dates des objets après son second build.

[CI du correctif](https://github.com/FoxTimew/Somnium/actions/runs/47083826441) :
scripts Windows 3 069,922 s et Linux 2 446,287 s. Le changement de version
initialise de nouvelles clés de cache : les 51 min 10 s Windows ne constituent
pas une validation du budget à cache chaud. Ce run précède le déplacement final
de la cour et l'optimisation du lecteur PNG ; leurs mesures sont publiées avec
le point de contrôle intermédiaire.

La première tentative Linux a échoué sur un underrun pendant un échange de
module de 1 870,900 ms, alors que Windows compilait le moteur. Le même binaire,
mesuré sans compilation concurrente, donne un p95 de 287,232 ms et aucun
underrun. La reprise complète du job Linux réussit ensuite en 40 min 46 s.
Cela indique une sensibilité à la charge du poste partagé ; aucun seuil audio,
préremplissage, test ou critère de succès n'a été changé pour cette reprise.

## Tests CPU du projet copié — 3 décembre 2026

Le [run 47107537130](https://github.com/FoxTimew/Somnium/actions/runs/47107537130)
est vert, mais son job Windows dure **50 min 04 s**, au-dessus du budget ;
Linux dure **48 min 47 s**. Les scripts seuls durent respectivement 2 973,032 s
et 2 933,577 s ; l'écart de quelques secondes entre horloges Linux/GitHub reste
visible dans les mesures et n'est pas corrigé artificiellement.

La preuve de cour copiée lance désormais ses tests CPU indépendants avec les
workers de `--jobs`. Les scénarios modifient seulement leur dossier de rapports ;
les autres tests lisent leurs sources et métadonnées. Aucun test audio temps réel,
GPU ou fenêtré n'entre dans ce lot parallèle. Sur les mêmes binaires Windows,
les [11 tests conservés](project-copy-parallel.json) passent : iteration
56,39 → 51,84 s, shipping 7,94 → 4,40 s. Cette comparaison locale unique ne
garantit pas le budget global ; le bilan intermédiaire publie les durées des
jobs après cette correction.

Le [run suivant 47118783338](https://github.com/FoxTimew/Somnium/actions/runs/47118783338)
reste vert : Windows **50 min 14 s**, Linux **47 min 48 s** côté GitHub.
Le projet copié gagne du temps, mais la variation d'autres étapes absorbe ce
gain ; les scripts seuls sont à 2 982,828 / 2 902,079 s. Le budget Windows
n'est donc toujours pas validé par cette tentative.

Les deux contrats hors ligne de polices et de shaders utilisent des arbres
temporaires uniques et ne sollicitent aucun périphérique SDL. Ils sont désormais
regroupés dans un lot CTest à deux workers au plus, avant tous les tests restants
qui restent séquentiels (audio et instantanés compris). La
[mesure et le contrôle de partition](offline-contracts-parallel.json) conservent
les mêmes ensembles de 47/47/46/54 tests : deux tests dans le lot outils et
45/45/44/52 dans l'autre, sans intersection ni omission. La paire passe en
19,13 s localement ; ses durées successives dans la CI précédente totalisaient
34,98 s. Cette micro-mesure, faite sous une charge différente, est distincte du
budget de la nouvelle passe complète publiée dans le bilan intermédiaire.

La [passe complète 47128755635](https://github.com/FoxTimew/Somnium/actions/runs/47128755635)
valide enfin le budget avec toutes les preuves : **49 min 05 s Windows** et
**48 min 07 s Linux**, checkout compris (scripts : 2 912,891 / 2 890,866 s).
Le [bilan des lots 1 et 2](../migration/METRICS.md) conserve les trois étapes
les plus longues et les compteurs par preset. La marge Windows reste courte ;
le budget devra être mesuré de nouveau après les preuves d'export des lots 3/4.
