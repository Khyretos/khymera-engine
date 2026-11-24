# Manual replay status (rule R5)

Tags: **[proven]** only when the literal replay passes (proof screenshot or log linked); **[theory]** not yet reproduced;
**[refactor]** something the page depends on changed since it was proven. Failures go to `U-FAIL.md`.
Do not edit the manual pages from here: proposed tag edits go to the owning thread.

Nothing below has been replayed yet; every page is [theory] until a replay passes.

| Page | Tag | Proof | Failures |
|---|---|---|---|
| docs/manual/lesson-0-open-the-editor.md | [theory] | none | U-FAIL: pictures folder `lessons-media/` missing |
| docs/manual/lesson-1-first-game.md | [theory] | none | same; "new game must be built once" claim untested |
| docs/manual/lesson-2-kenney-game.md | [theory] | none | pictures folder missing |
| docs/manual/lesson-3-send-to-a-friend.md | [theory] | none | pictures folder missing |
| docs/manual/projects.md (Opening a project, Make a new project) | [theory] | none | |
| docs/manual/editor.md | [theory] | none | |
| docs/manual/animation.md | [theory] | none | |

First crawl run (21:16, build-uitest): partial coverage only, see `showcase/editor/uitest/CRAWL.md`; it exercised menus and the
New game button but it is not a replay of any page, so it proves no tag.
