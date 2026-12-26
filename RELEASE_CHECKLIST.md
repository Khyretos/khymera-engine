# Before the first public push

Everything here happens **once, right before** the first push that makes the current history public, and the checks again
before each release. Making a release itself: [RELEASES.md](RELEASES.md).

The repository's GitHub address has been public since 2026-09-26 ([GO_TO_MARKET.md](GO_TO_MARKET.md) 2.8), so "first
public push" means **the first push to GitHub, or to anything GitHub mirrors, of any commit that carries the files
below**. Pushing the newest branch before the rewrite publishes them for good.

## 1. Rewrite history: remove the Quaternius Source-tier clips

Decided by Kees (2026-11-26, "purge it"). The free (Standard) tier replaced them in commit "Starter animations: only the
free (Standard) Universal Animation Library editions ship", but the old files are still in history. **Not before the push
is next**: it changes every commit hash from where they first appear.

| Blob | Path | First added |
|---|---|---|
| `b0e49159dba46b3c9ab9cba6d1fcfaf0d0e8a1d2` | `assets/animations/starter/UAL2_Starter.fbx` | 2026-11-26 |
| `df5285a6adf7b56b42bfc6e38ba90238f9e6aaef` | `assets/animations/starter/UAL2_Starter_RM.fbx` (the old file) | 2026-11-26 |

Remove them **by blob id, not by path**: `UAL2_Starter_RM.fbx` is also the name of the free-tier file that ships now
(blob `5ba480f127501839b838e87e47b932c65391d9ff`), which stays.

1. Before: `git log --all --oneline --find-object=<blob>` for both, and `git for-each-ref --contains <commit>` to see
   every branch, tag and remote that has them. Fetch every remote first.
2. In a fresh mirror clone, with [git-filter-repo](https://github.com/newren/git-filter-repo) installed:

   ```bash
   printf '%s\n' b0e49159dba46b3c9ab9cba6d1fcfaf0d0e8a1d2 df5285a6adf7b56b42bfc6e38ba90238f9e6aaef > /tmp/purge-blobs
   git filter-repo --strip-blobs-with-ids /tmp/purge-blobs
   ```

3. Verify over the whole history that none remain (this must print nothing), and that the free-tier file is still there:

   ```bash
   git rev-list --all --objects | grep -E '^(b0e49159dba46b3c|df5285a6adf7b56b)'
   git ls-tree HEAD assets/animations/starter/
   ```

4. Push the rewritten branches and tags, re-clone from the server into an empty folder, run step 3 there and look at the
   size (`git count-objects -vH`).
5. Update everything made from the old history: bundles, open branches and worktrees (rebase or re-create them), every
   other clone, and both servers (Forgejo and its GitHub mirror). One old clone pushed afterwards brings the files back.

### Also in the same rewrite: four editor run logs

Committed by mistake on 2026-12-03 in c39444a59 (removed again in ae651755f; `games/*/logs/` is ignored since). Not
art, but local paths and about 17 MB of log. Add these blob ids to `/tmp/purge-blobs` in step 2, and to the check in
step 3 (it must print nothing for them too).

| Blob | Path |
|---|---|
| `e21c4e6859ff00709edf06bb562aa784a3284f4a` | `games/chaos_buddies/logs/editor-run.log` |
| `7a67f1c902c0111549894892927347473d350f45` | `games/first_lua_game/logs/editor-run.log` |
| `e65210e365c8fbb031fd72142f4ad0cf15e734c1` | `games/kreative_destruction/logs/editor-run.log` |
| `31f5713aef8079699e8ff033eba4066e95c836d8` | `games/showcase/logs/editor-run.log` |

### Also in the same rewrite: the old test key password (G235)

Until 2026-12-05 build-setup/android/build_apk.py held the local test key's password in plain text (the line
`password = "..."` in signing_key, under both the old and the new engine name). The key on the builder still uses it, so
that string must leave the history too: write a `--replace-text` file for `git filter-repo` with the old password
(each spelling, from `git log -p -S'local test' -- build-setup/android/build_apk.py`) mapped to REMOVED, in the same
rewrite, and check with `git log --all -S'<the old password>' --oneline` that nothing is left. Never write it into
a tracked file. The key itself never was in git; keep it and its new `.password` file out of anything shipped.

## 2. History holds no paid art

```bash
git rev-list --all --objects | cut -d' ' -f2- | grep -iE '(synty|polygon|mixamo|unity-store|shapeforms).*\.(png|jpg|tga|psd|fbx|glb|wav|flac|ogg|mp3|zip|7z|unitypackage)$'
```

Must print nothing (it did on 2026-11-26). Also look through every model, picture, sound and archive in history
(`... | grep -iE '\.(fbx|obj|glb|gltf|vrm|blend|kkhpack|zip|7z)$'`) and be able to say where each came from: a file
renamed from a pack matches no pack name.

## 3. History holds nothing private

- No art keys: `git log --all --oneline -- .khy-art.key .khy-art.build` prints nothing.
- Private network addresses: `python3 tools/ci/check_no_addresses.py` checks today's files only. 22 commits in history
  changed a line with a private network address (2026-11-26: `git log --all -G'192\.168\.[0-9]+\.[0-9]+'`): read them,
  and add those that matter to the rewrite of step 1.
- A secret scanner over the whole history (none is installed on the build PC yet).

## 4. Credits and licences

- `python3 tools/ci/check_credits.py` (the pending list must be empty), `check_licences.py`, `check_dependencies.py`.
- Sound packs marked `check` in the sound library ([AUDIO.md](AUDIO.md) "Licences and credits"): say which store each came
  from, or swap it out.
- Downloads and exports carry `THIRD_PARTY_LICENSES.txt`.
- **Before each alpha, beta or release:** start CI on Forgejo by hand with `release` ticked, on the commit that gets the tag.
  Then the shipping, Release and Android builds, the demos, coverage and the checkers over every file run too; an
  ordinary run leaves them to GitHub.
- **Before the beta:** start the workflow "Beta builds" by hand on Forgejo and on GitHub, and let it end green. It holds the
  low-end build and the free (CC0) build, which don't run at every push since 2026-12-23.

## 5. What goes out gives nothing away

- Downloads: the art guard and the allow-list pass (`tools/packaging/package.sh` runs both).
- A game with licensed art, exported sealed (the default, [EXPORT.md](EXPORT.md) "One sealed file"), gives ordinary
  tools no picture, model or sound: `python3 tools/packaging/extract_probe.py <export folder>` exits 0.
- Never publish an export made with **Include assets**.

## Which PC builds

Since 2026-12-23 (Kees) every Forgejo job of the engine runs on soucouyant, so that the other PCs are free for the other
projects. Only the tests on real Windows need the Windows PC, and macOS needs a Mac. It is for now: to let every PC take jobs again,
revert the commit "CI: every engine job runs on soucouyant for now", or put back the name each `runs-on` line
in `.forgejo/workflows/` says it was.
