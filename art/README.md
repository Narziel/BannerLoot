# Nexus images

- `key.png` (1920x1080): primary image and thumbnail.
- `banner.png` (1920x480): page header. Nexus writes the breadcrumb, the mod name and the stats over its lower left, and its buttons over the lower right: `nexus-mock.html` shows the banner under a rough copy of that header, to check nothing important is hidden.

Both are drawn in SVG by `art.html` (original artwork, no game asset) and rendered with Microsoft Edge headless:

```
& .\art\render.ps1
```

The script downloads the fonts once into `art/fonts/` (Cinzel and Cormorant Garamond, SIL Open Font License, from Google Fonts; not kept in git). To change a size, edit `--window-size` in the script and the layout in `art.html` (`?key` / `?banner`).

`series.png` (1920x1080) shows the whole series: the key art of each published mod and a question mark for each mod still to come. It is drawn by `series.html` from the `key.png` of the sibling repositories (`../../Disette-EN/art/` for Every Crumb Counts, `../../EveryCoinCounts/art/`, `../../TombLoot/art/`) and rendered by the same script. When a mod of the series comes out, replace one question mark by its key art in `series.html`.

The Nexus pages of the family show `series.png` through its raw GitHub address (`https://raw.githubusercontent.com/Narziel/BannerLoot/main/art/series.png`): keep it at this path and name, and push it after each change, so every page shows the new mosaic.

`family/every-crumb-counts-banner.png` is a copy of the banner of Every Crumb Counts (`../../Disette-EN/art/banner.png`), whose repository is not on GitHub: its Nexus page shows it from here. Copy it again after re-rendering it.
