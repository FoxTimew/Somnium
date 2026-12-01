<!-- Plan accepté et suivi des preuves de phase 6.
     Le checkpoint du lot 1 est validé ; les lots 2 et 3 sont autorisés. -->
# Phase 6 — Plan de tests et extensions

Les ADR [0014](adr/0014-interface-jeu-texte.md),
[0015](adr/0015-contextes-input.md) et [0016](adr/0016-services-partie.md)
sont **acceptés**, avec les précisions du 30 novembre 2026. Le point de contrôle du lot 1 est validé ; poursuite autorisée jusqu’à la clôture.
Exception de provenance validée : actualiser uniquement les SHA des sources HLSL
concernées dans les preuves existantes ; images, géométries, sondes et générateurs
restent strictement inchangés.

## Extensions par module

| Module | Extension du plan | Contrat / garde |
| --- | --- | --- |
| core | QuadList passive, UiImageId à génération, bornes UI ; événement pointeur absolu et extent logique | Aucun état de widget, aucune dépendance de module |
| platform | Fenêtre minimale 960×540 ; position absolue, présence/focus et extent ; rejeu | SDL confiné ; pas d'injection OS |
| input | Mapping v2, ContextId, activation en frontière de pas, état physique indépendant, barrière de neutralité | Une source/destination par contexte, aucun nom résolu dans la boucle |
| assets | FontAsset (atlas, charset, métriques, crénage), loader vérifié, références d'images | CPU immuable, ByteReader, handles/états, sources/cuits identiques |
| ui (nouveau) | Labels/panneaux/images/boutons, layout, hit-test et navigation ; émission neutre préallouée | core/input/assets ; données logiques fournies par game, aucun SDL/renderer/GPU/debug_ui |
| gpu | État blend par cible, texture R8 de couverture, cible RGBA16F échantillonnable et blit de résolution | ONE/ONE_MINUS_SRC_ALPHA, ADD ; défaut opaque inchangé |
| renderer | Cache images UI, quad buffers, passe 2D, table UiImageId→texture ; scène+UI en RGBA16F puis blit sRGB | core/gpu uniquement ; ne voit ni ui, ni assets/scene/audio |
| scene | Demandes de fonts/images par AssetContext et contexte des codecs ; WorldSnapshot et remappage transactionnel réutilisés | Handles et leases CPU, aucune dépendance ui/renderer ni règle de jeu |
| audio | Pause sélective de voix, conservation queue/cursor, usage à deux valeurs | Même réserve de 32 ; aucun bus, même thread principal et sortie SDL |
| runtime | Orchestration ui/renderer/assets, deux horloges/hooks, commandes de partie, snapshot initial, duplication d'édition | Aucun écran/objectif/caméra ; services réconciliés par PersistentId |
| game | État de partie sérialisé, menus, clé/verrou/sortie AABB, durée en pas, sons UI/ramassage | Tous les choix dans World ; aucune dépendance renderer/gpu/SDL |
| debug_ui | Contexte input affiché, Dupliquer sous-arbre et résultat transactionnel | Iteration seulement pour édition ; absent de shipping |
| sandbox/tools | Rejeu pointeur étendu, captures shipping, génération offline des polices, fiche de jeu | Outils exclus des binaires shipping ; spike retiré en clôture |

Allowlist du lot 1 : ui PUBLIC core/input/assets, runtime PUBLIC ui pour le contrat
Gameplay, game transitivement ui ; renderer reste core/gpu. Scanner : imports
ui depuis renderer, gpu depuis game/ui et ImGui depuis ui explicitement refusés.
`core::QuadList` ne contient que des valeurs et identités neutres ; runtime
attribue UiImageId, traduit FontAsset en vues empruntées et prépare la table de
textures du renderer. Réutiliser un slot invalide la génération ; un binding
manquant fait échouer la préparation avant enregistrement GPU.
Les chemins de fonts/images sont choisis par le jeu et sérialisés par ses
codecs, comme les modèles/sons ; World retient les demandes via AssetContext.
UI emprunte les métriques seulement pendant l'émission, la QuadList ne garde
aucun pointeur d'asset. Échec de scène/font : rollback des demandes ; déchargement
équilibré, caches GPU dérivés réconciliés par runtime.

