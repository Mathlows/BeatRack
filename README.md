# BeatRack

Multi-effet VST3 (+ AU sur Mac) pensé pour les **edits DJ** et les **acap out** dans Ableton.
Inspiré du principe de ShaperBox : chaque effet est piloté par sa propre courbe dessinée,
avec un éditeur de courbes façon LFO de Serum.

## Les 14 effets

| Note | Effet | La courbe pilote… |
|---|---|---|
| C  | **Volume**    | le gain (gate, trance gate, ducking, coupures) |
| C# | **Filter**    | la fréquence de coupure LP / HP / BP, entre Cutoff min et max |
| D  | **Pan**       | la position stéréo (auto-pan, ping-pong) |
| D# | **Width**     | la largeur stéréo (0 % mono → 200 % large) |
| E  | **Stutter**   | l'enclenchement du beat repeat (au-dessus du milieu). *Roll* : plus c'est haut, plus la tranche est courte |
| F  | **Scratch**   | la position de lecture dans le passé : dessiner = scratcher (bas = live, haut = *Range* en arrière). *Max speed* limite la vitesse, *Tone* adoucit le son, *Level* règle le volume du scratch |
| F# | **Turntable** | la vitesse de la platine (haut = 1x, milieu = arrêt, bas = marche arrière). Presets tape stop, tape start, spinback, brake, baby, chirp, transformer. *Level* ne s'applique qu'aux passages ralentis ou arrêtés |
| G  | **Reverse**   | au-dessus du milieu, lecture à l'envers. Type *Sur place* : le passage est joué à l'envers à sa place (voir plus bas). Type *CDJ* : le son repart en arrière depuis le point d'enclenchement, puis revient au live |
| G# | **Pitch**     | la transposition entre Min et Max (demi-tons) |
| A  | **Crush**     | l'intensité du bitcrush + downsample |
| A# | **Echo**      | l'envoi dans un écho synchro (la queue continue : echo out). *Dry duck* coupe le son sec |
| B  | **Reverb**    | l'envoi dans la reverb (la queue continue : reverb throw) |
| C8…G8 | **Trans**  | coupe le son en rythme, façon DJM, calé sur la grille. La courbe choisit la valeur par paliers (bas = off, puis *Long* → *Short*). *Duty* = part ouverte, *Depth* = force de la coupe |
| C-1…G-1 | **Time** | le décalage dans le passé, façon Gross Beat / TimeShaper (bas = live, haut = *Range* en arrière). Palier = repeat, rampe montante = ralenti (half speed), montée raide = reverse, descente = rattrapage accéléré. *Range = Rate* : la plage vaut la durée du cycle. La 2e courbe (*Volume*) règle le volume du son. Presets : half speed, repeat, tape stop, reverse et rewind du dernier temps… |

### Reverse « Sur place » et latence

Pour jouer un passage à l'envers *à sa place*, le plugin doit connaître la fin du passage à l'avance.
En type *Sur place*, BeatRack annonce donc **2 s de latence**, qu'Ableton compense automatiquement.
Cette latence n'existe que quand Reverse est allumé en type *Sur place*, et elle est indiquée en haut du plugin.

- Dans ce mode, Reverse est toujours en tête de chaîne.
- Un passage inversé dure au plus 2 s (1 mesure à 120 BPM). Un passage plus long est découpé.
- Pour du live, utilise le type *CDJ* : il n'ajoute aucune latence.

L'ordre de la chaîne se change en **glissant les onglets**. La LED de l'onglet allume / éteint l'effet.

## Commun à tous les effets

- **8 patterns** par effet (boutons 1–8, copier / coller).
- **Shape / Mix** : deux courbes par pattern. La courbe *Mix* (dry/wet) s'active avec *Mix lane*.
  Les presets *Chirp* et *Transformer* de Turntable l'utilisent comme un crossfader.
- **Rate** : longueur de la courbe, de 1/64 à 8 mesures, avec pointé et triolet (mesures en 4/4).
- **Mode** (comme Serum) :
  - *Sync* : calé sur la position du morceau ;
  - *Trig* : redémarre à chaque note MIDI et boucle ;
  - *Env* : une seule fois par note, puis reste sur la dernière valeur.
- **Trigger** :
  - *Always* : toujours actif ;
  - *MIDI* : actif seulement pendant les notes MIDI de cet effet.
- **Smooth** : lissage de la courbe (anti-clic).
- La tête de lecture ne défile que quand Ableton joue (ou pendant une note MIDI en Trig / Env).
- **Mix** : dosage dry/wet.

## Presets

- **Preset du plugin**, en haut :
  - il contient tous les effets, leurs courbes et l'ordre de la chaîne ;
  - les flèches **< >** passent au preset précédent / suivant, le nom ouvre la liste, **Save** enregistre.
  - Presets d'usine : *Init*, *Echo out (fin de 4 mesures)*, *Tape stop (fin de 4 mesures)*, *Build stutter + filtre*,
    *Trans 1/16 + reverse fin de phrase*, *Tout au MIDI (Trigger MIDI, Trig)*.
