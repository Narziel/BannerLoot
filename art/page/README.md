# Nexus page images of the family

The Nexus descriptions of Every Crumb Counts, Every Coin Counts, TombLoot and BannerLoot are dressed with images hosted here
and shown through their raw GitHub address (`https://raw.githubusercontent.com/Narziel/BannerLoot/main/art/page/<mod>/…`):
keep the paths and names, and push after each change.

- `page.html` draws them in SVG (original artwork, transparent background): section headers, the divider, and the four
  strengths of each mod, with its own accent colour (`MODS` at the top of the file).
- `dress.pl <NEXUS_PAGE.txt> <mod>` turns a page's gold section titles into header images, its `[line]` into dividers, puts
  the strengths after the opening story, and prints the headers to draw (`slug|TITLE`): save them as `<mod>/headers.txt`.
- `render-page.ps1 [mods…]` renders `<mod>/h-*.png`, `divider.png` and `features.png` with Microsoft Edge headless.

For a new mod of the family: add it to `MODS`, run `dress.pl` on its page, then `render-page.ps1 <mod>`.
