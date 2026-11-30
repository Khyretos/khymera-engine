# What the editor imports: support matrix and plan (2026-11-26)

Other engines' columns are from their documentation as I know it [theory: not re-checked online today]. "Ours now" is from the code [proven by reading it].
Rule for every new library: open source, permissive (MIT, BSD, zlib, Apache), royalty-free formats only. Nothing GPL, nothing that needs a patent licence.

| Kind | Unity | Unreal | Godot | Ours now | Plan | Library, licence, size |
|---|---|---|---|---|---|---|
| Pictures | png jpg tga bmp psd tiff gif hdr exr pic | png jpg bmp tga psd exr hdr dds tiff | png jpg webp tga bmp svg hdr exr dds ktx | png jpg tga bmp hdr ktx2 dds | 1: webp, gif, psd, pnm, pic (made into png on import). 2: tiff, exr, svg. 3: avif, jxl | libwebp BSD ~0.5 MB; stb (have it); libtiff BSD-like ~1 MB; tinyexr BSD ~0.2 MB; nanosvg zlib ~0.1 MB; libavif BSD + dav1d ~2 MB |
| Sound | wav mp3 ogg aiff + mod xm it s3m | wav (+ aiff flac ogg in UE5) | wav ogg mp3 | wav ogg mp3 flac | 1: opus (.opus, .ogg with Opus). 2: aiff. 3: mod/xm/it/s3m | libopus (have it) + opusfile BSD ~0.1 MB; aiff via FFmpeg on import; libxmp MIT ~0.3 MB |
| Video | mp4 webm mov avi (platform decoders) | mp4 via platform players (Media Framework); Movie Render Queue for trailers | Ogg Theora only | nothing | 1: play AV1 in WebM. 2: import any video (FFmpeg converts it to AV1 WebM). 3: record trailers/cutscenes to AV1 (VP9 fallback), scriptable from Lua and the khy CLI so AI can drive it | dav1d BSD-2 ~2 MB (in games); FFmpeg LGPL shared libs ~30 MB (editor only, never in games); SVT-AV1 BSD + AOM patent grant ~6 MB; libvpx BSD ~3 MB. No H.264/H.265/AAC (patent pools) |
| Models | fbx obj dae 3ds dxf, blend (via Blender) | fbx obj gltf glb usd abc | gltf glb fbx obj dae, blend (via Blender) | fbx obj gltf glb read; dae 3ds ply copied but NOT read | 1: say so for dae/3ds/ply (copied, not read). 2: blend via an installed Blender (export to glb). 3: usd | ufbx, cgltf (have them); Blender is the user's own install; tinyusdz Apache ~1 MB |
| Materials | .mat | material assets (.uasset) | .tres .material | .mtl with its .obj, glTF materials | 1: .mtl .mat .material .tres copied as materials. 2: .mtl alone makes a prefab material | none |
| Shaders | .shader .shadergraph .hlsl | .usf .ush (engine source) | .gdshader | engine GLSL | 1: glsl vert frag comp hlsl wgsl spv copied as shaders, open as text | none |
| Fonts | ttf otf | ttf otf | ttf otf woff woff2 | ttf otf | 1: woff, woff2 | FreeType (have it); brotli MIT ~0.5 MB for woff2 |
| Text, code, data | everything as a TextAsset | csv json as data tables | everything | lua json | 1: every text file (md txt lua cpp h py json yaml gd cs ...) copied to its project folder, opens in the code editor | none |
| Archives | unitypackage | pak | pck zip | nothing | 1: zip, unpacked file by file (any size, ZIP64). 2: tar, tar.gz | miniz MIT ~0.1 MB |
| Anything else | refused | refused | copied, not imported | refused | 1: copied into assets/other as a file the engine does not read (an .exe, a .blend without Blender) | none |

Order: 1s first (import of every kind, zip, webp and friends, opus), then the video work (dav1d playback, FFmpeg import in the editor, AV1 recording), then the 2s and 3s.
