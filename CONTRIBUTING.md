# Contribuer à Halfstar Studio

Merci de vouloir aider ! Que tu sois beatmaker, développeur ou les deux, il y a de la place.

## Signaler un bug ou proposer une idée

Ouvre une [issue](https://github.com/HalfstarNetwork/Halfstar-Studio/issues) avec le modèle adapté. Pour un bug, indique les étapes pour le reproduire et ta version de Windows.

## Proposer du code

1. Forke le dépôt et crée une branche : `git checkout -b feat/ma-fonctionnalite`
2. Compile avec `build.bat` (ou `cmake --preset windows-msvc`)
3. Vérifie que l'export fonctionne toujours : `"Halfstar Studio.exe" --export test.wav`
4. Ouvre une pull request vers `main`

### Conventions

- **C++20**, formatage avec `.clang-format` (`clang-format -i fichier.cpp`)
- Les textes de l'interface sont **en français**, écrits pour des débutants
- Le code et les commentaires sont en français
- Rien d'allocation, de verrou bloquant ni d'entrée/sortie dans le thread audio en dehors de ce qui existe déjà
- Messages de commit au format [Conventional Commits](https://www.conventionalcommits.org/fr/) :
  `feat(ui): …`, `fix(audio): …`, `docs: …`, `build: …`

### Ajouter un effet ou un paramètre d'instrument

1. Déclare ses paramètres dans `src/core/Params.cpp` (nom, plage, unité, groupe)
2. Implémente le traitement dans `src/dsp/Effects.cpp` ou `src/audio/Instruments.cpp`

L'interface (boutons, listes, automation) est générée automatiquement à partir de la table de paramètres.

## Sons

Les sons fournis doivent être **originaux** ou sous licence libre compatible. Le kit de base est généré par synthèse dans `src/core/KitGenerator.cpp`.