## Lot 1 — UI, puis point de contrôle intermédiaire

Implémentation et preuves détaillées : [bilan du lot 1](validation/phase-6/lot-1/README.md).
Le contrat Gameplay porte désormais l'ABI à 5 après les trois lots. UI, polices,
liste passive, composition, titre, codecs et captures sont présents dans tous les
presets ; contextes, pause/restart/quit, duplication et contenu complet sont
livrés par les lots 2 et 3 décrits ci-dessous.

1. **Polices/assets** : SHA source, OFL, charset exhaustif, glyphe absent, UTF-8
   tronqué/surrogates/overlong, caractère hors charset, métriques non finies,
   atlas tronqué, rectangle hors atlas, doublons, limite de glyphes/kerning ;
   charge/release équilibrés, identité logique stable, Failed contextualisé.
   Générateur reproductible Windows/Linux ; comparer SHA atlas/métriques, pas
   seulement l'image. Source et licence versionnées, produits offline sous la
   racine d'assets compilés, aucun TTF ouvert à l'exécution. Atlas/métriques
   générés séparément pour les échelles 1, 2, 3 et 4 (police 32×échelle, aucun
   agrandissement), sous le build par commande incrémentale dépendant du TTF, charset
   et baker, puis installés sous assets/fonts avec la licence ; aucun cuiseur
   général introduit. Le loader vérifie les références relatives à cette racine.
2. **Layout CPU** : ancres sur extent réel et piles, référence 960×540,
   échelle min(4,max(1,floor(min(w/960,h/540)))), glyphes pixel pour pixel ;
   rectangles/marges multipliés, échelles 1–4 et borne 4, minimum de fenêtre ;
   caractères accentués et paire AV,
   ordre de superposition stable, rectangles semi-ouverts, zones vides/clippées.
   Textes longs et limites (4 096 quads, 64 boutons, 32 images) : Result, aucune
   troncature silencieuse. Allocation mesurée après préchauffage sur le vrai
   chemin game→ui→runtime→renderer, y compris textes de temps/compteurs.
3. **Interaction CPU** : clavier/manette, ordre explicite, premier/dernier,
   répétition en pas, survol sous superposition, pression puis relâchement
   même bouton, sortie/rentrée, perte de focus annulant clic, changement
   extent et coordonnées de rejeu (DPI/fractionnaire reportés). Sélection/armement/restauration détenus
   par World, aucun état mutable caché dans ui.
4. **GPU** : images de référence et manifeste texte sous
   `engine/renderer/tests/reference/`, PNG LFS, provenance du générateur/font/
   atlas/shaders. Une référence commune par extent/format, jamais par backend.
   Scène de fond analytique, glyphes, images couleur sRGB, alpha nul/unitaire/
   fractionnaire, recouvrement, ordre, échelles 1 et 2 : 960×540, 1920×1080 ;
   1280×720 reste à 1 et prouve les ancrages réels. Témoins opaques exacts ;
   chaque canal hors masque fractionnaire exact, dans le masque écart ≤1,
   zéro pixel hors contrat. Masque dérivé exclusivement de la composition CPU.
   Référence indépendante, composition en linéaire avec quantification half
   après chaque draw, puis encodage sRGB unique ;
   ne jamais prendre la relecture GPU comme référence. Mutation d'un témoin,
   alpha non prémultiplié, ordre inversé et double encodage doivent échouer.
   Un paramètre de passe dans la source unique de chaque shader de scène
   choisit l’encodage et borne la sortie scène linéaire à [0,1] avant UI,
   comme le faisait sa cible UNORM ; une intensité >1 ne devient pas une
   fonctionnalité HDR implicite. Tester ambient+Lambert >1, sans modifier les
   références des anciennes preuves analytiques (seuls les SHA HLSL concernés
   sont actualisés dans leurs provenances) ; défaut ancien
   conservé. Vérifier au démarrage RGBA16F couleur+mélange avec erreur explicite.
   Documenter la dette des deux chemins d’encodage à unifier ultérieurement.
   Reload des shaders UI : remplacement valide atomique, shader invalide
   conservant les anciennes ressources, layout incompatible diagnostiqué
   « redémarrage requis » ; vérification conjointe avec la composition RGBA16F.
