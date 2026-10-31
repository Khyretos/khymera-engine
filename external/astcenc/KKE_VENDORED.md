# Arm ASTC Encoder in kke

From https://github.com/ARM-software/astc-encoder, tag 5.2.0 (commit
2319d9c4d4af53a7fc7c52985e264ce6e8a02a9b, 2025-02-13), Apache-2.0
(LICENSE.txt).

Kept: the codec library (`Source/astcenc*.cpp` and its headers). Left out:
the command-line tool (`astcenccli_*`), its image loaders (wuffs, stb, tinyexr
copies), the tests and the docs. Unchanged. Built as `kke_astcenc` with the
portable SSE2 path on x86-64 (NEON on arm64, plain C++ elsewhere), for
`kke_texcook --astc` and the decode fallback on GPUs without ASTC
(ENG-F60, kke/TextureCompress.h).
