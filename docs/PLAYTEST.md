<!-- Fiche de validation humaine du premier jouable de phase 6.
     Les observations visuelles et l’écoute physique complètent les rejeux automatisés. -->
# Premier jouable — fiche de jeu

Statut : **validé par Matthieu le 1 décembre 2026**, sur le contenu final de
`4d0c180`. Périphérique audio : **casque** ; manette : **Xbox Wireless Controller**.
Backend non précisé dans le retour utilisateur. Couverture déclarée :

| Essai | Résultat |
| --- | --- |
| Clavier/souris, 1920×1080 | Parcours complet validé |
| Manette, 1280×720 | Parcours complet validé |
| Clavier/souris, 1280×720 | Passage rapide validé |
| Manette, 1920×1080 | Passage rapide validé |
| Shipping sans argument | Lancement validé |

Les deux passages rapides ne sont pas déclarés comme des parcours complets.
La procédure ci-dessous reste reproductible ; les rejeux CPU/GPU ne remplacent
pas cette validation de la prise en main et de l’écoute.

## Préparation

Après le bootstrap décrit dans le README, construire `shipping` avec CMake :

```powershell
cmake --preset shipping
cmake --build --preset shipping
./build/shipping/projects/courtyard/bin/Somnium.exe --width 1280 --height 720
```

Le build prépare sa racine `projects/courtyard/bin/assets/` à partir du manifeste explicite du
niveau. Aucun autre fichier à copier. Sous Linux, retirer `.exe` des commandes.
Le chemin du binaire natif construit par le runner est indiqué dans le bilan.
Ne pas ajouter `--replay`, `--mute` ni de scène/mapping à ces essais.

Effectuer d’abord le parcours au **clavier/souris**, puis à la **manette**.
Pour chaque périphérique, refaire le parcours à **1280×720**, puis **1920×1080**
(`--width 1920 --height 1080`). À 720p, glyphes natifs échelle 1 ; à 1080p,
échelle 2. Vérifier lisibilité, ancres, absence de texte coupé et absence d’ImGui.

| Commande | Clavier/souris | Manette (noms Xbox / position) |
| --- | --- | --- |
| Menu précédent/suivant | Flèches haut/bas | Croix haut/bas |
| Confirmer | Entrée ou clic gauche | A / bouton sud |
| Déplacement relatif à la caméra | WASD physiques (ZQSD sur AZERTY) | Stick gauche |
| Orbite | Bouton droit maintenu + souris | Stick droit |
| Zoom / reset caméra | Molette / R | Gâchettes / Y (nord) |
| Utiliser | E | A / bouton sud |
| Pause / reprise | Échap | Start |

Une touche ou un stick tenu pendant un changement de contexte doit revenir au
neutre avant de reprendre : vérifier qu’une confirmation de menu ne déclenche
pas une porte et qu’un stick tenu ne déplace pas immédiatement le personnage.

## Parcours à cocher quatre fois

Les directions suivantes supposent la caméra initiale : le personnage entier
est visible, avec deux portes devant lui ; celle du centre mène à la clé,
celle à droite est verrouillée. R/Y restaure cette vue après une orbite.

| Étape | Action et résultat visible | Résultat audible |
| --- | --- | --- |
| 1 — Titre | « SOMNIUM », objectif, Jouer et Quitter. Haut/bas déplace la sélection ; survol et clic fonctionnent au clavier/souris. Choisir Jouer. | Silence de gameplay au titre ; son court de navigation, puis confirmation. |
| 2 — Déplacement | Personnage animé, caméra suiveuse. Orbiter puis avancer : déplacement relatif au yaw. Longer un mur : blocage avec glissement, aucune traversée. | Ambiance continue et pas calés sur la marche ; pas absents lorsque le déplacement est entièrement bloqué. |
| 3 — Refus sans clé | Approcher la porte de droite : « Porte verrouillée : trouvez la clé ». E/A laisse la porte fermée et bloquante. | Son bref de refus, aucun son d’ouverture. |
| 4 — Porte libre | Revenir à la porte du centre : invitation d’ouverture. E/A tourne le battant de 90° autour du gond ; attendre son ouverture pour passer. | Son de porte une seule fois au déclenchement. |
| 5 — Clé | Dans cette pièce, approcher la clé dorée. L’invite de ramassage apparaît. E/A retire le mesh ; « Clé : acquise » devient jaune. Une seconde pression ne redonne rien. | Carillon de ramassage une seule fois. |
| 6 — Pause | Échap/Start : menu Reprendre/Recommencer/Titre, scène et temps figés. Attendre quelques secondes ; naviguer dans le menu. | Ambiance, pas et sons de gameplay suspendus ; navigation et confirmation restent audibles. |
| 7 — Reprise | Choisir Reprendre (clic souris dans un essai). Position, animation et temps reprennent sans saut ni rattrapage. La clé reste acquise. | Ambiance reprend sans recommencer ; aucun trou audible à la suspension/reprise. |
| 8 — Porte verrouillée | Revenir au couloir, approcher la porte de droite. L’invite propose de déverrouiller. E/A ouvre la porte ; franchir le passage. | Son d’ouverture une fois, plus de refus ; pas selon le déplacement réel. |
| 9 — Sortie | Rejoindre la zone verte dans la pièce de droite. « Sortie atteinte », temps écoulé, Rejouer et Titre apparaissent. Le temps reste fixe et exclut la pause. | Gameplay suspendu ; sons de menu disponibles. |
| 10 — Rejouer | Choisir Rejouer : position/caméra initiales, temps zéro, clé à retrouver, deux portes fermées. Aucun menu de debug. | Confirmation ; nouvelle ambiance une seule fois, sans boucle doublée. |
| 11 — Recommencer | Marcher quelques pas, Pause → Recommencer. Même état neuf que Rejouer. | Confirmation et nouvelle ambiance, aucune superposition. |
| 12 — Retour au titre | Pause → Titre. Choisir Jouer : état neuf ; revenir ensuite à Fin puis Titre si souhaité pour contrôler les deux chemins. | Au titre, gameplay coupé, navigation audible. |
| 13 — Quitter | Depuis le titre, choisir Quitter. La fenêtre se ferme normalement. | Arrêt des voix et du périphérique, aucun son persistant. |

Résultats : clavier/souris 720p ☐ · clavier/souris 1080p ☐ · manette 720p ☐ ·
manette 1080p ☐. Pour le temps, aucune durée imposée au parcours humain : le rejeu
automatisé termine en 922 pas simulés (15,37 s, affichage « 0:15 »), pause exclue.

## Dernier contrôle : shipping sans aucun argument

Fermer le jeu, puis exécuter exactement :

```powershell
./build/shipping/projects/courtyard/bin/Somnium.exe
```

Attendu : **écran de titre jouable immédiatement**, bonne police et sons de menu,
aucun ImGui, aucune dépendance au répertoire courant. Jouer puis Pause → Titre →
Quitter. Confirmer ce dernier essai avec les quatre cases du parcours.
