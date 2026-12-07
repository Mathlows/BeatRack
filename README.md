# BeatRack

Multi-effet VST3 (+ AU sur Mac) pensé pour les **edits DJ** et les **acap out** dans Ableton.
Inspiré du principe de ShaperBox : chaque effet est piloté par sa propre courbe dessinée,
avec un éditeur de courbes façon LFO de Serum.

## La chaîne d'effets

Le plugin démarre avec un seul **Volume**. Le bouton **+** au bout des onglets ajoute un effet (jusqu'à **12**),
et le même effet peut être ajouté plusieurs fois avec des réglages différents (« Stutter 1 », « Stutter 2 »…).

- **Glisser** un onglet = changer l'ordre de la chaîne ;
- **LED** de l'onglet = allumer / éteindre ;
- **x** (au survol) = retirer l'effet ;
- **clic droit** = *Dupliquer*, *Remplacer par…*, *Retirer*.

Pour l'automation dans Ableton, les paramètres s'appellent « 3 Mix », « 3 Rate », « 3 Param 1 »… : le numéro est celui du **slot**,
affiché à droite sous la courbe (« Automation : slot 3 »). Il ne change pas quand tu déplaces l'onglet. *Param 1…6* suivent l'ordre des réglages de l'effet.

Les projets faits avec l'ancienne version (14 onglets fixes) s'ouvrent normalement : les effets qui étaient allumés deviennent des onglets, dans le même ordre (les automations Ableton de l'ancienne version sont à refaire).

## Les 14 effets

| Effet | La courbe pilote… |
|---|---|
| **Volume** | le gain (gate, trance gate, ducking, coupures) |
| **Filter** | la fréquence entre Cutoff min et max. Types : Low pass, High pass, Band pass, Notch, LP 24 et HP 24 (plus raides), Comb + / Comb − (filtre en peigne, son métallique), Flanger (façon FLG des DJM), Phaser. *Reso / Fdbk* = résonance ou réinjection |
| **Pan** | la position stéréo (auto-pan, ping-pong) |
| **Width** | la largeur stéréo (0 % mono → 200 % large) |
| **Stutter** | l'enclenchement du beat repeat (au-dessus du milieu). *Roll* : plus c'est haut, plus la tranche est courte |
| **Scratch** | la position de lecture dans le passé : dessiner = scratcher (bas = live, haut = *Range* en arrière). *Max speed* limite la vitesse, *Tone* adoucit le son, *Level* règle le volume du scratch |
| **Turntable** | la vitesse de la platine (haut = 1x, milieu = arrêt, bas = marche arrière). Presets tape stop, tape start, spinback, brake, baby, chirp, transformer. *Level* ne s'applique qu'aux passages ralentis ou arrêtés |
| **Reverse** | au-dessus du milieu, lecture à l'envers. Type *Sur place* : le passage est joué à l'envers à sa place (voir plus bas). Type *CDJ* : le son repart en arrière depuis le point d'enclenchement, puis revient au live |
| **Pitch** | la transposition entre Min et Max (demi-tons) |
| **Crush** | l'intensité du bitcrush + downsample |
| **Echo** | l'envoi dans un écho synchro (la queue continue : echo out). *Dry duck* coupe le son sec |
| **Reverb** | l'envoi dans la reverb (la queue continue : reverb throw) |
| **Trans** | coupe le son en rythme, façon DJM, calé sur la grille. La courbe choisit la valeur par paliers (bas = off, puis *Long* → *Short*). *Duty* = part ouverte, *Depth* = force de la coupe |
| **Time** | le décalage dans le passé, façon Gross Beat / TimeShaper (bas = live, haut = *Range* en arrière). Palier = repeat, rampe montante = ralenti (half speed), montée raide = reverse, descente = rattrapage accéléré. *Range = Rate* : la plage vaut la durée du cycle. La 2e courbe (*Volume*) règle le volume du son. Presets : half speed, repeat, tape stop, reverse et rewind du dernier temps… |

### Reverse « Sur place » et latence

Pour jouer un passage à l'envers *à sa place*, le plugin doit connaître la fin du passage à l'avance.
En type *Sur place*, BeatRack annonce donc **2 s de latence**, qu'Ableton compense automatiquement.
Cette latence n'existe que quand Reverse est allumé en type *Sur place*, et elle est indiquée en haut du plugin.

- Dans ce mode, Reverse est toujours en tête de chaîne. Seul le premier Reverse *Sur place* de la chaîne utilise l'anticipation ; un deuxième fonctionne comme *CDJ*.
- Un passage inversé dure au plus 2 s (1 mesure à 120 BPM). Un passage plus long est découpé.
- Pour du live, utilise le type *CDJ* : il n'ajoute aucune latence.

## Commun à tous les effets

- **8 patterns** par onglet (boutons 1–8, copier / coller).
- **Shape / Mix** : deux courbes par pattern. La courbe *Mix* (dry/wet) s'active avec *Mix lane*.
  Les presets *Chirp* et *Transformer* de Turntable l'utilisent comme un crossfader.
- **Rate** : longueur de la courbe, de 1/64 à 8 mesures, avec pointé et triolet (mesures en 4/4).
- **Mode** (comme Serum) :
  - *Sync* : calé sur la position du morceau ;
  - *Trig* : redémarre à chaque note MIDI et boucle ;
  - *Env* : une seule fois par note, puis reste sur la dernière valeur.
- **Trigger** :
  - *Always* : toujours actif ;
  - *MIDI* : actif seulement pendant les notes MIDI de cet onglet.
- **Smooth** : lissage de la courbe (anti-clic).
- La tête de lecture ne défile que quand Ableton joue (ou pendant une note MIDI en Trig / Env).
- **Mix** : dosage dry/wet.

## Presets

- **Preset du plugin**, en haut :
  - il contient la chaîne complète (effets, réglages, courbes, ordre) ;
  - les flèches **< >** passent au preset précédent / suivant, le nom ouvre la liste, **Save** enregistre.
  - Presets d'usine : *Init*, *Echo out (fin de 4 mesures)*, *Tape stop (fin de 4 mesures)*, *Build stutter + filtre*,
    *Trans 1/16 + reverse fin de phrase*, *Tout au MIDI (Trigger MIDI, Trig)* (10 effets prêts à jouer au clavier).
- **Preset d'effet**, bouton à côté de Copy / Paste :
  - il contient les réglages de l'effet affiché et ses 8 patterns (courbes Shape et Mix) ;
  - charger un preset d'effet ne change pas l'allumage de l'effet (LED) ;
  - *Défaut* remet l'effet à zéro ;
  - un preset de Stutter se charge sur n'importe quel onglet Stutter.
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
- **Grille X** (temps, 1 à 64 cases) et **grille Y** (valeurs, 1 à 32 paliers), **Snap** (aimante sur les deux), **Retourner**, **Inverser**, décalage **< >**, **Undo**, **Clear**.
- **Scope** : oscilloscope sous la courbe, calé sur le cycle. En gris le son qui entre dans l'effet, en couleur le son qui en sort : on voit où tombent les kicks et ce que fait la courbe.
- **Shapes** : presets propres à l'effet, puis formes génériques (sinus, triangle, scie, carré, gates, duck…).

## MIDI (jouer les effets depuis le piano roll)

La **note** choisit l'**onglet** par sa position (C = 1er onglet, C# = 2e … B = 12e) et l'**octave** choisit le pattern :
C0 = pattern 1 … C7 = pattern 8 (noms de notes d'Ableton, C3 = note 60).
Les notes sous C0 relancent l'effet sans changer de pattern. Si tu déplaces un onglet, sa note change avec lui.
Le bouton **MIDI map** du plugin affiche le tableau de la chaîne actuelle.

Dans Ableton :

1. Mets BeatRack sur la piste audio (l'acapella ou le groupe).
2. Crée une piste MIDI. Dans *MIDI To*, choisis la piste de BeatRack, puis « BeatRack ».
3. Sur les effets à jouer au clavier, mets **Trigger = MIDI**, et **Mode = Trig** ou **Env** si la courbe doit repartir du début à chaque note.

Exemple : Stutter en 2e onglet, Trigger MIDI, Mode Trig, puis une note **C#2** d'un temps = pattern 3 du stutter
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

## Mise à jour

Le bouton **Mise à jour** (en haut à droite) vérifie s'il existe une version plus récente dans les
[Releases](https://github.com/Mathlows/BeatRack/releases). La vérification se fait aussi toute seule à
l'ouverture du plugin : le bouton passe au vert et affiche le numéro quand une version est disponible.

- **Installer** télécharge la version de ta plateforme et remplace le plugin là où il est installé (VST3, et AU sur Mac).
  Ferme et rouvre Ableton ensuite. Les projets et presets ne sont pas touchés.
- Sur Windows, si le plugin est dans `Program Files`, Windows demande l'autorisation administrateur.
- Si l'installation automatique n'est pas possible, le zip est mis dans **Téléchargements** pour une copie à la main.
- La version installée est écrite à côté du titre (ex. *v0.6.1*).

Publier une nouvelle version (pour le développeur) : changer `VERSION` dans `CMakeLists.txt`, puis
`git tag v0.6.1 && git push origin v0.6.1`. La CI construit et publie la release avec les zips Windows et macOS.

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
