---
id: animation/porting-a-locomotion-system
title: Porting a locomotion system from another engine (ALS mantle)
area: animation
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [als, mantle, licence, locomotion]
what: ALS-Community's code is MIT but its content is Epic marketplace content.
why: Porting content would break the licence.
how: Split code from content first and port only the code; see the body.
source: thread lesson file als/lesson.md
---

## The lesson as written by its thread

1. Split code from content first. ALS-Community's Source/ is MIT, its Content/
   (.uasset clips, curves) is Epic marketplace content. Port only the code;
   check the README and LICENSE, not just the repo's licence badge.
2. Port the idea, not the plumbing. ALS's mantle is four steps: find the
   ledge, choose a type by height, place the body from a curve each frame,
   end walking. Timelines, RPCs and components are Unreal plumbing.
3. Keep the old path as a mode (TraversalStyle::Classic) so games that tuned
   it don't change, and tests prove it is unchanged.
4. Replace hand-made engine assets with data you can compute: the mantle
   curve was hand-drawn in Unreal; here it is baked from the clip's pelvis
   path, so any pack's climb clip works.
5. Share big data between copies (shared_ptr<const MantleSet>): Locomotion is
   copied for replays and rollback, so per-copy vectors would cost every frame.
6. Test the math without physics (MantleMotion starts at the body, ends on the
   target, never sinks) and then with physics (low, high, falling catch,
   moving platform).

### Lesson 1b: using clips from a different source (Mixamo) on your character

1. Retarget, don't append: `khy::retargetAnimations(src, target, khy::matchBones(src, target))`
   maps "mixamorig:Hips" etc. onto your bones by canonical name.
2. Mixamo names every clip "mixamo.com": rename by file stem, and match file
   names by letters and digits only so "Idle (1).fbx" == "Idle_1.fbx".
3. Line the clip up with the game, not the other way round: measure where the
   hands are (`AnimationSet::boneTrack`) at the moment that matters and move
   the pelvis by the difference (`offsetBone`). Grabs line up at the end, idles at the start.
4. Clips the capsule carries (drops, hops) need `removeTravel`, or the body moves twice.
5. A missing side is `khy::mirrorAnimation(model, clip)` renamed.
Test: tests/test_animator.cpp `OffsetBoneMovesEveryFrame`, `RemoveTravelWorksWithAnAnimatedRoot`.

### Lesson (phase 1c): make a climb clip sit on the world

Problem: the arms go through the top and the feet stand on air.
Test it from the side and log numbers per frame (body origin, wrists,
ankles), then compare them with the wall's face and top.

1. **Read the clip's contacts.** A hand is on the edge while it stays at
   the edge height and does not move forward. A foot is on the floor or
   on the top. The body's height is the floor under the feet. Take only
   that rise out of the pelvis.
2. **Check the IK layers.** A slow fade (here, feet-on-ground at 10/s)
   can pull the body down by 0.3 m for the first 0.2 s of a move. Switch
   a layer off at once when the clip owns the limbs.
3. **Use a safety net at run time.** Cast a ray down from each wrist and
   ankle. If the limb is a little below the surface, lift it onto it. If
   it is deep inside, push it out to the face.
4. **Verify the fix.** Check every move from the side and confirm the
   numbers: wrist at top + 0 to 0.1 m and behind the face, ankle at top +
   ankle height and behind the face.

From the thread lesson file als/lesson.md.
