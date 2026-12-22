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
| `CPUS`, `MEMORY`, `JOBS` | 4, 16g, `CPUS` | how much of the machine a build takes |
| `EMSDK_IMAGE`, `NGINX_IMAGE`, `PLAYWRIGHT_IMAGE` | pinned in `common.sh` | the containers |
| `PREVIEW_PORT`, `PREVIEW_BIND` | (required), `localhost` | where the preview answers |
| `SOUNDS` | none | a folder with a library of CC0 sounds for the demos to bring along ([WEB.md](WEB.md) "Sound") |

## 1. Build the web demos

```bash
tools/website/web-demos/build.sh                 # every demo, about two to three hours
tools/website/web-demos/build.sh melt_demo       # or only some
```

`$WORK/results/build.txt` says for each whether it built (with the number of warnings outside third-party code) and
exported. `starter_game` also makes the playground (the starter game running `docs/website/demo-level`).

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

## 4. Publish (only when the owner says so)

On the server, with the compose file made from
[docker-compose.server.example.yml](website/docker-compose.server.example.yml):

1. Keep the running version: `docker tag khy-website:latest khy-website:before-<what>-<date>` and
   `docker save khy-website:before-<what>-<date> | gzip > before-<what>-<date>.tar.gz`.
2. Bring the new image over (build it there, or `docker save` and `docker load`), tag it `khy-website:latest`.
3. `docker compose up -d --no-build`.
4. Check the public address: `tools/website/check_demo_headers.py <address>` and
   `tools/website/web-demos/play.sh <address>`.

In the reverse proxy, for this site's address: send http on to https (Nginx Proxy Manager: "Force SSL"; the site also does
it itself when the proxy passes `X-Forwarded-Proto`), and keep request bodies small, because the site takes none (its
"Advanced" box: `client_max_body_size 64k;`). Otherwise the proxy stores up to its own limit of a stranger's upload on
disk before the site refuses it.

Roll back: tag the saved image `khy-website:latest` again and `docker compose up -d --no-build`.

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

