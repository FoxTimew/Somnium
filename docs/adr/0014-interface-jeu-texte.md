<!-- Décision acceptée de phase 6 pour l’interface de jeu.
     Le protocole détaillé et ses mesures sont dans le rapport du lot 1. -->
# ADR-0014 — Interface de jeu et texte

Date : 30 novembre 2026. Statut : **accepté**.

## Contexte

Titre, HUD, pause et fin doivent fonctionner en shipping sans ImGui. Le
[spike](../PHASE_6_SPIKE.md) motive le choix de composition ; les
[preuves intégrées](../validation/phase-6/lot-1/README.md) couvrent le lot 1.

## Décision

- `ui` immédiat dépend de core/input/assets ; game le reçoit via le contexte
  runtime. Labels, panneaux, images et boutons, ancres et empilement explicites.
  Écran, sélection, bouton armé et répétition de navigation vivent dans des
  composants du jeu dans World ; le moteur ne conserve que des données dérivées.
- Contrat passif `core::QuadList` : rectangles en pixels, UV/texels, couleur
  linéaire, ordre et `UiImageId` index/génération. Runtime associe ces identités
  aux assets et aux ressources du renderer ; aucun handle GPU dans ui/game.
  Renderer consomme cette liste et une table de bindings, sans dépendre de ui
  ni d'assets/scene. Passe après la scène, avant debug_ui, sans profondeur.
- Échelle entière `min(4,max(1,floor(min(w/960,h/540))))` ; fenêtre minimale
  960×540 imposée par platform. Rectangles/marges multipliés par l'échelle,
  ancres sur l'extent réel, hit-test sur les mêmes rectangles semi-ouverts.
  Ordre de déclaration = ordre de superposition ; le dernier bouton visible
  gagne. Navigation par ordre explicite, activation sur pression ; souris :
  pression puis relâchement sur le même bouton, armement dans World.
- Un atlas R8 précalculé par échelle 1–4, taille de police multipliée ; glyphes
  dessinés pixel pour pixel, jamais agrandis. Nearest sans mipmaps, métriques et crénage entiers JSON
  versionnés ; source Noto Sans 2.015/OFL 1.1, SHA et licence à côté. Outil
  utilisant stb_truetype épinglé, jamais lié au moteur. UTF-8 validé, Latin
  précomposé déclaré (ASCII, accents français, œ/Œ, æ/Æ) ; hors charset → erreur
  contextualisée, pas de remplacement silencieux ni shaping. CI vérifie toutes
  les chaînes affichées par game contre le charset. Assets charge
  atlas et métriques immuables ; aucune rastérisation à l'exécution.
- Composition scène+UI en **RGBA16F linéaire** ; sortie UI prémultipliée une
  fois, facteurs ONE / ONE_MINUS_SRC_ALPHA, ADD, alpha compris. Puis blit SDL
  vers la cible sRGB SDR_LINEAR : un seul encodage, avant debug_ui. Images
  couleur décodées sRGB, couverture R8 linéaire. Le mélange sRGB direct dépasse
  1/255 sur lavapipe ; la cible intermédiaire évite ces arrondis cumulés.
  Une seule source par shader de scène ; encodage choisi par paramètre de passe.
  Au démarrage : vérifier cible RGBA16F et mélange, erreur explicite sinon.
  Captures moteur après encodage final ; debug_ui garde son rendu existant.
- Bornes initiales : 4 096 quads/frame, 64 boutons, 32 images résidentes,
  préallocation au chargement ; dépassement = Result, jamais croissance cachée.
  La dernière liste émise reste valable entre deux pas, sans état de widget.
  Référence script issue du même atlas : exact sur aplats primaires/couvertures
  entières, ±1/255 uniquement aux pixels fractionnaires identifiés par l'oracle,
  aucun pixel au-delà. Détails et témoins dans le [plan](../PHASE_6_TEST_PLAN.md).

## Alternatives

ImGui en shipping viole le découplage ; FreeType runtime/SDF hors besoin ; blend
dans l'espace sRGB incorrect, blend linéaire stocké en sRGB insuffisamment précis.

## Conséquences

UI dans tous les presets ; baker/debug_ui exclus de shipping. Une cible de
8 octets/pixel et un blit supplémentaires, sans render graph ni sortie HDR.
Échelles fractionnaires et DPI reportés ; liste compatible avec un thread rendu.
Dette : D5/cube/scène/skinning gardent l'ancien encodage ; une future phase de
rendu devra unifier les chemins. Références UI : 960×540, 1280×720 et 1920×1080.
Exception validée : seules les empreintes des sources HLSL modifiées sont mises
à jour dans les provenances du cube et de la scène ; images, sondes et oracles inchangés.

Preuves : aucune restante en phase 6 ; essai humain validé le 1 décembre 2026, couverture exacte dans PLAYTEST.md (deux parcours complets, deux passages rapides).
