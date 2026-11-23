# Renovate: how library updates get proposed

Renovate is a bot that reads the version numbers in the repository, looks up
whether a newer version exists, and opens a pull request for each one it
finds. `.github/renovate.json` at the repository root tells it where our version
numbers are. **Renovate never merges here** (`automerge` is off): a pull
request is a proposal, and it is merged by hand after the build and the
tests pass.

Without `.github/renovate.json`, Renovate only saw the container images, the CI
actions and the docs site's Python packages. The 50 or so code libraries are
pinned in ways it does not understand by itself (`GIT_TAG` lines in CMake,
copies in `third_party/`), so the list of outdated libraries had to be made by
hand (task 102, `research/library-updates.md`). The rules below close that
gap.

## What it watches, and through which rule

| Where the version is | Rule | Example |
|---|---|---|
| `GIT_REPOSITORY` + `GIT_TAG` in `CMakeLists.txt` and `build-setup/cmake/*.cmake` | CMake FetchContent | SDL, Dear ImGui, Jolt, spdlog, Opus (27 libraries) |
| `GIT_TAG` that is a commit hash | commit pin | stb (it has no releases) |
| `ARG ..._VERSION=` in a Dockerfile with a `# renovate:` comment above it | Dockerfile ARG | Node, Hugo, NDK, bundletool, libfuse |
| Hugo's download line in `.forgejo/workflows/docs.yml` | Hugo | |
| The Steam Audio zip and the Lua tarball URLs | their own rules | |
| The first line of `third_party/*/KKE_VENDORED.md` | copies in `third_party/` | astcenc, cgltf, FlatBuffers, HarfBuzz, OpenXR, RmlUi backends, simde, FSR SDK, SPIRV-Cross |
| `FROM` lines, workflow `image:` and `uses:` lines, `requirements.txt`, the Tabler Icons link on the website | Renovate's built-in rules | Ubuntu, Alpine, MegaLinter, actions/checkout |

To see exactly what it finds, run it on a checkout without touching
anything (Node 24 or newer):

```sh
npx renovate --platform=local --dry-run=extract        # LOG_LEVEL=debug prints the full list
npx --package renovate renovate-config-validator .github/renovate.json
```

## CI actions (task 102i)

Every `uses:` line in `.forgejo/workflows` and `.github/workflows` is read by Renovate's
built-in rule (checked with `renovate --platform=local --dry-run=extract`: all of them are found). Actions from GitHub (`actions/checkout`, `upload-artifact`,
`download-artifact`, `msvc-dev-cmd`, `setup-vulkan-sdk`) need the GitHub.com token on the bot's
side (below); the ones with a full `https://code.forgejo.org/...` address are looked up on
Forgejo itself and need no token. How we want them:

- **One pull request for all of them** (`groupName: "CI actions"`, label `ci-actions`).
- **Plain major tags** (`@v4`), never a digest pin: the actions are ones we trust, and a
  digest would turn every patch release into a pull request. Say so on the pull request
  if a tag should be pinned after all.
- **One version of each action across the workflows.** Today they differ (`checkout` is v4 in
  some files and v5 in others, `upload-artifact` v4 and v6); the first grouped pull request
  brings them level, and CI on kireserver must be green before it is merged.

The current Renovate release refused our config until 2026-11-23: `dependencyDashboard` was
written as an object (`{"enabled": true}`) and the key is a plain boolean, so the whole file was
reported as invalid (the validator and a dry run found it). `npx --package renovate renovate-config-validator .github/renovate.json` now runs in
CI (job `renovate-config`), so that cannot come back unseen.

## What a pull request cannot do by itself

Three kinds of pull request need a hand before they can pass; each gets a
label that says so.

- **`needs-checksum`**: the version sits next to a checksum or a commit hash
  (Lua, Steam Audio, Node, libfuse, squashfuse). Renovate changes the version;
  the checksum has to be replaced by hand in the same pull request, from the
  project's own download page.
- **`vendored`**: the library is a copy in `third_party/`. Renovate only changes
  the version written in the folder's `KKE_VENDORED.md`; the files are copied
  by hand, by the recipe in that same file.
- **`needs-port`**: a new Lua minor version or a new FSR SDK is real work,
  not a bump.

A version tag update for a normal `GIT_TAG` library needs nothing by hand:
the pull request changes the tag, CI builds and tests it. Remember to change
the library's row in `docs/DEPENDENCIES.md` in the same pull request
(`tools/ci/check_dependencies.py` only checks that every library has a row,
not the version in it).

## Not watched by Renovate, covered by `check_pins.py` (task 102h)

`python3 tools/ci/check_pins.py` reads our pin where we wrote it, asks the library's own
git repository what is newest (`git ls-remote`, public, no token), and prints a table;
`--strict` exits 1 when one is behind. The CI job `pinned-libraries` runs it on the schedule
(and by hand from the Actions page), so a library that fell behind turns that job red.
It only tells: Kees decides, and each `KKE_VENDORED.md` holds the update recipe.

| Library | Our pin | Compared with |
|---|---|---|
| SQLite | the file name in `CMakeLists.txt` (`3540100` = 3.54.1) | the newest `version-X.Y.Z` tag |
| Tracy client | the version in `docs/DEPENDENCIES.md` | the newest `vX.Y.Z` tag |
| bc7enc, HFSM2, tinybvh, FSR 2, ImGuizmo, luacheck | the commit in `third_party/<name>/KKE_VENDORED.md` | the newest commit of the default branch |

A new library pinned in one of these ways gets a row in `PINS` in `tools/ci/check_pins.py`;
`tools/ci/test_check_pins.py` fails when a pin it names can no longer be found, and shows a
library behind on purpose being reported.

## Nothing to compare (check by hand now and then)

- The RNNoise model, the fonts in `assets/fonts` and the sky images: plain files with no
  upstream version.
- wayland-scanner (its version comes from the installed Wayland), Emscripten and the
  Vulkan SDK on the build machines, apt packages (they follow the Ubuntu release of the
  image).

## What the bot needs on its side

- **A GitHub.com token** (read-only, no scopes, for public repositories).
  Almost every library here lives on GitHub; without a token Renovate skips
  them all with "github-token-required". It is set on the bot
  (`RENOVATE_GITHUB_COM_TOKEN`), never in this repository.
- Nothing else: the Forgejo side is the bot's own configuration.

## Rules of thumb for the rules

- Tags that are not plain version numbers get a `versioning` rule so that
  Renovate can order them: `release-3.4.20` (SDL), `VER-2-15-0` (FreeType),
  `vulkan-sdk-1.4.363.0`, `v1.93.0-docking` (Dear ImGui follows the docking
  branch only).
- Volk, Vulkan-Headers and SPIRV-Cross are one group: they must stay on the
  same Vulkan SDK version.
- Node stays on the 22 line until Forgejo's actions need a newer one.
- A new library pinned with `GIT_REPOSITORY` + `GIT_TAG` on GitHub is picked
  up with no change here. Anything pinned another way needs a rule, or a line
  in "Not watched".
