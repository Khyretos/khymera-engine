# Kreative Destruction: design pages

The game's design pages, kept in the game so the editor and its assistant can read them (Kees 8 Dec 11:58). Each page is
here three ways: markdown text (read and search it), its diagrams as PNG pictures plus a full-page picture in `images/`, and the
page's own HTML in `pages/` (open it in a browser; edit it there and run the export again).

| Page | What | Published copy |
|---|---|---|
| [game-design.md](game-design.md) | Game design: story, core loop, tools, power trees, progression | https://claude.ai/artifact/Epwd2kpddA8FyHdxunzGxB |
| [town1-layout.md](town1-layout.md) | Town 1 map, v8, approved 8 Dec 11:43 ("perfect as it is"): build from this | https://claude.ai/artifact/F36Nkw6W7SkAcgfnisLsBr |
| [vehicles.md](vehicles.md) | The fleet: each vehicle's use, level, trailer and container truck plans | https://claude.ai/artifact/WPjbAToZaKvkaDCMMihp9k |
| [town1-house-brief.md](town1-house-brief.md) | Brief for the town 1 house generators (row, semi, villa) | |

Newer decisions win over older ones; the newest also sit in [../DECISIONS.md](../DECISIONS.md).
The vehicle pictures are renders of the Synty POLYGON_Construction models (screenshots only, no model files).
Export recipe: render each page with Playwright, screenshot each diagram as the page draws it (Playwright), convert the rest with `pandoc -t gfm`.
