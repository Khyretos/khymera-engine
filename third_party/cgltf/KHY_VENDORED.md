# cgltf, vendored

`cgltf.h` and `LICENSE` are copied from
<https://github.com/jkuhlmann/cgltf> tag `v1.15`
(commit 360db1a95480fe102ae9c69b27c5d101167ff5ba), MIT licence,
with one upstream security fix cherry-picked by hand (see below).

## Local patch

Upstream commit `8211a9f12a729e7c2998bcc68f43c2ed2e5462d9`, "Fix integer
overflow in accessor validation" (later than v1.15; there is no release past
v1.15 that carries it). It adds `cgltf_calc_required_size`, which clamps
`offset + stride * count` to `SIZE_MAX` instead of overflowing, and uses it in
`cgltf_validate` for the dense and sparse accessor size checks, plus
`count == 0` guards. Without it a crafted sparse accessor with a huge `count`
passes validation and then overflows the output buffer in
`cgltf_accessor_unpack_floats` (a model is a file from another person). Only
the `cgltf.h` changes of that commit are taken, not the unrelated later master
changes (the file-release callback signature, meshopt colour filter, etc.).
`engine/src/GltfAsset.cpp` (checkListLengths) refuses what the fix lets
through: a list without bytes of its own may still name any length.
`tests/test_gltf_asset.cpp` (AListLongerThanItsFileIsRefused) keeps the damaged file as a test.

It is one header, so it lives here instead of being fetched: the CI
runners fetch every other dependency through a Forgejo pull mirror, and
one more mirror for a single file was not worth it. `engine/src/GltfAsset.cpp`
is the only file that compiles its implementation (`CGLTF_IMPLEMENTATION`).

To update: copy both files from a newer tag, change the tag and commit
above, and run `khy_tests --gtest_filter='Gltf*'`.
