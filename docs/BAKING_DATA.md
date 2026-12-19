# Baked data: fast binary files beside the text

Authors write data as JSON or YAML (docs/DATA_FILES.md): easy to read, diff
and edit. Reading text is slow, though. A 50,000-object scene takes about
190 ms to parse as JSON and about 2 s as YAML. The same scene read from a
FlatBuffers file takes under 2 ms, with no memory allocated for the read
itself (the data-bench kit in the plan measures this).

So the engine keeps both:

- **The text file is the source.** You edit it, commit it, review it.
- **The baked file (`.kkb`) is a cache.** `khy_bakedata` writes it beside the
  text, and the engine reads it instead whenever it is still up to date.

Scenes are baked so far. Other data kinds will follow the same pattern.

## Baking

```sh
khy_bakedata scenes games            # bake every scene under these folders
khy_bakedata --check scenes games    # exit 1 when a .kkb is missing or stale
```

`forest.scene.json` (or `.yml` / `.yaml`) becomes `forest.scene.kkb`. The tool
reads each scene exactly as the engine does, with the same checks, so a
scene that would fail to load also fails to bake.

`.kkb` files are in `.gitignore`: they are build output, never committed.

## When the engine uses a .kkb

`SceneFile::load("scenes/forest.scene.json")`:

| What is on disk | What is read |
|---|---|
| text only | the text |
| text and a `.kkb` baked from that exact text | the `.kkb` |
| text and a `.kkb` from an older version of the text | the text (a debug-level note says to bake again) |
| text and a damaged `.kkb` | the text, with a warning |
| `.kkb` only (a shipped game) | the `.kkb` |
| neither | an error naming the file |

"That exact text" means each `.kkb` stores `hash64` of the text it was baked
from (`khy/Hash.h`). Editing the text by hand therefore can never be
hidden by an old bake. Touching a file without changing it doesn't matter.

Pass a `SceneFile::LoadInfo*` to `load` to learn which file was used and
why.

## Safety

A `.kkb` may come from a mod or a download. Before anything is read,
`SceneFile::fromBaked`:

1. checks the file identifier (`KSCN`),
2. runs the FlatBuffers verifier over the whole buffer, so no offset can
   point outside it,
3. checks the bake format version,
4. applies the same limits as the text loader (grid sizes, breakable
   materials, collision kinds).

The tests cut a baked file at every length and flip bytes all through it.
Each damaged file is refused or reads as a valid scene, never out of
bounds.

## Changing the format

The schema is `engine/schemas/scene.fbs`. The generated reader,
`engine/generated/baked/scene_generated.h`, is committed, so building the engine
needs no `flatc`. After editing the schema:

```sh
FLATC=/path/to/flatc tools/bakedata/regen_schemas.sh   # flatc 25.12.19
```

Adding fields at the end of a table keeps old `.kkb` files readable. For any
change that older bakes can't be read with, raise `kSceneBakeVersion` in
`engine/src/SceneBake.cpp`. Every older bake then counts as stale, and the
text is read until you bake again.

Format 3 added `look_json`: an object's own material colours and paint as
one JSON text (`{"colors": {...}, "paint": {...}}`), left out when it has
neither. It is the same text the scene file keeps under those keys.

Format 2 (G899) added the editor's own fields to each object: `script`,
`label`, `group`, `tint` and `hidden`. Format 1 dropped them without a
word, so a shipped game lost its tinted roads and showed its invisible
walls. The format was raised so those bakes count as stale. The reader's new
parts were written by hand, the way `flatc` writes them. Running
`regen_schemas.sh` should change nothing; if it changes the reader, commit
its output.

## Why FlatBuffers

It reads in place (no parse step), verifies untrusted input, keeps old files
readable as the schema grows, and is header-only at runtime
([FlatBuffers](https://github.com/google/flatbuffers), Apache-2.0). The same
format is planned for network snapshots and session tapes
(docs/DETERMINISM.md), so servers can check them with the same verifier.
