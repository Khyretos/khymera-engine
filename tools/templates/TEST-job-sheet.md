# Task NNN: what it is (small job sheet for soucouyant)

Bundle: `taskNNN-name-on-<base>.bundle` (branch, tip, how many commits, sha256).
One job at a time. Nothing gets pushed. Env vars used, checked against the code: KHY_...

## What this is (say this to Kees plainly)

One or two sentences, no jargon.

## Job

```bash
cd /media/development/Software/khymera-engine/worktrees/integration
git fetch /path/to/taskNNN-name-on-<base>.bundle taskNNN-name
git merge --ff-only FETCH_HEAD || git cherry-pick FETCH_HEAD
cmake --build build-release -j8 2>&1 | tee /tmp/tNNN-build.log; grep -c "warning:" /tmp/tNNN-build.log   # expect 0
# the run, with its log kept:
(cd build-release/bin/games && ... ./game 2>&1 | tee /tmp/tNNN-run.log)
```

## Before anything goes to Kees: the log check (task 46c)

A capture made while an asset was missing shows stand-in poses or blocks, and Kees judged those "absolutely horrendous".
Every run log that a video or screenshot came from goes through the check, and a capture that fails it is not sent:

```bash
python3 tools/ci/check_capture_log.py /tmp/tNNN-run.log      # exit 0 = clean; non-zero = fix the assets, record again
```

The capture scripts (`tools/anim_weight/record*.sh`) run it themselves and exit non-zero. The demo also shows a red
"MISSING ASSETS" banner on screen while an asset is missing, so look at the first frame too: a banner means do not send it.
Typical hit: `UAL2.fbx not in build/bin/assets/animations: vault and climb use stand-in poses`.

## What to look for

What the person should see, in plain words (the video's name, the moment to watch).

## Report back

The numbers asked for, and the line from the log check ("clean" or the lines it printed).

## Lesson

One short paragraph on what this taught.
