# Branding: Khymera Engine

The engine is **Khymera Engine**, a product of **Kreative Kompas**. Its motto is
**Fuse your ideas**. Until 2026-11 it was called Kreative Kompas Engine (KHY,
repository `khymera-engine`). The code names did not change (the list at the end).

## Whose it is

The code is MIT. The brand (the names Khymera Engine and Kreative Kompas, the
logos, the app icon, the mascot art, the banners) belongs to Kreative Kompas and
is not part of that licence: [TRADEMARKS.md](../TRADEMARKS.md). A credit from
projects made with the engine is asked, never required:
[Credit Khymera](CREDIT_KHYMERA.md) has the line, the badge and the snippets.

## Where the names live

| Place | What to edit |
|---|---|
| Programs (window titles, launcher, About, installer, error boxes, loading screen) | [`engine/include/khy/Branding.h`](../engine/include/khy/Branding.h); `khy/EngineName.h` takes them from there |
| The manual (offline and online) | [`tools/docs_site/book.py`](../tools/docs_site/book.py) (home page, footer, link previews), `book/book.css` |
| The website | `docs/website/hugo.toml` (`title`, `tagline`, `maker`), `layouts/`, `assets/css/` |
| The intro and the loading screen | [`engine/src/LogoIntro.cpp`](../engine/src/LogoIntro.cpp), `engine/shaders/logo_backdrop.frag` |

## The art

Everything is in `assets/branding/`:

