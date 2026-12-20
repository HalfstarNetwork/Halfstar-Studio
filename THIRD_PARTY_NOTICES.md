# Composants tiers

Halfstar Studio utilise les composants suivants. Ils sont téléchargés au moment de la compilation et ne sont pas inclus dans ce dépôt.

| Composant | Version | Licence | Lien |
|---|---|---|---|
| Qt | 6.8.3 | LGPL v3 | https://www.qt.io/licensing |
| Qt Advanced Docking System | 4.5.0 | LGPL v2.1 | https://github.com/githubuser0xFFFF/Qt-Advanced-Docking-System |
| miniaudio | 0.11.22 | MIT-0 ou domaine public | https://github.com/mackron/miniaudio |
| Signalsmith Stretch | 1.4.0 | MIT | https://github.com/Signalsmith-Audio/signalsmith-stretch |
| Signalsmith Linear | 0.6.4 | MIT | https://github.com/Signalsmith-Audio/linear |
| LAME | 3.100 | LGPL v2 | https://lame.sourceforge.io |
| VST3 SDK | 3.8.0 | MIT | https://github.com/steinbergmedia/vst3sdk |

## Bibliothèques LGPL

Qt, Qt Advanced Docking System et LAME sont **liés dynamiquement** : ce sont des DLL séparées (`Qt6*.dll`, `qtadvanceddocking-qt6.dll`, `mp3lame.dll`) placées à côté de l'exécutable. Tu peux les remplacer par ta propre version compatible, comme le prévoit la LGPL. Leur code source est disponible aux adresses ci-dessus.

## Marque

VST est une marque déposée de Steinberg Media Technologies GmbH.
