# Deploying the website and web demos

The website (docs/website, Hugo) and the manual at `/docs/` are one small nginx image. The browser demos are web
builds of the games (docs/WEB.md), packed and added to that image. Nothing built is kept in git: these steps make it
again. The scripts are in [tools/website/web-demos/](../tools/website/web-demos/).

## What you need

- Docker, on a Linux machine with some disk (a full web build of every demo needs about 15 GB).
- A work folder outside the repository: `export WORK=/path/to/webwork`.
- For the browser tests: `playwright-core` in a folder, `npm install playwright-core@1.65.0` there, then
  `export PLAYWRIGHT_MODULES=/that/folder/node_modules`.

| Setting | Default | Used for |
|---|---|---|
| `WORK` | (required) | builds, exports, logs and results |
| `SRC` | the repository the script is in | what is built and published |
| `CPUS`, `MEMORY`, `JOBS`, `LINK_JOBS` | 4, 16g, `CPUS`, 2 | how much of the machine a build takes (`LINK_JOBS`: programs linked at a time, which takes the memory) |
| `EMSDK_IMAGE`, `NGINX_IMAGE`, `PLAYWRIGHT_IMAGE` | pinned in `common.sh` | the containers; `EMSDK_IMAGE=installed` builds with this machine's own Emscripten and `bwrap` instead (then `CPUS` and `MEMORY` hold nothing back) |
| `PREVIEW_PORT`, `PREVIEW_BIND` | (required), `127.0.0.1` | where the preview answers; an address, no name |
| `SOUNDS` | none | a folder with a library of CC0 sounds for the demos to bring along ([WEB.md](WEB.md) "Sound") |
| `PAID_ART` | none | a folder of paid art on this machine, such as `assets/synty`: every packed file is compared with it |
| `PAID_DEMOS` | the four below | the demos that may bring paid art along, cooked; empty for none |

## 1. Build the web demos

```bash
tools/website/web-demos/build.sh                 # every demo, about two to three hours
tools/website/web-demos/build.sh melt_demo       # or only some
```

`$WORK/results/build.txt` says for each whether it built (with the number of warnings outside third-party code) and
exported. `starter_game` also makes the playground (the starter game running `docs/website/demo-level`).

**Public demos hold only truly free art, but for four.** The owner chose on 22 December 2026 that Racing, Pet companion,
Sandbox and Flying bring their paid art along, cooked, packed and encrypted (`PAID_DEMOS` in `common.sh`). For those,
put the art cooked with this tree's key in `$WORK/cooked/<target>/` ([COOKED_ART.md](COOKED_ART.md)); that folder is the
one way paid art gets into an export, so no other demo has one. `build.sh` then opens every finished export with
[check_demo_art.py](../tools/website/web-demos/check_demo_art.py) and moves one with a paid file to `$WORK/refused/`: any
paid file in the other demos, a raw one in these four. `preview.sh` checks again and stops. A new free file the
repository doesn't hold is refused too, until that script and [DEPENDENCIES.md](DEPENDENCIES.md) name it. The script
also reads a demo's folder as a site serves it, by names only.

For a release, build from the tagged commit, with this machine's Emscripten and few jobs:

```bash
export WORK=/path/to/new-webwork SRC=/path/to/checkout-of-the-tag SOUNDS=/path/to/cc0-sounds PAID_ART=/path/to/assets/synty
EMSDK_IMAGE=installed JOBS=4 LINK_JOBS=1 tools/website/web-demos/build.sh
grep -E 'failed|REFUSED' "$WORK/results/build.txt"     # must print nothing
```

Keep `$SRC/build-web` and `$WORK/emcache`: a next build in the same folder compiles only what changed.

## 2. Start them in a browser

```bash
tools/website/web-demos/smoke.sh melt_demo water_demo
```

Each demo is packed, served with the site's own nginx rules and started in Firefox. `$WORK/results/smoke.jsonl` has a
line per demo (state, frames drawn, errors); the pictures are in `$WORK/results/smoke/`. `SMOKE=phone` in front
runs the same as a phone held sideways, in Chromium with touch (`results/phone.jsonl`, `results/phone/`): it says
whether a demo starts and takes a finger, not how fast it runs or whether a real phone has the memory. `SMOKE=deep`
plays each one in Firefox for a couple of minutes (menus, walking, actions, scenes, pause) to find crashes past the
start (`results/deep.jsonl`). A demo that stops:
`tools/website/web-demos/trace.sh crowd_demo` relinks it with function names and prints the error's stack.

Controllers and keys: `tools/website/web-demos/pads.sh <address of the preview>` plays emulated Xbox, PlayStation and
8BitDo pads and the demo page's keyboard focus in Chromium and Firefox (`results/pads-*.jsonl`, `results/pads/`).

Only offer a demo on the site when this shows it running **and** its picture shows the game. Then write
`docs/website/data/demo_web.yaml`, which says which are playable (`url`) and why the others are not (`blocked`):