5. **Intégration** : écran Titre visible en sandbox statique/iteration/shipping,
   capture moteur après encodage scène+UI(+debug en développement), resize/minimisation,
   aucune fenêtre d'outil dans shipping. Au point de contrôle : preuves sur
   D3D12/Vulkan Radeon et Vulkan lavapipe, captures, durées des jobs, ASan et
   iteration-profiling manuel. Captures shipping 960×540, 1280×720, 1920×1080 ;
   coût en temps de frame de la composition et comparaison debug_ui avant/après.
   Test CI de toutes les chaînes affichées de game contre le charset déclaré.
   Toute révision de Gameplay incrémente la version ABI. Le checkpoint intermédiaire est validé.

## Lot 2 — Contextes et services

1. Mapping v1→v2 explicite, noms/IDs stables, conflit dans un contexte refusé,
   réutilisation entre contextes permise, contextes inconnus et double demande
   contradictoire refusés ; activation exactement après un pas, avant le suivant.
2. Press/release dans le même pas, bascule avec touche tenue, stick hors deadzone,
   gâchette, molette et mouvement delta ; libération sortante unique, aucune
   activation entrante avant neutralité, retour neutre puis nouvelle pression
   conservée. Plusieurs pas de rattrapage, aucun pas, focus/capture ImGui,
   déconnexion, restauration/module, rejeu absolu : aucune transition perdue
   ou répétée. Les événements survenus après la commande restent consommés
   dans leur ordre physique ; seul l'état antérieur à la bascule est bloqué.
3. Pause pendant mouvement/fondu/son : état de simulation canonique et temporel
   identique après 120 pas d'application, horloges de jeu figées, input/UI et
   son Interface continuent. Présentation figée sans oscillation d'alpha,
   reprise sans saut ni rattrapage. Tester pause au premier/dernier pas d'un
   rattrapage, minimisation et modes Édition/Jouer/Arrêter imbriqués.
   Après start/restauration/échange, game reprojette pause et contexte depuis
   son état dans World avant simulation ; le runtime n'inspecte aucun composant
   de game et ne garde aucune seconde vérité sur l'écran courant.
4. Audio dummy et mixage hors périphérique : queue Gameplay/cursor inchangés
   pendant pause, voix Interface consommée ; reprise même sample, pas de
   redémarrage de boucle ni underrun, 32 voix au total, allocation stabilisée
   nulle. Injection d'échec de rebind conserve état suspendu. Écoute réelle
   couvre pause/reprise avec ambiance et menu audibles selon leur usage.
5. Départ capturé **après** initialisation écran Jeu, **avant** simulation ;
   snapshot initial et celui de l'éditeur distincts. Restart restaure canonical
   et temporal byte à byte, temps zéro, aucun pas simulé à cette frontière,
   ressources/voix réconciliées une fois, gain/mute inchangés. Asset Failed ou
   codec invalide : ancien World, demandes et voix inchangés. Échange module
   conserve ou migre le départ ; migration impossible refuse l'échange.
   `afterRestart` reçoit le motif opaque de la commande, agit sur le candidat
   avant commit, ses commandes restant différées ; échec sans effet externe.
   Rejouer ne modifie rien ;
   Titre change l'écran et demande la pause. Le runtime n'interprète jamais
   ce motif ; aucun état d'écran en attente hors de World à la fin du pas.
   Nouvelles signatures Gameplay couvertes par la révision/empreinte ABI :
   anciens modules refusés, aucune réutilisation silencieuse de la vtable.
6. Dupliquer pivot+porte : nouvelles identités, mêmes valeurs/ordre canonique,
   parent externe conservé ; référence interne porte→pivot remappée, référence
   externe conservée, pas de traitement particulier des codecs game. Échec
   sans effet sur World/assets/pile ; undo/redo exact, nouvelle édition coupe
   redo, round-trip fichier, preuve par rejeu d'édition et capture moteur.
