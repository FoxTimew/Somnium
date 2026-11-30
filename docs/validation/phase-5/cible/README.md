<!-- Archive les preuves intégrées de la cible animée et sonore.
     Les captures moteur et décisions CPU ne valent pas validation d'écoute physique. -->
# Phase 5 — Cible animée et sonore

Le commit `7b784ce8ee896ee9e81d4c3b6361805f4cc1de7a` ajoute les sons du jeu,
l'orientation progressive et leurs codecs. La
[CI intégrée](https://github.com/FoxTimew/Somnium/actions/runs/46339152242)
teste le merge de PR `5fb519c7caa9175962a8ed97b811926ab4123b76`, arbre propre.
Les manifestes d'archive conservent les empreintes originales et archivées :
seules les fins de ligne des textes sont normalisées, jamais les PNG.
La conversion Git des rapports JSON et journaux de phase 5 est désactivée ;
les empreintes d'archive sont également vérifiées sur les blobs indexés. Les
journaux du lot 1 retrouvent ainsi leurs octets archivés sans changer la provenance.

| CI requise | Job complet | Script pipeline |
| --- | ---: | ---: |
| Windows / Radeon | **19 min 03 s**, vert | 1 119,188 s |
| Linux / lavapipe | **29 min 55 s**, vert | 1 796,781 s |

Debug/release/profiling : 36/36 tests ; shipping : 35/35 ; iteration : 43/43.
Clang-tidy Linux : 706,662 s. ASan/LSan/UBSan Linux est vert. Les deux jobs
restent sous l'objectif de 60 minutes à cache chaud. Rapports, résumés et
journaux sont conservés dans `windows/` et `linux/`.

## Décisions et données du jeu

Character v3 conserve vitesse de référence de marche, durée du fondu,
vitesse angulaire, phase de contact et son de pas. Door v3 conserve son son
d'ouverture. Les chemins, gains et distances passent par les codecs vérifiés ;
les versions antérieures migrent explicitement, sons désactivés. Le personnage
reste le modèle original à sept articulations ; `idle` et `walk` sont résolus
par nom au démarrage. Les trois WAV mono originaux CC0 sont sous LFS.

Les tests CPU de game utilisent un World de fixture et un enregistreur du
service neutre, sans device, fenêtre ni GPU. Ils vérifient cadence et phase,
franchissements multiples, silence contre un mur, glissement, Interact à portée
une seule fois, rotation sur l'arc court à vitesse bornée, codecs/migrations et
restauration en plein fondu avec même suite d'événements. Le rejeu à 60 Hz et
celui à pas exactement représentable sont distincts. Après préchauffage,
128 pas avec sons ne font aucune allocation C++.

Le contrôle local Windows couvre **24 cas et 6 749 assertions** de gameplay.
Les tests d'éditeur ajoutent création d'une AudioSource, édition de gain,
Annuler/Rétablir, enregistrement/rechargement, refus transactionnel d'un WAV
manquant et équilibrage des demandes d'assets. Le package shipping exige les
WAV référencés et échoue sans eux, sans repli vers le dépôt.

## Continuité de sortie

Le test intégré avec device SDL factice mesure les opérations séparément,
après retour à la file normale. Tous les résultats ci-dessous ont **zéro
underrun et zéro frame silencieuse** pendant l'opération :

| Opération Debug | Windows | Linux |
| --- | ---: | ---: |
| Échange du module | 1 477,90 ms | 409,13 ms |
| Rollback du module | 1 557,25 ms | 412,49 ms |
| Restauration de World | 20,75 ms | 9,54 ms |
| Arrêter/restaurer avant coupure | 14,76 ms | 6,01 ms |

Ces mesures historiques utilisaient un préremplissage de 4 s pour le module et 250 ms pour la
scène. La file normale reste à 42,67 ms. L'échange conserve la voix ; Arrêter
la coupe volontairement, Édition reste muette. Les paramètres spatiaux déjà
préparés peuvent rester audibles jusqu'à quatre secondes après l'échange ;
gain général et coupure agissent immédiatement au device. Les mesures initiales
et la justification sont dans les [preuves audio](../audio/README.md).
La [calibration de clôture](../prefill/README.md) remplace la borne du module
par deux fois le p95 de référence, plafonné à **2 s**, avec vingt échanges réels
et les contrôles de continuité sur chaque OS.

## Captures produites par le moteur

La séquence d'édition crée une source d'ambiance, change son gain, annule,
rétablit, enregistre, joue, arrête puis recharge le fichier. Les comparaisons
de la région scène après Arrêter et rechargement donnent **zéro pixel différent**.
Le fichier enregistré et les instantanés canoniques concordent. Le panneau
d'application reste distinct de l'AudioSource sélectionnée.

![Source audio éditée, D3D12](windows/iteration-direct3d12/edited-saved.png)

![Source audio éditée, Vulkan Radeon](windows/iteration-vulkan/edited-saved.png)

![Marche et panneau audio, D3D12](windows/animation-direct3d12/walk.png)

![Porte ouverte, Vulkan Radeon](windows/presentation-vulkan/door-open.png)

Les dossiers conservent aussi repos/retour au repos, déplacement, mur,
inspecteur et échange de gameplay dans un même processus. Ce sont des
relectures GPU de la frame composée, sans pixels du bureau ni injection système.
Les rapports D5, cube, scène, skinning et rechargement des shaders restent
archivés séparément ; aucune référence analytique antérieure n'a été régénérée.

Les huit essais de la [fiche d'écoute](../../../AUDIO_LISTENING.md) sont **validés
par l'utilisateur le 30 novembre 2026**, au **casque**, backend **direct3d12** :
porte, pas, mur/glissement, continuité au rechargement, panoramique, atténuation,
gain/coupure et Arrêter/Jouer. Ce résultat est une écoute physique, distincte
des preuves CPU, du postmix factice et des mesures logicielles sur WASAPI.

## Connexion de la preuve Tracy

Le [premier contrôle manuel](https://github.com/FoxTimew/Somnium/actions/runs/46339929805)
a passé ses 43 tests `iteration-profiling` Windows, puis échoué avant l'échange :
« Tracy collector did not connect », collecteur déconnecté pendant le handshake.
Son échec et la fin du test profiling Linux sont horodatés à une seconde d'écart.
Une connexion à un autre client sur localhost:8086 est la cause probable ;
aucune erreur de gameplay ni critère assoupli n'en découle.

La preuve utilise désormais un port explicite par OS, contrôlé libre avant
lancement, partagé entre `capture -p` et `TRACY_PORT` du seul hôte. Les tests
d'outillage couvrent port occupé, séparation Windows/WSL et environnement parent
inchangé. La répétition locale avec le binaire CI identique sur le port 43270
réussit : zones des deux générations et 64 images retenues. Les traces/logs et
hashes sont dans [tracy-windows-isolation](tracy-windows-isolation/provenance.json).
Les résultats des relances CI de clôture sont consignés dans la
[PR de phase](https://github.com/FoxTimew/Somnium/pull/9).
