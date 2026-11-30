<!-- Décision de phase 5 : séparer décisions déterministes et sortie SDL.
     La mesure de latence est logicielle, selon l'accord explicite de l'utilisateur. -->
# ADR-0013 — Voix audio et sortie SDL

Date : 29 novembre 2026. Statut : **accepté**.

## Contexte

Portes, pas et ambiance exigent des décisions déterministes séparées du mixage.
Le [spike](../PHASE_5_SPIKES.md) distingue oracle exact et mesure sur device réel.

## Décision

- **Frontière** : audio dépend de core/assets, possède SDL audio, seul à inclure
  ses en-têtes ; Engine le détruit avant platform. Assets décode RIFF/WAVE PCM
  tag 1, entier little-endian 8/16/24/32 bits mono/stéréo en float CPU ; extensible,
  compressé/float refusés explicitement. Aucune dépendance supplémentaire ni SDL dans assets.
- **Voix** : 32 slots à génération, un SDL_AudioStream précréé par voix, liés
  à un device logique. Fil principal : sélection, curseurs, boucle, spatialisation,
  remplissage ; SDL : conversion finale, mixage et sortie sur son fil.
  Dépassement = Result d'échec, aucun vol implicite. Assets retenus pendant la
  consommation ; gain/mute au device, gain de source au stream.
  Durées/réutilisations logiques déterminées au pas fixe, indépendamment du device ;
  réutiliser un slot purge la queue résiduelle de l'ancienne génération.
- **Tampons** : WAV convertis hors chemin chaud au format stéréo float 48 kHz.
  Blocs de 1 024 frames, deux blocs/voix (42,67 ms), streams/tableaux préchauffés,
  aucun agrandissement stabilisé. Retard : silence et compteur d'underrun,
  rattrapage borné. Calibration de 20 échanges réels avec historique complet :
  p95 Debug Windows **813,85 ms**, Linux **248,03 ms**, après accélération du SHA-256.
  Préremplissage commun = `min(2 × max(p95 Windows, p95 Linux), 2 000 ms)` =
  **1,628 s** (78 130 frames) ; plafond explicite
  du retard spatial, **250 ms avant transaction de scène**. File normale inchangée. Les tests
  mesurent échange/rollback, restauration et Jouer/Arrêter, puis le retour à la file normale.
  Le device peut utiliser une autre fréquence.
- **Position** : source spatiale mono, stéréo réservée aux sons non spatiaux.
  Atténuation linéaire entre min/max ; pan = projection de la direction vers
  la source sur la droite de l'auditeur, bornée [-1,1]. Gains `(1-pan)/2`,
  `(1+pan)/2` appliqués au remplissage. Résolveur CPU sans SDL/GPU.
- **État et jeu** : AudioSource/AudioListener en scene, codecs par chemin logique,
  paramètres/temps logique au pas fixe dans World ; curseur de file SDL dérivé,
  distinct. Gain général/mute : réglages d’application du service audio possédé
  par runtime, modifiables dans debug_ui et par `--gain`/`--mute`, jamais dans
  World, JSON, instantanés ou annulation ; aucune modification du statut sauvegardé.
  Seul le gain par source reste un composant.
  Service ponctuel neutre dans GameContext. Jeu : sons et pas selon
  phase de marche, déduplication par tick/identité. Aucun pointeur d'entité durable.
  Édition muette ; Arrêter coupe les voix. Audio survit à l'échange de module :
  réconciliation par PersistentId/source, voix conservées, boucle non redémarrée.
  Minimisation : device suspendu avec la simulation, mêmes voix à la restauration.
- **Synchronisation** : aucun callback applicatif en production ; les APIs SDL
  verrouillent leurs streams. Callback postmix des tests uniquement : scan borné,
  atomiques lock-free, aucune allocation/attente, retrait synchronisé avant
  destruction du contexte ; aucun état global mutable dans le moteur.

## Alternatives

Mixeur moteur : état partagé ou duplication de SDL ; miniaudio/compression :
hors besoin ; voix sans borne : allocations imprévisibles.

## Conséquences

Audio livré en shipping, panneaux de diagnostic exclus. La latence rapportée
est envoi → postmix SDL ; durée du tampon séparée, aucune mesure acoustique.
Le remplissage anticipé ajoute sa propre latence ; sa [calibration](../validation/phase-5/prefill/README.md)
est recontrôlée en CI. Écoute humaine validée : 8/8, casque, direct3d12.

Preuves : Metal/audio macOS hors couverture requise.
