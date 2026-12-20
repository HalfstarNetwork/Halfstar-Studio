<p align="center">
  <img src="resources/icons/logo-dark.png" alt="Halfstar" height="90">
</p>

<h1 align="center">Halfstar Studio</h1>

<p align="center">
  <b>La station de production musicale libre et gratuite, pensée pour le rap français.</b><br>
  Fais tes prods de A à Z : batterie, 808, mélodies, arrangement, mixage, voix et export.
</p>

<p align="center">
  <a href="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml"><img src="https://github.com/HalfstarNetwork/Halfstar-Studio/actions/workflows/build.yml/badge.svg" alt="Compilation"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/licence-Apache%202.0-fc5ea1" alt="Licence Apache 2.0"></a>
  <img src="https://img.shields.io/badge/plateforme-Windows%2010%2F11-c751fe" alt="Windows">
  <img src="https://img.shields.io/badge/C%2B%2B-20-15151d" alt="C++20">
</p>

<p align="center">
  <img src="docs/capture.png" alt="Capture d'écran de Halfstar Studio" width="900">
</p>

---

## Pourquoi Halfstar Studio ?

- **Simple pour débuter** : une seule fenêtre, des panneaux rangés en onglets (pas de fenêtres flottantes qui se perdent), des bulles d'aide partout et un projet de démo prêt à jouer dès l'ouverture.
- **Fait pour le rap** : rolls de hi-hats en un clic droit, 808 avec glide, gammes pour ne jamais faire de fausse note, sidechain, export des pistes séparées pour l'ingé son.
- **Gratuit et libre** : open source sous licence Apache 2.0, pas d'abonnement, pas de compte.
- **Compatible avec tes plugins** : charge tes instruments et effets **VST3**.

## Fonctionnalités

| Panneau | Ce que tu peux faire |
|---|---|
| **Séquenceur** | Programmer la batterie pas à pas (16 à 128 pas), rolls (x2, x3 triolet, x4, x6, x8), vélocité à la molette, swing, patterns multiples |
| **Piano roll** | Dessiner mélodies et 808, grilles en triolets, surbrillance de la gamme, « rester dans la gamme », slides, notes fantômes des autres instruments, copier / coller / transposer |
| **Arrangement** | Poser les patterns, glisser des boucles audio (calées automatiquement au tempo), couper, dupliquer, boucler, courbes d'automation |
| **Table de mixage** | 16 pistes + master, volume, pan, muet/solo, vu-mètres, jusqu'à 8 effets par piste |
| **Instrument** | Réglages du sampler (découpage de boucles), de la 808 et du synthé, préréglages |
| **Navigateur** | Pré-écoute des sons, glisser-déposer, recherche des plugins VST3 |

**Instruments intégrés**
- **Sampler** : one-shot ou tenu, inversion, filtre, enveloppe, « couper » pour les hi-hats, découpage en 4/8/16 tranches ou par détection des transitoires.
- **808** : punch, glide (slide ou legato), distorsion, click, préréglages (drill, saturée, boom bap…).
- **Synthé** : 2 oscillateurs + sub + bruit, unisson jusqu'à 7 voix, filtre avec enveloppe, préréglages (pluck, pad, lead, cloche, cordes…).

**Effets intégrés** : égaliseur, compresseur (avec sidechain), réverb, délai synchronisé ping-pong, saturation (douce, dure, lampe, bitcrush), filtre, limiteur, chorus.

