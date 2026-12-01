<!-- Décision acceptée de phase 6 : orchestration générique, décisions de jeu dans World.
     Les transitions transactionnelles réemploient les instantanés de scene. -->
# ADR-0016 — Pause, recommencement et services de partie

Date : 30 novembre 2026. Statut : **accepté**.

## Contexte

Les menus avancent pendant la pause, simulation et ambiance suspendues.
Rejouer restaure une partie neuve.

## Décision

- Deux hooks fixes : `applicationUpdate` traite UI/commandes à chaque pas
  d'application ; `fixedUpdate` exécute le gameplay seulement si la simulation
  tourne. Puis émission de l'interface depuis le World final du pas. Horloge
  d'application monotone pour input/rejeu, horloge de simulation suspendable ;
  durée de partie en pas dans World. Aucun contenu de jeu dans runtime.
- Le contexte expose des commandes bornées : pause/reprise, mémoriser le
  départ de partie, recommencer, quitter. Collecte puis application après le
  hook d'application et avant simulation ; commandes incompatibles = Result
  sans effet partiel. Contexte input actif au pas suivant (ADR-0015).
  Quitter soumet une frame acquise avant fermeture ; pas de mutation structurelle
  pendant un parcours World.
- Départ : le jeu passe Titre → Jeu, initialise ses composants, puis demande
  une unique capture avant le premier pas de simulation. Cet instantané
  canonique **et temporel** est la partie initiale (temps zéro, sans clé,
  portes fermées, écran Jeu). Aucune simulation à la frontière de
  capture/restauration. Rejouer restaure exactement cet état. Le hook
  `afterRestart` reçoit candidat, motif opaque et commandes différées pour
  choisir Titre/pause avant commit ; runtime ne connaît aucun écran. Départ
  immuable jusqu'à un nouveau chargement/Jouer de l'éditeur.
  `hasInitialSnapshot()` expose sa disponibilité ; retour Titre puis Jouer ne
  recapture pas la progression. Une scène Jeu/Pause ouverte pour édition capture
  son départ à sa première reprise. Cette révision porte l'ABI à **5**.
- Recommencement transactionnel : préparer World, références d'assets et
  ressources avant échange ; échec = World/voix/contextes inchangés. Succès :
  remplacer World, réconcilier par PersistentId, couper les anciennes voix et
  démarrer les nouvelles une fois. Gain/mute conservés, aucun pointeur d'entité.
  Rechargement du module migre aussi l'instantané initial ou refuse l'échange ;
  il ne recapture jamais la progression courante comme nouveau départ.
- Pause : aucune avance des TRS, lecteurs d'animation, temps de sources ni
  décisions de gameplay. À la frontière, précédent=courant pour l'extraction,
  alpha figé ; reprise sans rattrapage. Scène dessinée derrière le menu.
  Édition et minimisation suspendent tout,
  distinctement de la pause de partie ; Arrêter retrouve l'instantané d'édition.
- Audio : une réserve commune de 32 voix ; usage Gameplay/Interface attaché
  à la voix, sans bus ni mixeur supplémentaire. Pause délie ensemble les streams
  Gameplay (`SDL_UnbindAudioStreams`, SDL 3.4.18), sans Clear ni remplissage ;
  reprise les relie atomiquement au même device, queue et curseur conservés.
  Les voix Interface continuent avec l'horloge d'application. Aucun nouveau
  callback moteur ; une erreur de liaison laisse la simulation suspendue.
- Dupliquer : commande d'édition de sous-arbre transactionnelle via codecs,
  nouveaux PersistentId, parent externe conservé, références internes remappées
  par le résolveur commun, références externes conservées. Même ordre canonique
  de World ; undo/redo par instantanés existants. Aucun traitement de composant
  de game dans l'éditeur ; échec ne change ni pile ni demandes d'assets.

## Alternatives

Pause globale du device couperait les menus ; recréer les voix redémarrerait
l'ambiance ; pause du thread bloquerait l'UI ; recharger le fichier perdrait le
départ réellement joué. Aucun bus audio ni changement de scène ajouté.

## Conséquences

Services et UI disponibles en shipping, duplication réservée à iteration.
Chaque révision du contrat Gameplay incrémente la version ABI du module ; état
logique intégralement dans World.

Preuves : rejeu complet à démontrer au lot 3 ; tests CPU de pause/restauration, duplication réelle de porte avec undo/redo, migration du départ et mesure audio réelle couvrent le lot 2 (bilan CI et captures associés).
