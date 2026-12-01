<!-- Services de partie disponibles dans tous les presets, indépendants du contenu du jeu.
     Les opérations coûteuses se limitent aux frontières explicites de capture/restauration. -->
# Services de partie

`Gameplay::applicationUpdate` reçoit le pas d’application et collecte `GameCommands`.
L’input et le rejeu utilisent cette horloge monotone. `fixedUpdate` ne s’exécute que
pendant la simulation ; son tick est indépendant, suspendu par la pause et remis à
zéro au recommencement. Le jeu projette pause et contexte avec `serviceState(World)`.
Aucun écran, compteur de partie ou état de sélection n’appartient à runtime.

Le lot borné contient pause, contexte, capture du départ, recommencement (motif opaque)
et sortie. Requêtes identiques fusionnées ; contradictions et IDs invalides refusés
avant effet sur les services. Le jeu doit écrire dans World la même projection que
ses commandes. La sortie suit le chemin de fermeture normal : tout command buffer
acquis est soumis, même si la fenêtre n’a pas de texture de swapchain.

## Pause

La pause conserve TRS et horloges, copie courant vers précédent à sa frontière et
fixe l’interpolation à 1. Elle ne finalise pas un fondu arrivé à sa durée. Les menus
continuent à chaque pas d’application ; aucun temps de simulation ne s’accumule.
Édition, minimisation et gel de capture suspendent globalement le périphérique,
indépendamment de la pause de partie.

Les 32 voix partagent la même réserve. Leur usage `core::AudioUsage` vaut Gameplay
par défaut ou Interface pour les sons de menu non spatialisés. La pause délie les
streams Gameplay en une opération SDL ; files, curseurs et générations restent
intacts, sans remplissage pendant la suspension. Les voix Interface continuent.
La reprise relie atomiquement les streams ; un échec conserve la suspension.
Les réglages gain/mute restent ceux de l’application, hors World.

## Départ et recommencement

Le jeu initialise l’écran Jeu puis demande `captureInitial`, avant son premier
pas de simulation. `hasInitialSnapshot()` indique si ce départ existe déjà ;
le jeu ne conserve pas une seconde copie de ce fait dans ses composants.
Un retour Titre puis Jouer restaure le départ existant, sans recapture.
L’instantané canonique et temporel reste immuable jusqu’à un
nouveau chargement ou Jouer de l’éditeur. Capture et recommencement ne simulent
pas à leur frontière. Un échange de module migre aussi cet instantané ou refuse
l’échange ; il ne le remplace pas par une capture de la progression.

Runtime restaure un candidat avec ses demandes d’assets, appelle start et
`afterRestart(candidat,motif,commandes)`, valide puis prépare des ressources de
scène et d’interface séparées. Un échec de codec, d’asset, de start ou de préparation
rend la main à l’ancien jeu sans publier le candidat. Une fois préparé, World et
ressources sont échangés ; les voix de scène sont remplacées une fois, les demandes
Interface du pas conservées, le tick de simulation remis à zéro. Une perte du
périphérique pendant la publication reste une erreur de sortie explicite.

Le démarrage Jouer de l’éditeur réinitialise ces services et attend la frontière
d’input suivante ; Arrêter retrouve l’instantané d’édition indépendant. La pause
de partie ne change pas le mode Édition/Jeu.

## Preuves

Tests CPU : horloges séparées, gel temporel pendant 120 pas, fondu en frontière,
capture/restauration exacte, départ immuable, erreurs de restauration/start/ressources,
lots contradictoires, continuité des files audio et sons Interface. Le test de module
vérifie la migration du départ et la neutralisation du clic tenu. Le test de sortie
audio mesure suspension/reprise et underruns avec le périphérique factice en CI et
le vrai périphérique par `tools/ci/* audio-latency --preset iteration` en local.