**Et aussi** : enregistrement de la voix au micro, métronome, annuler/rétablir illimité, export **WAV** (16/24/32 bits), **MP3** (jusqu'à 320 kb/s) et **pistes séparées**, 5 thèmes visuels, jeu au clavier de l'ordi (AZERTY), kit de batterie original généré au premier lancement.

## Installer et compiler (Windows)

Tu as seulement besoin de **Visual Studio 2022** avec la charge de travail *« Développement Desktop en C++ »*. Tout le reste (Qt, bibliothèques audio, SDK VST3) est **téléchargé automatiquement** par CMake.

```bat
git clone https://github.com/HalfstarNetwork/Halfstar-Studio.git
cd Halfstar-Studio
build.bat
```

Le premier lancement prend quelques minutes, le temps de télécharger Qt (une seule fois). L'application se trouve ensuite dans `build\msvc\bin\Release\Halfstar Studio.exe`.

Tu peux aussi ouvrir le dossier directement dans Visual Studio (*Fichier › Ouvrir › Dossier*) : le preset **Windows (Visual Studio 2022, x64)** est détecté automatiquement.

<details>
<summary>Autres options de compilation</summary>

```bash
# Ligne de commande
cmake --preset windows-msvc
cmake --build --preset windows-msvc

# Utiliser un Qt déjà installé
cmake --preset windows-msvc -DHALFSTAR_DOWNLOAD_QT=OFF -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64

# Sans VST3 ou sans MP3
cmake --preset windows-msvc -DHALFSTAR_WITH_VST3=OFF -DHALFSTAR_WITH_MP3=OFF

# Linux (Qt du système : sudo apt install qt6-base-dev qt6-base-private-dev libasound2-dev)
cmake --preset linux && cmake --build --preset linux
```
</details>

## Premiers pas

1. **Séquenceur** : clique sur les cases pour placer kick, clap et hi-hats. Un clic droit sur un hi-hat ajoute un *roll*.
2. **Piano roll** : sélectionne la 808 ou la mélodie dans le Séquenceur, puis dessine tes notes.
3. **Arrangement** : choisis un pattern à gauche, clique dans une piste pour le poser, puis passe en mode **Morceau**.
4. **Table de mixage** : ajoute tes effets. Le master a déjà un limiteur.
5. **Fichier › Exporter** : WAV, MP3 et pistes séparées.

| Raccourci | Action |
|---|---|
| `Espace` | Lecture / stop |
| `Ctrl+Z` / `Ctrl+Y` | Annuler / rétablir |
| `Ctrl+S` | Enregistrer |
| `Ctrl+E` | Exporter |
| `F5` `F6` `F7` `F9` | Arrangement, Séquenceur, Piano roll, Mixage |
| `W S X D C V G B H N J ,` | Jouer l'instrument sélectionné (AZERTY) |
| `A Z E R T Y U I O P` | Octave du dessus |

## Architecture

```
src/
├── core/    Modèle du projet, paramètres, sérialisation, annuler/rétablir, kit de sons
├── dsp/     Filtres, enveloppes, oscillateurs, effets intégrés
├── audio/   Moteur temps réel (séquenceur, mixage, enregistrement, export), instruments, samples
├── vst/     Hébergement des plugins VST3
└── ui/      Interface Qt : panneaux ancrés, widgets dessinés, thèmes
```

Le moteur audio tourne dans son propre thread (miniaudio / WASAPI). Les panneaux modifient le projet sous verrou, et chaque action terminée est enregistrée dans l'historique d'annulation.

## Bibliothèques utilisées

| Bibliothèque | Rôle | Licence |
|---|---|---|
| [Qt 6](https://www.qt.io) | Interface graphique | LGPL v3 |
| [Qt Advanced Docking System](https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System) | Panneaux ancrés et onglets | LGPL v2.1 |
| [miniaudio](https://github.com/mackron/miniaudio) | Entrées/sorties audio, décodage WAV/MP3/FLAC | MIT-0 / domaine public |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) | Time-stretch et pitch-shift | MIT |
| [LAME](https://lame.sourceforge.io) | Encodage MP3 | LGPL v2 |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) | Hébergement de plugins VST3 | MIT |

Détails dans [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

## Contribuer

Les contributions sont les bienvenues : bugs, idées, code, sons, traductions. Lis le [guide de contribution](CONTRIBUTING.md).

## Licence

Halfstar Studio est distribué sous **licence Apache 2.0** ([LICENSE](LICENSE)). Les logos et la marque Halfstar appartiennent à Halfstar.
