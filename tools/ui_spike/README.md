<!-- Standalone, disposable experiment for the phase 6 design checkpoint.
     It proves GPU transport and composition, not the future UI module. -->
# Spike interface 2D

Ce projet CMake autonome ne compile ni `engine/` ni `game/`. Il sera retiré
en fin de phase 6. SDL 3.4.18, json 3.12.0 et le SHA stb sont les mêmes que
dans le moteur ; HLSL passe par la chaîne shadercross déjà épinglée.

Depuis un poste provisionné :

```powershell
./tools/ci/windows.ps1 shader-toolchain
./tools/ci/windows.ps1 ui-spike --run-id ui-spike-local --jobs 2
```

```sh
bash tools/ci/linux.sh shader-toolchain
bash tools/ci/linux.sh ui-spike --run-id ui-spike-local --jobs 2
```

Le job requis appelle exactement la même opération après le bootstrap et
avant les builds moteur. Windows exige la RX 6600M sur D3D12 et Vulkan ; Linux
exige lavapipe et les couches de validation épinglées. Aucun device manquant
n'est ignoré. Rapports, PNG, références et journaux restent dans le répertoire
local du run ; le résumé du job en donne le chemin.

`spike_font_bake` transforme Noto Sans 2.015 en masque R8 512×256 et métriques
entières (crénage compris). Le charset est déclaré dans `spec.json`, pas déduit
du texte de la preuve. La licence OFL et la provenance du fichier original sont
dans `fonts/`. Le processus GPU ne lit aucun TTF et n'embarque pas stb_truetype.

`prove.py` compose une référence indépendante avec source-over en linéaire,
quantification après chaque draw et conversion sRGB IEC 61966-2-1 lorsqu'elle
s'applique. Le chemin retenu compose en RGBA16F, puis encode une seule fois
vers RGBA8 sRGB par blit SDL. Le mélange direct RGBA8 sRGB reste mesuré comme
diagnostic rejeté : lavapipe y dépasse 1/255 après des recouvrements successifs.
Ce résultat reste visible dans chaque rapport, sans élargir la tolérance.
Les quads sont arrondis sur des frontières de pixels ; nearest
choisit le texel contenant le centre du pixel, par arithmétique entière.
Trois échelles (1, 1,5, 2) : RGBA8 UNORM linéaire et RGBA16F→sRGB requis,
RGBA8 sRGB direct diagnostique, soit neuf images dont six requises.
Fond, aplats primaires opaques, alpha nul et couvertures 0/255 sont exacts ;
pixels de couverture ou opacité fractionnaire tolèrent au plus 1/255 par canal,
sans budget de pixels hors tolérance. Le masque de tolérance provient de la
composition CPU. Des corruptions volontaires vérifient les deux critères.

Le spike ne démontre pas encore layout interactif, navigation, chargement via
AssetManager ou absence d'allocation dans le moteur. Ces preuves appartiennent
au lot 1, après validation des ADR. Aucun produit de shader n'est versionné.