7. Quitter demandé sans frame/pendant frame/minimisé : arrêt propre ; toujours
   soumettre une frame acquise, libérations différées et arrêt audio équilibré.

## Lot 3 — Premier jouable et clôture

- Niveau créé/enregistré par édition sous `assets/scenes/`, quelques pièces,
  clé, porte verrouillée, sortie ; modèles et sons originaux/CC0, licences
  consignées. Composants de game sérialisés par lecteurs vérifiés, pas d'ID
  EnTT/handle dans les fichiers, aucun état de partie hors World.
- Rejeu CPU déterministe complet Titre→Jouer→clé→porte→sortie→Fin→Rejouer,
  avec checkpoints World et QuadList ; porte refusée sans clé, pickup unique,
  Interact hors portée sans effet, sortie avant objectif refusée, temps en pas.
  Rejouer identique au snapshot initial (canonique et temporel), sélection
  initiale, horloges/déduplication audio remises à zéro ; pas OS monotone.
- Rejeux clavier/souris et manette, navigation et pause à chaque écran ; shipping
  exécute le même parcours et capture chaque écran via readback moteur sur les
  trois backends requis. Son UI/pickup déclenché exactement une fois ; ambiance
  préservée pendant pause/module, pas absents contre un mur comme phase 5.
- Persistance : modifier/enregistrer état de partie, Arrêter, undo, échange
  de module ; IDs, horloges, sélection/armement et snapshot de départ cohérents.
  Anciennes preuves exactes D5/cube/scène/skinning et provenance inchangées hors
  empreintes HLSL explicitement autorisées au lot 1,
  preuves shaders/module/audio conservées.
- `check_shipping` : garder l'interdiction ImGui/debug_ui/iteration/outils ;
  exiger UI de jeu, shader 2D, atlas/métriques et assets du niveau dans graph,
  binaire/installation. Rejeter baker, TTF runtime, compilateur et sources du
  spike ; ne pas interdire le mot UI génériquement. Garde du spike déjà étendue
  au checkpoint, garde positive du module ajoutée seulement avec son code.
- Pipeline Windows/Linux requis, debug/iteration/release/shipping,
  format/tidy18 ciblé par depfiles/sanitizers ; profiling statique,
  iteration-profiling et tidy complet manuels aux checkpoints et fins de phase
  (allègement accepté à la clôture) ; objectif chaud <50 min/job requis,
  durées consignées. Captures moteur requises, sans input OS. Mac best effort
  non requis, WARP non couvert. Preuves sur disque runner et extraits archivés.
- Fin : retirer le spike, conserver son rapport/provenance ; README,
  ARCHITECTURE/ADR à jour, fiche de jeu humain (clavier/souris et manette,
  titre/pause/objectif/fin/rejouer/quitter, sons) ; attendre validation humaine.

## Ordre validé

Implémentation autorisée : blend GPU → assets/font → ui/layout/navigation
et renderer → titre et preuve lot 1 → **arrêt intermédiaire** → contextes,
services/pause/duplication → contenu/rejeu complet → documentation et fiche.
Les bornes UI et nearest sont livrés au lot 1. Une seule instance de contexte,
neutralité après bascule, pause par streams et capture explicite du départ sont
livrées au lot 2 ; le parcours complet, les écrans de pause/fin et la fiche de jeu
sont implémentés au lot 3. Les preuves locales, puis la CI depuis le commit,
sont consignées dans [son rapport](validation/phase-6/lot-3/README.md). Le spike
exploratoire est retiré ; son rapport et ses provenances restent archivés. Le
pitch initial et de reset du nouveau niveau vaut 0,75 rad pour garder le
personnage visible au-dessus du mur d'entrée ; le niveau est réenregistré par
l'éditeur et les captures régénérées, sans changement des preuves historiques.
Chaque bilan de lot consigne la durée par job et ses trois étapes les plus longues ;
aucune preuve requise n'est déplacée sans accord. L'essai humain est validé le
1 décembre 2026 : deux parcours complets, deux passages rapides et shipping
sans argument, couverture exacte dans [PLAYTEST.md](PLAYTEST.md).
