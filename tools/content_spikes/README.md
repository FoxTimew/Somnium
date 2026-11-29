<!-- Two disposable experiments for the phase 5 architecture checkpoint.
     No engine/game source or object is used; these tools disappear at phase closure. -->
# Spikes animation et audio

Projet CMake autonome : SDL 3.4.18 et nlohmann/json 3.12.0 via CPM, sans objet
Somnium. Les HLSL utilisent le CLI hors ligne épinglé du bootstrap existant.
Les APIs proviennent des en-têtes du cache CPM ; voir le
[rapport](../../docs/PHASE_5_SPIKES.md) et les ADR-0012/0013 proposés.

Après provisionnement et bootstrap, mêmes arguments en local et en CI :

```powershell
tools/ci/windows.ps1 content-spikes --run-id contenu-local
tools/ci/windows.ps1 audio-latency --run-id contenu-latence
```

```sh
bash tools/ci/linux.sh content-spikes --run-id contenu-local
bash tools/ci/linux.sh audio-latency --run-id contenu-latence
```

`audio-latency` est volontairement local : accès au vrai périphérique et bref
signal de faible amplitude. CI utilise exclusivement `SDL_AUDIO_DRIVER=dummy`.
Le rapport distingue envoi→postmix, durée du tampon, aucune latence acoustique.

La commande configure/build les deux exécutables Release avec warnings en erreurs,
stocke tout sous `<racine CI>/runs/<run>/build/content-spikes` et les preuves hors
du répertoire de build. Les caches et contrôles d'espace existants s'appliquent.
La commande `shader-toolchain` doit avoir installé le CLI avant le configure.

## Palette

64 mat4 column-major, b2/space1, soit 4 096 octets ; frame b0, draw b1.
La réserve SDL de 32 Kio n'est pas la limite par binding : le backend Vulkan
épinglé utilise `MAX_UBO_SECTION_SIZE=4096`. Un succès visuel à 8 Kio sur une
Radeon ne justifie donc pas 128 joints. Storage buffer reste une alternative
si un besoin dépasse 64 articulations, sans changement des données de squelette.

Fixture originale synthétique de transport : rectangle de six sommets,
position/uint16×4/float×4 (36 octets, sans normale ni UV pour cette expérience).
Indices `[0,1,2,63]`, poids `[1/4,1/4,1/4,1/4]`. Les translations X respectives
sont `[0,t/4,t/2,5t/4]`, donc translation pondérée `t/2`, pour t=0,1/2,1.
NDC de base : X=[-3/4,-1/4], Y=[0,1/2]. Cible 64×64 RGBA8 UNORM.
Rectangle rouge : X=[8+16t,24+16t[, Y=[16,32[. Second draw vert : mêmes X,
Y=[40,56[. Le miroir X donne [40-16t,56-16t[ et utilise le pipeline CW.
Fond noir opaque ; six images, deux draws/image, comparaison entière **exacte**.

Le programme écrit RGBA et JSON ; `prove.py` encode les PNG et conserve un journal,
les SHA des sources/exécutable/preuves. Toute erreur de validation GPU est un échec.
Windows impose RX 6600M D3D12/Vulkan ; Linux impose lavapipe avec couches LunarG.
Ce n'est pas encore la fixture glTF animée intégrée prévue au lot 1.

## Audio

SDL_AudioStream précréés ; aucune logique applicative sur le fil audio, à
l'exception du callback de mesure du spike. Son contexte est possédé par main,
partagé via atomiques lock-free puis retiré de manière synchronisée.
32 streams offline, 16 tours de préchauffage puis 64 tours instrumentés : gains
exacts sur alternance ±1/2 et canal droit 1/4 ; mix de deux contributions gain
1/2 et 1/4, attendu 3/4 du signal. Plus de 5 millions d'échantillons vérifiés.
Les hooks globaux SDL comptant malloc/calloc/realloc sont exclusivement des
instruments de ce processus de test ; aucun allocateur custom moteur n'est proposé.

Device : one-shot consommé, boucle maintenue par remplissage main au-delà de
huit blocs, mute exact ; dummy vérifie également 2 048 échantillons du mix SDL
simultané `(1/4×1/2 + 1/2×1/4)×1/2 = 1/8`.
Vingt envois sur device déjà démarré donnent min/médiane/p95/max logiciels.
La limite de 2 s détecte une absence de signal, pas un objectif de latence.

Le test d'allocation couvre les streams hors périphérique après préchauffage ;
driver, resampling, saturation et playback complet seront mesurés au lot 2.
Les compteurs d'underruns et les décisions spatiales appartiennent aussi au lot 2.
