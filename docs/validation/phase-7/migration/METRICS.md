<!-- Mesures brutes archivées, avec les durées GitHub distinctes des scripts. -->
# Durées et cache des lots 1 et 2

Le poste Windows et WSL partagent la même machine. Quatre workers de build par
runner, sur 16 processeurs logiques ; aucun autre build local pendant ces passes.
Les durées GitHub incluent le checkout. Les compteurs de cache séparent les
requêtes réellement cachables des PCH MSVC qui ne le sont pas.

## Pipeline requis

[Exécution GitHub](https://github.com/FoxTimew/Somnium/actions/runs/47128755635) — commit `5d94c7b7e7e320ec2a4af0dc7aaaa823a9ef852a`.

| Job | Résultat | Durée GitHub | Durée du script | Trois étapes les plus longues |
| --- | --- | ---: | ---: | --- |
| windows | validé | 49 min 05.00 s | 48 min 32.89 s | `project-copy` 407.781 s ; `project-facade` 306.109 s ; `project-spike` 207.484 s |
| linux | validé | 48 min 07.00 s | 48 min 10.87 s | `tidy-changed` 715.601 s ; `project-facade` 356.711 s ; `project-copy` 212.151 s |

### Cache windows

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| debug | 110.656 | 101/404 | 25.00 % | 73.72 % | 267 |
| engine-only | 114.859 | 72/410 | 17.56 % | 42.86 % | 242 |
| iteration | 106.000 | 0/42 | 0.00 % | 0.00 % | 0 |
| release | 102.266 | 101/404 | 25.00 % | 73.72 % | 267 |
| shipping | 103.688 | 94/393 | 23.92 % | 74.60 % | 267 |

Projet externe : `project-facade`.

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration | 143.422 | 0/0 | n/a | n/a | 0 |
| shipping | 124.984 | 0/0 | n/a | n/a | 0 |

Projet externe : `project-copy`.

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration | 183.625 | 0/0 | n/a | n/a | 0 |
| shipping | 159.016 | 0/0 | n/a | n/a | 0 |

### Cache linux

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| asan-ubsan | 127.462 | 437/454 | 96.26 % | 96.26 % | 0 |
| debug | 58.486 | 389/406 | 95.81 % | 95.81 % | 0 |
| engine-only | 36.786 | 401/412 | 97.33 % | 97.33 % | 0 |
| iteration | 33.714 | 36/42 | 85.71 % | 85.71 % | 0 |
| release | 77.734 | 389/406 | 95.81 % | 95.81 % | 0 |
| shipping | 60.503 | 378/395 | 95.70 % | 95.70 % | 0 |

Projet externe : `project-facade`.

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration | 65.630 | 360/361 | 99.72 % | 99.72 % | 0 |
| shipping | 70.775 | 335/336 | 99.70 % | 99.70 % | 0 |

Projet externe : `project-copy`.

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration | 79.159 | 385/391 | 98.47 % | 98.47 % | 0 |
| shipping | 99.315 | 343/349 | 98.28 % | 98.28 % | 0 |

Cette passe manuelle alimente de nouvelles clés de profilage après la
migration et le changement de Ninja ; elle reconstruit aussi les outils
Tracy absents de cette clé. Elle ne représente donc pas une mesure de
pipeline requis à cache chaud. Les compteurs ci-dessous gardent ces misses.

## Profilage et tidy complet exigés au point de contrôle

[Exécution GitHub](https://github.com/FoxTimew/Somnium/actions/runs/47139438381) — commit `5d94c7b7e7e320ec2a4af0dc7aaaa823a9ef852a`.

| Job | Résultat | Durée GitHub | Durée du script | Trois étapes les plus longues |
| --- | --- | ---: | ---: | --- |
| windows | validé | 26 min 50.00 s | 26 min 17.69 s | `tracy-tools-build` 440.781 s ; `build-iteration-profiling` 411.938 s ; `build-profiling` 288.641 s |
| linux | validé | 30 min 58.00 s | 30 min 55.20 s | `tidy-full` 747.270 s ; `build-iteration-profiling` 488.098 s ; `build-profiling` 240.562 s |

### Cache windows

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration-profiling | 411.938 | 0/453 | 0.00 % | 0.00 % | 242 |
| profiling | 288.641 | 15/405 | 3.70 % | 10.87 % | 267 |

### Cache linux

| Preset/étape | Build (s) | Hits/requêtes | Hits/toutes requêtes | Hits/cachables | Non cachables |
| --- | ---: | ---: | ---: | ---: | ---: |
| iteration-profiling | 488.098 | 18/455 | 3.96 % | 3.96 % | 0 |
| profiling | 240.562 | 18/407 | 4.42 % | 4.42 % | 0 |

Sous Windows, les projets externes aux chemins accentués compilent sans
sccache : le défaut de dépendances MSVC décrit dans CI_RUNNER.md impose ce
contournement ciblé. « n/a » désigne cette absence de requêtes, pas un taux nul.
Le moteur reste caché sur les chemins CI ordinaires. `engine-only` et
`iteration` distinguent la première construction sans exemple de son extension
incrémentale avec la cour ; ils ne sont pas deux builds complets comparables.

Les mesures de sources déplacées incluent une analyse tidy complète : le graphe
de dépendances de main ne décrit pas les anciens en-têtes supprimés. Aucune
unité ni preuve n’est exclue pour atteindre le budget.