```bash
tools/website/web-demos/demo_web.py "$WORK/logs"                       # every demo with an export
tools/website/web-demos/demo_web.py "$WORK/logs" sea-demo="it stops"   # one kept off, with the reason
```

## 3. Preview the whole site

```bash
PREVIEW_PORT=<port> tools/website/web-demos/preview.sh
tools/website/web-demos/play.sh http://localhost:<port>      # presses every Play button in Chromium and Firefox
```

`preview.sh` builds `khy-website:preview` from the repository's HEAD (commit your changes first), with the playground
and every demo `demo_web.yaml` offers, runs it read-only and without privileges, and checks the headers
(`tools/website/check_demo_headers.py`).

Without new web builds: `DEMOS_FROM=<image of an earlier site>` takes the playground and the demos from that image as they
are, but for those `demo_web.yaml` no longer offers. A demo with `back: "after the alpha"` there shows on its page that it
is offline until then. **The alpha's site is made this way**, from the site of 22 December without the four demos above;
the web builds are made again after the alpha.

**The released files on the Download page** come from the files themselves, so the tagged code doesn't change after the
tag. Its texts are in `docs/website/data/downloads.yaml`; the version, sizes, addresses and SHA-256 are in a file made here:

```bash
tools/website/release_files.py <tag> <folder with the packages> > "$WORK/release.json"   # or: <tag> --github
RELEASE="$WORK/release.json" DEMOS_FROM=<image> PREVIEW_PORT=<port> tools/website/web-demos/preview.sh
```

It stops when a file is missing or isn't the one its `.sha256` names. The devlog post about the release gets the release day
(`--date`, today by default) in its title and date. Without `RELEASE` the page says the downloads are on
their way.

## 4. Publish (only when the owner says so)

On the server, with the compose file made from
[docker-compose.server.example.yml](website/docker-compose.server.example.yml):

1. Keep the running version: `docker tag khy-website:latest khy-website:before-<what>-<date>` and
   `docker save khy-website:before-<what>-<date> | gzip > before-<what>-<date>.tar.gz`.
2. Bring the new image over (build it there, or `docker save` and `docker load`).
3. Switch with [publish.sh](../tools/website/publish.sh), which asks the public address before and after, and puts the old
   site back by itself when it doesn't answer:
   `SITE_ADDRESS=<address> COMPOSE_DIR=<folder> tools/website/publish.sh khy-website:<new> <what>-<date>`
   (`CONTAINER` and `SITE_IMAGE` when they aren't called `khy-website`).
4. Check the public address: `tools/website/check_demo_headers.py <address>` and
   `tools/website/web-demos/play.sh <address>`.

Don't switch with `docker compose up` alone. The reverse proxy finds the site by a name on its network, and a name that is
not in the compose file is gone when the container is made anew: then the whole site answers 502 (22 December 2026, 42
seconds). The example compose file has the name `kke-website` for that; `publish.sh` also carries over every other one.
It carries over networks too: one the new compose file dropped on purpose has to be left by hand afterwards
(`docker network disconnect <network> <container>`).
`tools/website/test_publish.sh` tries all this against a small proxy on your own machine.

In the reverse proxy, for this site's address: send http on to https (Nginx Proxy Manager: "Force SSL"; the site also does
it itself when the proxy passes `X-Forwarded-Proto`), and keep request bodies small, because the site takes none (its
"Advanced" box: `client_max_body_size 64k;`). Otherwise the proxy stores up to its own limit of a stranger's upload on
disk before the site refuses it.

Roll back: `publish.sh khy-website:before-<what>-<date> back-<date>`.

## The demo packs

`tools/packaging/web/site_demo.py` turns a web export into the files the site serves: the page's inline script and
style become files (the site's content security policy runs no inline script), and the game's file packs are
encrypted (AES-256-CTR) under names new on every build, opened by the page itself while it loads. This makes copying
a demo's files more work, not impossible: the page that opens them has to hold the key.

**The key is never in git.** `preview.sh` and `smoke.sh` make a new key for each run in a temporary folder outside the
site's files and delete it afterwards. Calling `site_demo.py` yourself without `--shared` and `--key` also uses a new
random key each time.

## Downloads

Files offered beside the site, such as a game's .apk (`docs/website/data/android.yaml`), are not built into the
image. Mount the one folder that holds them, read-only, at `/usr/share/nginx/html/downloads` (in the compose file:
`- /path/to/releases:/usr/share/nginx/html/downloads:ro`, with the .apk files in its `android/` folder), so there is
one copy of each. Everyone who can open the site can fetch what is mounted there, also when no page links to it: hiding
a button (`freeArtOnly` in `hugo.toml`) does not take the file away. Check each build's art licences first. `tools/friends`
builds carry paid art and are for friends only.

**The alpha site mounts no downloads folder.** Its own files are on the release page, and the two Android apps of
2026-11-30 have paid art in them. After publishing, their addresses must answer 404:
`curl -sI <address>/downloads/android/<name>.apk`.