- **Preset d'effet**, bouton à côté de Copy / Paste :
  - il contient les réglages de l'effet affiché et ses 8 patterns (courbes Shape et Mix) ;
  - charger un preset d'effet ne change pas l'allumage de l'effet (LED) ;
  - *Défaut* remet l'effet à zéro.
- Dans chaque menu : *Enregistrer sous...*, *Supprimer* (le fichier part à la corbeille) et *Ouvrir le dossier des presets*.
- Les fichiers sont dans `Documents/BeatRack/Presets/` :
  - `Global/*.brpreset` pour le plugin entier ;
  - `<Effet>/*.brfx` pour chaque effet.

  Ils se copient et se partagent tels quels.
- Le nom des presets chargés est sauvegardé avec le projet Ableton.

## Éditeur de courbes

- **Points** :
  - glisser = déplacer un point ;
  - double-clic = ajouter ou supprimer ;
  - clic droit = supprimer ;
  - glisser la petite poignée ronde au milieu d'un segment = courbure (double-clic dessus = segment droit) ;
  - **Alt** = sans grille.
- **Step / Rampe / / Rampe \ / Triangle** : peindre case par case sur la grille.
- **Grid** (1 à 64 cases), **Snap**, **Retourner**, **Inverser**, décalage **< >**, **Undo**, **Clear**.
- **Shapes** : presets propres à l'effet, puis formes génériques (sinus, triangle, scie, carré, gates, duck…).

## MIDI (jouer les effets depuis le piano roll)

La **note** choisit l'effet (C = Volume … B = Reverb, cf. tableau) et l'**octave** choisit le pattern :
C0 = pattern 1 … C7 = pattern 8 (noms de notes d'Ableton, C3 = note 60).
Les notes C-2…B-2 relancent l'effet sans changer de pattern. **Trans** est sur l'octave du haut (C8 = pattern 1 … G8 = pattern 8), **Time** sur l'octave C-1 (C-1 = pattern 1 … G-1 = pattern 8). Le bouton **MIDI map** du plugin affiche le tableau complet.

Dans Ableton :

1. Mets BeatRack sur la piste audio (l'acapella ou le groupe).
2. Crée une piste MIDI. Dans *MIDI To*, choisis la piste de BeatRack, puis « BeatRack ».
3. Sur les effets à jouer au clavier, mets **Trigger = MIDI**, et **Mode = Trig** ou **Env** si la courbe doit repartir du début à chaque note.

Exemple : Stutter en Trigger MIDI, Mode Trig, puis une note **E2** d'un temps = pattern 3 du stutter
pendant exactement ce temps.

## Installation

Télécharge le zip de ta plateforme dans l'onglet **Actions** (dernier build vert → *Artifacts*)
ou dans **Releases**, puis copie :

- **Windows** : `BeatRack.vst3` dans `C:\Program Files\Common Files\VST3\`
- **macOS** :
  - `BeatRack.vst3` dans `~/Library/Audio/Plug-Ins/VST3/` ;
  - `BeatRack.component` (AU) dans `~/Library/Audio/Plug-Ins/Components/` ;
  - le plugin n'est pas notarisé : si macOS le bloque, lance
    `xattr -cr ~/Library/Audio/Plug-Ins/VST3/BeatRack.vst3`.

Puis dans Ableton : *Préférences → Plug-ins → Rescan*.

## Compiler soi-même

Prérequis : CMake ≥ 3.22 et un compilateur C++20 (Visual Studio 2022, Xcode, ou gcc/clang). JUCE est téléchargé automatiquement.

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target BeatRack_All
```

Tests hors-ligne (rendus WAV par effet, détection de clics, état, MIDI, chargement du VST3 comme un hôte) :

```bash
cmake -B build -DBEATRACK_TESTS=ON && cmake --build build
./build/BeatRackTests_artefacts/Release/BeatRackTests test-output --host build/BeatRack_artefacts/Release/VST3/BeatRack.vst3
```

## Structure

```
Source/
  Params.*          paramètres, liste des effets, divisions rythmiques
  Curve.*           modèle de courbe (points + courbure, peinture, retournements)
  Presets.*         formes et presets par effet
  CurveBank.*       toutes les courbes, tables pré-calculées lues sans verrou par l'audio
  DSP/Effects.*     les 12 effets
  DSP/History.h     buffer circulaire + lecture interpolée (stutter, scratch, platine…)
  PluginProcessor.* moteur : phase des courbes, MIDI, chaîne d'effets, état
  PresetManager.*   presets globaux et d'effet (fichiers + presets d'usine)
  UI/               éditeur (onglets, éditeur de courbe, contrôles)
Tests/TestMain.cpp  banc de test hors-ligne
```
