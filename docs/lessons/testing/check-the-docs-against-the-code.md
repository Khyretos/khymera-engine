---
id: testing/check-the-docs-against-the-code
title: Check the docs against the code, mechanically
area: testing
kind: method
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [docs, api, lua, ci]
what: API docs for hundreds of functions can read well and be wrong.
why: By-eye review does not scale.
how: A script compares docs and bindings (lua_index.py --strict); see the body.
source: thread lesson file quality/lesson.md
---

## The lesson as written by its thread

**Situation.** You write API docs for hundreds of functions, partly from the source comments. A comment says what a function does but not always what it gives back, so a doc can be wrong and still read well. Reviewing each one by eye doesn't scale, and an editor with autocomplete will repeat the mistake everywhere.

**Approach.** Find a fact the code states plainly and compare it with the docs by script. For Lua bindings written in C++, the count of values a function gives back is in its `return N;` lines. A binding that returns through a helper (`return fail(...)`) can't be read this way, so skip it rather than guess.

```python
### Inside the scanner, per binding body:
returns = sorted({int(x) for x in re.findall(r"\breturn\s+(\d+)\s*;", body)})
returns_other = bool(re.search(r"\breturn\s+(?!\d+\s*;)(?!luaL_error\b)[A-Za-z_]", body))

### In the docs check:
if returns and not returns_other and max(returns) != len(doc["returns"]):
    problems.append(f"{name}: the code gives back up to {max(returns)}, the docs list {len(doc['returns'])}")
```

**Result (tested 2026-11-07, khymera-engine).**
- 401 of 551 bindings could be compared this way.
- The check found 3 wrong docs, all in one table (`twod.camera`, `twod.atlas`, `twod.gravity`), all written from comments that didn't mention the return values.
- A second check of the same kind runs every doc example through the Lua checker. It caught 2 more: an example that called `play.say` with 2 arguments, and one that used `os.date`, which the sandbox doesn't have.
- Both checks now run in CI, so the docs can't drift away from the code again.

**Rule of thumb.** When docs and code can disagree, find the one fact the code states plainly and check it by script on every change. Skip the cases the script can't read, and say how many it skipped.

From the thread lesson file quality/lesson.md.
