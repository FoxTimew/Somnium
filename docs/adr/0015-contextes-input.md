<!-- Décision acceptée de phase 6 : élargissement explicite de l'ADR-0008.
     Les transitions physiques restent ordonnées par le pas d'application. -->
# ADR-0015 — Contextes d'input

Date : 30 novembre 2026. Statut : **accepté**.

## Contexte

Une même touche doit naviguer dans un menu ou déplacer le personnage. Le contrat
actuel de l'ADR-0008 interdit ces destinations multiples dans toute la configuration.

## Décision

- Mapping JSON v2 : actions/axes nommés, contextes nommés contenant leurs
  liaisons. Noms résolus une fois en ActionId/AxisId/ContextId, jamais dans
  la boucle. Les noms d'actions/axes sont uniques dans le mapping ; un contexte
  peut n'en lier qu'une partie. V1 migré explicitement vers un contexte unique.
  **Une source physique, une destination par contexte**, toutes familles
  comprises ; condition de delta seulement pendant une action maintenue.
  Cette décision amende la règle globale de l'ADR-0008.
- Un seul contexte actif, sans pile ni priorité. Game demande son ContextId
  depuis l'état de partie dans World ; runtime applique la demande après le
  pas courant, avant les événements du suivant. ID inconnu ou demandes
  contradictoires dans un pas = erreur explicite, état précédent conservé.
- Le suivi physique est indépendant du mapping. Au changement, les actions
  sortantes maintenues produisent une libération logique unique au pas suivant.
  Les sources déjà actives sont bloquées pour le nouveau contexte jusqu'au
  retour neutre (touche/bouton relâché, stick/gâchette dans sa zone morte).
  Aucun press fantôme ni transfert de delta accumulé. Les vraies transitions
  suivantes restent ordonnées, y compris pression et relâchement au même pas.
- Les événements sont horodatés par **pas d'application**, qui continue pendant
  la pause de simulation. Les règles de rattrapage, perte de focus, branchement,
  capture ImGui et rejeu restent applicables : chaque transition consommée une
  fois, jamais rejouée. Pas d'auto-répétition OS ; répétition menu déterministe
  tenue par le jeu (18 pas avant répétition, puis toutes les 6 unités).
- Platform ajoute une position absolue neutre du pointeur, présence et extent
  logique associé ; runtime fournit à ui la conversion vers le framebuffer.
  Les mouvements relatifs de caméra restent distincts. Rejeu versionné capable
  d'injecter ces données à la même frontière, sans action sur le bureau.
  Resize/DPI mettent à jour le mapping ; focus perdu annule l'armement du clic.
- Au démarrage, restauration ou échange de module, le contexte est reprojeté
  depuis World ; l'état physique courant n'est jamais désérialisé. La barrière
  de neutralité est réappliquée pour empêcher un bouton tenu de réactiver l'écran.
  Debug_ui montre contexte, actions et axes ; absent du shipping.

## Alternatives

Priorités de liaisons et pile de contextes compliquent le diagnostic sans besoin
de la cible ; effacer les événements perd des transitions ; importer l'état
held dans le nouveau contexte provoque des actions involontaires.

## Conséquences

Le jeu reste indépendant des touches. Un contrôle tenu pendant un changement
doit revenir au neutre avant de réagir ; comportement visible et testé, commun
au clavier, à la souris et à la manette. Contextes simultanés reportés.

Preuves : projection depuis World, pause/reprise et rejeu complet de partie à démontrer aux lots 2–3 ; migration, conflits et neutralité couverts par les tests CPU d'input.
