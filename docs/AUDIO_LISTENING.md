<!-- Contrôle humain de la sortie sonore de la cible, distinct des preuves CPU/SDL.
     Les opérations proposées utilisent les binaires construits, sans modifier le gameplay. -->
# Fiche d'écoute — Phase 5

**Résultat consigné le 30 novembre 2026 : les huit essais sont validés par
l'utilisateur, au casque, backend `direct3d12`.** Il s'agit de l'écoute physique,
distincte des mesures logicielles et du pilote factice de la CI.

Après le bootstrap et le build complet du preset `iteration`, depuis le dépôt :

```powershell
Remove-Item Env:SDL_AUDIO_DRIVER, Env:SDL_AUDIODRIVER -ErrorAction SilentlyContinue
./build/iteration/projects/courtyard/bin/somnium-host.exe --backend direct3d12 --scene scenes/courtyard.json --input input/courtyard.json --watch-gameplay on --gain 1
```

Utiliser une sortie stéréo. Lancer **Jouer** si le sandbox est en Édition.
Déplacement W/A/S/D physiques (Z/Q/S/D sur AZERTY), interaction E près d'une porte, orbite bouton droit maintenu,
zoom molette, R pour réinitialiser la caméra. Vulkan accepte le même protocole
avec `--backend vulkan`.

| Essai | Résultat à écouter |
| --- | --- |
| Approcher une porte fermée et appuyer sur E | Un son au déclenchement de l'ouverture ; aucun son hors de portée ni en appuyant de nouveau pendant l'ouverture. |
| Marcher, varier le stick gauche, s'arrêter | Impacts réguliers liés au cycle de marche ; silence des pas à l'arrêt. Au clavier, comparer après modification de `Character.speed` en Édition. |
| Avancer directement contre un mur, puis glisser le long | Aucun nouveau pas quand le personnage reste bloqué ; reprise au déplacement réel le long du mur. Un impact déjà lancé peut finir. |
| Rester immobile près de l'ambiance et échanger le module | Ambiance continue, sans trou ni redémarrage du motif. |
| Orbiter autour de la source d'ambiance décentrée | Le son passe progressivement d'un côté stéréo à l'autre. |
| S'éloigner de cette source avec le personnage ou la caméra | Volume décroissant, puis silence au-delà de sa portée ; retour progressif en se rapprochant. |
| Panneau « Application audio » : gain, puis coupure | Gain général sur tous les sons ; coupure immédiate, puis reprise des boucles sans remise à zéro. La scène ne devient pas modifiée. |
| Arrêter, puis Jouer | Édition silencieuse ; les sources repartent depuis l'état enregistré, avec gain général et coupure conservés. |

Pour l'essai d'échange, laisser le sandbox ouvert et non minimisé. Dans un second
terminal, publier le module de preuve déjà construit, puis rétablir l'original :

```powershell
python tools/gameplay/publish.py --binary build/iteration/projects/courtyard/bin/courtyard_test_module_v2.dll --symbols build/iteration/projects/courtyard/bin/courtyard_test_module_v2.pdb --output build/iteration/projects/courtyard/bin/modules/game.json
# Écouter la continuité, puis rétablir le module normal :
python tools/gameplay/publish.py --binary build/iteration/projects/courtyard/bin/courtyard_game_module.dll --symbols build/iteration/projects/courtyard/bin/courtyard_game_module.pdb --output build/iteration/projects/courtyard/bin/modules/game.json
```

Le module de preuve double la vitesse de déplacement ; rester immobile pour cet
essai. Le préremplissage borné peut conserver les anciens paramètres spatiaux
jusqu'à 1,628 seconde après son calcul (plafond de 2 s) ; tester panoramique et distance après
ce délai. Il ne retarde pas la coupure ni le gain général.

La borne remplace les quatre secondes initiales : `min(2 × p95 de référence,
2 000 ms)`, avec le plus élevé des p95 mesurés sur Windows et Linux (module
réel du jeu, Debug, historique complet). La [calibration et les répétitions](validation/phase-5/prefill/README.md)
conservent les mesures et le contrôle d'absence de trou audio.

Noter pour chaque ligne **validé / anomalie**, le périphérique utilisé et le
backend. Les mesures logicielles automatiques ne remplacent pas ce contrôle.
