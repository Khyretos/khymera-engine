# Plan: serve the lessons to smaller models (MCP server)

Status: a plan, not built yet (task 155 asked for it written down). The
database it serves exists: [docs/lessons](index.md), `index.json`, and
`tools/lessons/lessons.py`.

## Why

Kees wants a smaller or cheaper model to know, before it edits anything,
how he wants games to feel and look, and which settings were already
fought over. Reading 160 files costs a small model its whole context. An
MCP (Model Context Protocol) server lets the model ask one narrow question
("how should hands grab things", "lessons for task 133i") and get back a
few short cards.

## What the server offers

One small server, `tools/lessons/mcp_server.py`, Python standard library
only, speaking MCP over stdio (JSON-RPC 2.0, one message per line), so any
MCP client can start it with `python3 tools/lessons/mcp_server.py`.

| Tool | Input | Returns |
|---|---|---|
| `find_lessons` | `query` (words), optional `area`, `kind`, `task`, `limit` (default 5) | cards: id, title, kind, status, tasks, what, why, how, purpose, settings, proof (no body) |
| `get_lesson` | `id` | one lesson with its body |
| `lessons_for_task` | `task` (`122b`) | every lesson of that task, as cards |
| `rules` | optional `area` | every `direction` lesson (Kees's standing rules), as cards: the "read this first" list |
| `list_areas` | none | the areas, what each holds, and how many lessons |

Resources: `lessons://index` (index.json) and `lessons://<id>` (one file),
for clients that read resources instead of calling tools.

All of it is a thin wrapper over functions that already exist and are
tested: `load_all`, `search`, `card`/`public` in `tools/lessons/lessons.py`.
`find --json` and `show --json` print exactly what the tools will return,
so the output can be checked today without a server.

## How a model should use it

1. At the start of a task, call `rules` (or `rules` with the task's area).
2. Before changing a look, a motion, a sound or a cost, call `find_lessons`
   with the thing's name.
3. When the task is done, write the new lesson
   (`lessons.py new`, then `index` and `check`).

The server is read-only: lessons are added through files and git, so every
change is reviewed like code.

## Building it (a later list item)

- `mcp_server.py`: `initialize`, `tools/list`, `tools/call`,
  `resources/list`, `resources/read`; errors as JSON-RPC errors.
- Tests in `tools/lessons/test_lessons.py`: start the server as a
  subprocess, send `initialize` and one `tools/call` per tool, compare with
  `lessons.py find --json`.
- A line in AGENTS.md and docs/AI_ASSISTANTS.md on how to add the server to
  a client.
- Size rule: a `find_lessons` answer stays under about 2,000 tokens for
  limit 5 (cards leave the body out; `what` is capped at 400 characters by
  `lessons.py check`).

## Later, if needed

- An SQLite file for clients that want SQL: `lessons.py sqlite lessons.db`
  already writes one with a full-text table (`lessons_fts`).
- Embedding search only if word search proves too weak on real questions;
  word search first, because it needs no model and no download.