| Path | What it is |
|---|---|
| `app-icon.png` | **The app icon's one source** (1024 px, square, opaque). Variant A of the kit: the reduced isotipo on black |
| `khymera/light/` | What light themes show: the kit's positivo logos with the orange (eyes, the A's triangle) in Kreative Kompas violet `#5C398E` (Kees 2026-11-29), made by `make_icons.py` |
| `khymera/logo/` | The logos used (SVG and PNG): vertical, horizontal and the reduced isotipo (no particles), each for dark (`negativo`) and light (`positivo`) backgrounds |
| `khymera/icon-variants/` | The icon variants A to D to choose from |
| `khymera/web/` | The kit's favicons, web manifest, social picture, colour tokens and head snippet |
| `khymera/LEEME.md` | The brand kit's own rules (Spanish) |
| `generated/` | Every size and format made from the sources: never edit by hand |
| `banner.png` | The README banner |
| `kreative-kompas/` | The company's own logo files (its README names the source files): `logo-horizontal.svg` from `Kreative_Kompas_Mesa de trabajo 1 copia 2.svg`, `logo-horizontal-white-text.svg` from `Kreative_Kompas (texto blanco)_Mesa de trabajo 1 copia 2.svg`, `logo.svg` from `Kreative_Kompas_Mesa de trabajo 1.svg` |
| `generated/kk-signature-*.png` | "A product of" with that logo: the loading screen, About, the manual, the badges and the banner (the website uses the SVGs). With a 4 px clear border, as `logo-*.png`: a picture cut tight to its art showed its far edge at the near one when drawn (the top ring's orange under the violet, a mark before "A", Kees 2026-12-01) |
| `kreative-kompas-logo.svg` | The company's logo (`khy/LogoMesh.h` builds a 3D mesh from it) |

### Swapping the app icon

```bash
python3 tools/branding/make_icons.py --use C   # one of the variants A to D
```

or replace `assets/branding/app-icon.png` with any square picture of 512 px or
more and run `python3 tools/branding/make_icons.py`. Rebuild: the window and
taskbar icon, the Linux desktop entry (`./khy install-icon`), the Windows
`.exe` icon, the macOS `.icns`, the iOS icons and the Android launcher icons
(every density and the adaptive icon, on the picture's corner colour) all
follow. `make_icons.py --check` fails when `generated/` is older than its
sources. The website's and manual's favicons are the kit's own files in
`khymera/web/` and `docs/website/static/`.

### Rules from the brand manual

- Never stretch, rotate, recolour or rearrange a logo; never on a busy or
  low-contrast background. The one agreed variant: on light themes the orange
  eyes and triangle are violet (`khymera/light/`).
- Smallest widths: vertical logo 120 px, horizontal 160 px, isotipo 48 px,
  reduced isotipo 24 px. Under 120 px drop "GAME ENGINE". Use the reduced
  isotipo (no particles) for small sizes.
- Clear space round a logo: twice the height of the "GAME ENGINE" bar.

### Colours and type

| Colour | Hex |
|---|---|
| Black Quimera | `#0A0A0A` |
| Ignition Orange | `#F56E0A` |
| Kreative Kompas violet (light themes' accent) | `#5C398E` |
| White | `#FFFFFF` |
| Carbon | `#17171A` |
| Steel | `#2A2A30` |
| Smoke | `#8A8A93` |
| Bone | `#F2F0EB` |

About 60 % black, 25 % white, 10 % orange, 5 % neutrals. Text on orange is
black; running text is not orange.

Headings: **Saira Condensed Black Italic**; text: **Saira** (Omnibus-Type,
[Google Fonts](https://fonts.google.com/specimen/Saira), SIL Open Font License
1.1, [`Saira-OFL.txt`](../assets/fonts/Saira-OFL.txt), shipped with the
programs, the manual and the website). The files:

| File | What it is |
|---|---|
| `assets/fonts/Saira-Variable.ttf` | Saira as Google Fonts ships it (all weights and widths): the manual's text |
| `assets/fonts/Saira-Regular.ttf` | The loading screen's small line |
| `assets/fonts/SairaCondensed-BlackItalic.ttf` | Headings and the motto on the loading screen, in the manual and on the website |
| `assets/fonts/SairaCondensed-Bold.ttf` | Subheadings |
| `docs/website/static/fonts/saira*.woff2` | The website's compressed copies |

The condensed styles are cut from Saira's variable fonts at width 75
(`tools/branding/make_fonts.py`; Google Fonts has no condensed italic file).
The editor's panels keep their own text face (Inter, or the one picked in
Settings).

## Intro and loading screen

Every game opens with the Khymera intro (4.5 s, skippable;
`setIntroEnabled(false)` or `KHY_SKIP_INTRO=1` turn it off): the brand kit's
loading screen, with the stripes sliding in, the logo, the motto and who makes
it. The last frame stays up as the loading screen with an orange progress bar,
in games and in the editor.

## Shorts

[`tools/shorts/make_short.py`](../tools/shorts/make_short.py) makes a vertical
video from engine clips in this look: title, BEFORE and AFTER, a caption, the
closing card with the logo, and the **watermark**, the reduced isotipo see-through.
Between before and after it sits in the middle of the divider; in a single
picture it sits in a corner (or at a spot the spec names) where it covers none
of the action. [`tools/shorts/short-01.json`](../tools/shorts/short-01.json) is a
filled-in example:

```bash
python3 tools/shorts/make_short.py tools/shorts/short-01.json short.mp4 --root CLIPS_FOLDER
```

## Old names kept on purpose

| Kept | Why |
|---|---|
| The `khy` C++ namespace and `khy/` headers, `khy_*` programs and targets, the `./khy` launcher (also `./khymera`), `KHY_*` options and environment variables | Code names: renaming them is its own step (every game and script uses them) |
| `.khy/` project folders, the `khy.project` and other `khy.*` file formats, `.kkb` and `.ktx2` files | Saved projects must keep opening |
| `com.kreativekompas.*` application ids | The ids of installed apps and desktop entries; the maker's name |
| Saves and settings under `KreativeKompas/`, the `Kreative Kompas Projects` folder, the installed folder (`kreative-kompas`, `Programs\Kreative Kompas`) and its registry key | Existing games, recent lists and installs must keep working |
| `~/.cache/khymera-engine`, `~/.config/khymera-engine`, the benchmark's `Kreative Kompas/KHY Benchmark` and `Download/KHY Benchmark` result folders | Existing caches, signing keys and results |
| The repository `khymera-engine`, its GitHub and Pages addresses, `engine.kreative-kompas.com` | Hosting: renaming the repository is a separate decision |
| Download file names (`khymera-engine-<version>-*`, `khy-*.apk`) | Release and packaging scripts read them; rename with the code names |
| The release title in `.github/workflows/` | CI configuration, left to the maintainer |
| The editor themes **Kreative Kompas** and **Kreative Kompas Light** (`kk`, `kk-light`) | The company's colour themes, saved by name in the editor's settings. A Khymera theme could be added |
| `kreative-kompas-logo.svg`, `khy/LogoMesh.h`, `logo.vert`/`logo.frag` | The company's logo, still available to games; the intro no longer draws it |
| "KHY virtual gamepad" and the other virtual device names | Input settings can match a device by its name |
| `docs/HISTORY.md`, dated devlog posts, `docs/qwen-log/`, `docs/qwen-situations/`, games' task and decision logs, `third_party/FEMFX` (`KHY_FORK.md`, `khy:` patch marks) | Records of what happened under the old name |
| *Kreative Destruction* | A game's own name |
| `Kreative Kompas` in the licence, certificates and "a product of" lines | The company |
