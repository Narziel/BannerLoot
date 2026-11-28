# Publier BannerLoot sur Nexus Mods

Même chaîne que TombLoot (`G:\Skyrim\TombLoot\PUBLISHING.md`). Tout ce qui va sur Nexus est en anglais ; le texte prêt est dans `NEXUS_PAGE.txt`.

## Faits vérifiés (2026-11-28)

- **Testé en jeu** sur Skyrim AE **1.6.1170** (Steam), dans la liste de l'auteur (TombLoot, DynamicContainerLoot, Madmen, Forsworn Fashion, AVExpansion, Lawbringer…), avec et sans Every Loot Counts : log sans avertissement, toutes les familles appliquées, réapplication au chargement d'une partie, remplacement en 23 à 32 ms au lancement.
- **Avec Every Loot Counts** (version de développement qui lit le message) : 23 400 paliers reçus, 15 coffres protégés envoyés et reçus.
- **Profil minimal** (SKSE, Address Library, USSEP, BannerLoot seul), testé le 2026-11-28 : log propre, réapplication au chargement, 12 à 16 ms.
- **Avec Open World Loot** (profil complet), testé le 2026-11-28 : les coffres falmers, parjures, orques et de sorciers modifiés par OWL lui sont laissés, le reste est remplacé ; 32 à 36 ms.
- **Pas testé** : SE 1.5.97, autres versions AE, VR (non pris en charge).
- **Vérifié en jeu** : coffres parjures, de corbière (Serpent's Bluff) et de nécromancien ouverts, contenu conforme au log. Non ouverts : coffres falmers, orques et de fort.
- **Dépendances** : SKSE64, Address Library. Aucun ESP, aucun script, rien dans la sauvegarde.
- **Licence** : GPL-3.0-or-later (imposée par CommonLibSSE-NG v13). `COPYING`, `THIRD_PARTY_LICENSES.txt`.

## Construire les archives

Commiter d'abord (l'archive source vient du dernier commit), puis :

```
cmake --build --preset release --target package_mod
cmake --build --preset release --target package_source
```

→ `G:/Skyrim/_build/BannerLoot/BannerLoot-<version>.zip` et `BannerLoot-<version>-source.zip`. La version vient de `project(... VERSION ...)` dans `CMakeLists.txt`.

## Étapes

1. Relire `NEXUS_PAGE.txt`, régler les lignes `[À DÉCIDER]` / `[À VÉRIFIER]`.
2. Images : `art/banner.png`, `art/key.png`, `art/series.png` (rendues par `art/render.ps1`), captures d'écran en jeu.
3. Créer la page, téléverser les deux archives (Main file, puis Miscellaneous pour la source).
4. Pour chaque version : étiquette git `v<version>` poussée sur GitHub (code source de la version, GPL 6 d), archive source sur Nexus en plus.

## Support

Demander les lignes `[Summary]` de `BannerLoot.log` : elles donnent, pour chaque pièce d'une autre faction, le chemin « coffre > liste > sous-liste » qui l'amène, et à part ce qui ne sort que sous le palier de la faction.
