# Export a game to the web

A **web export** turns your game into a folder (and a `.zip`) that plays in a web browser. Your friends do not install
anything: they open a link. You can put it on itch.io, on your own website, or on any web host that only serves files.

**You need:** a game that opens in the editor ([Open the editor](open-the-editor.md)) and **Emscripten**, installed once
(see "Install Emscripten" below). Without Emscripten the **Web (browser)** row in the Export window is greyed out and
says why.

## 1. Install Emscripten, once

Emscripten is the free tool that turns the engine into WebAssembly, the code browsers run.

1. Install the Emscripten SDK (`emsdk`, or your distribution's `emscripten` package; version 3.1.29 or newer).
2. Open a new terminal and type `emcc --version`. A version number means it is ready.
3. If you used `emsdk`, run `source ~/emsdk/emsdk_env.sh` in the terminal you start the editor from, so the editor can
   find it.

The full list of steps is in [Web export](../../WEB.md) "Build and export".

## 2. Tick Web in the Export window

1. Pick **File > Export Game**.
2. Pick your **Game** and a **Version**.
3. Under **Build for**, tick **Web (browser)**, in the left column. You need an engine built from its source for this row:
   in a download it is greyed and says so.
   You can tick it together with other targets (Windows, Linux, Android): one press of **Export** makes them all.
4. Press **Export**.

```figure
src: ../media/howto/export-window-targets.jpg
caption: The Export Game window (engine built from source) with Web (browser) ticked. Point at a row to read what it makes, or why it can't.
alt: The Export Game window: Game, Version and Into at the top, the Build for list in two columns with Web (browser) ticked and macOS, iOS, Nintendo Switch, PlayStation and Xbox greyed as not yet, then Options and the Export button.
1 @ 19,7: **Game** and **Version**.
2 @ 13,22: **Into**: the folder the export is made in. **Browse** picks another.
3 @ 27,31: **Build for**: tick one or more rows. The count on the right says how many.
4 @ 27,50: **Web (browser)**: ticked here. Point at it to read what you get and the itch.io tick.
5 @ 81,50: Greyed rows: point at one to read why (Apple's licence, the console makers' NDAs).
6 @ 19,96: **Export**.
```

The first web export compiles the whole engine to WebAssembly, which takes a long time (tens of minutes). Later exports
only build your game.

## 3. Find the result

When it says **Ready**, the export is in the **Into** folder:

| What | Where |
|---|---|
| the folder that plays in a browser | `web/<game>/` |
| the same, zipped for itch.io | `web/<game>.zip` |

A **New project** (one you made in the editor from a kit) works too: its own scripts, levels and art go into the page.
Nothing of anyone else's goes in, and licensed art packs (Synty and similar) never go into a web export.

## 4. Try it on your own PC

Browsers do not run a game when you just double-click `index.html`. Start the tiny server that comes with the engine:

```bash
python3 tools/packaging/web/serve.py web/<game>
```

Then open `http://localhost:8080/` in your browser. The page shows a loading bar, then the game starts.

## 5. Put it online

- **itch.io:** make a new project, choose **HTML** as the kind, upload `web/<game>.zip`, and tick **SharedArrayBuffer
  support** in the embed options. Save, and open the page.
- **Your own website or another web host:** copy the whole `web/<game>/` folder. The page includes `khy-isolation.js`,
  which fixes up hosts that cannot send the special headers below; the first visit reloads once.

> [!NOTE]
> **Why the special headers?** The engine works on several threads at once, and a browser only allows that for a page
> sent with two headers: `Cross-Origin-Opener-Policy: same-origin` and `Cross-Origin-Embedder-Policy: require-corp`
> (COOP and COEP). itch.io sets them when you tick SharedArrayBuffer support, `serve.py` sends them itself, and
> `khy-isolation.js` covers other hosts. If the game stays on the loading bar, this is the first thing to check.

## What does not work yet

- Some drawing is not on the web yet: terrain, ocean, particles and the 2D layer are missing in the browser.
- Settings and saves stay in that browser, on that device, for that page address. Clearing the site's data deletes them.
- Sound starts only after the player clicks, taps or presses a key on the page (a rule of every browser).
- Big files (Chinese, Japanese and Korean fonts, emoji, sky pictures) arrive a moment after the game starts; until then
  those texts show as boxes and the sky is a plain gradient.
- A phone browser works only as well as the phone's WebGL2 does.

## How big is it?

A small game downloads about 23 MB before it starts (the engine itself is most of it), then loads more while it runs.
Everything is gzipped. Your own art and sounds add to that, so keep them small. itch.io and other hosts have their own
upload limits: check theirs before you upload.

## Read more

- [Web export](../../WEB.md): how it works, frame times, online play from a browser.
- [Export a game](export-a-game.md): the other targets (Windows, Linux, Android).
