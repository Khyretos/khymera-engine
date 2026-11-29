# tinybvh, vendored

`tiny_bvh.h`, the five headers it includes (`tiny_bvh_base.h`,
`tiny_bvh_x86_float.h`, `tiny_bvh_x86_double.h`, `tiny_bvh_arm_float.h`,
`tiny_bvh_arm_double.h`) and `LICENSE` are copied unchanged from
<https://github.com/jbikker/tinybvh> at commit
58439efd892f6738f7ffc4e7fcf3cd50ecb9a3b2 (version 1.9.2, 2026-11-20), MIT
licence. The examples, benchmarks, OpenCL kernels and build files are left
out.

The engine uses it to build bounding volume hierarchies on the CPU for
software ray tracing (ENG-F86, `engine/src/SoftwareBvh.cpp`, the only file
that compiles its implementation): the 8-wide compressed CWBVH layout for
meshes that don't move, and its binary BVH for skinned ones, which the GPU
refits. It is compiled scalar (`TINYBVH_NO_SIMD`), single-threaded
(`NO_THREADED_BUILDS`) and float only (`NO_DOUBLE_PRECISION_SUPPORT`), so
the same build runs on every CPU we ship to.

The traversal in `shaders/sw_rays.glsl` is our GLSL port of tinybvh's
`kernels/traverse_cwbvh.cl` (`isoccluded_cwbvh`, itself based on AlanWBFT's
CUDA code), with a CPU twin in `SoftwareBvh.cpp` for the unit tests.

Version 1.9.2 turned `CWBVH_COMPRESSED_TRIS` off by default; `SoftwareBvh.cpp` defines it before the include because the
shader and its CPU twin read the compressed triangle layout (without it the SoftwareBvh tests fail with 2400 instead of 3200 triangle
records).

To update: copy the six headers and `LICENSE` from a newer commit, change
the commit above, and run `khy_tests --gtest_filter='SoftwareBvh*'` and the
game with `KHY_RAY_QUERY=0 KHY_RAY_SELFTEST=1`. If the CWBVH node or
triangle layout changed, the shader and its CPU twin change with it.
