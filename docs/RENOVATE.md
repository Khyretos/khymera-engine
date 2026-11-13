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
| `FROM` lines, workflow `image:` and `uses:` lines, `requirements.txt`, the Font Awesome link on the website | Renovate's built-in rules | Ubuntu, Alpine, MegaLinter, actions/checkout |

To see exactly what it finds, run it on a checkout without touching
anything (Node 24 or newer):

```sh
npx renovate --platform=local --dry-run=extract        # LOG_LEVEL=debug prints the full list
npx --package renovate renovate-config-validator .github/renovate.json
```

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

## Not watched (check these by hand now and then)

- SQLite: the version is encoded in the file name (`3540100`) and the year
  is in the URL.
- The RNNoise model, the fonts in `assets/fonts`, the sky images: plain
  files.
- Copies in `third_party/` that are pinned to a commit and not a tag (bc7enc,
  hfsm2, tinybvh, FSR 2, ImGuizmo, luacheck), and Tracy.
- wayland-scanner (its version comes from the installed Wayland), Emscripten
  and the Vulkan SDK on the build machines, apt packages (they follow the
  Ubuntu release of the image).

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
