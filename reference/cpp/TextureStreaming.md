# khy/TextureStreaming.h

Texture streaming (ENG-F61), after Wicked Engine's (MIT, wiResourceManager.cpp UpdateStreamingResources and shaders/globals.hlsli write_mipmap_feedback, Copyright (c) Turanszki Janos): a model's textures start with only their small mips on the GPU. Its shader (model.frag) writes which resolution it wanted into a buffer, a bit per power of two, for each material. The CPU reads that a frame later and loads finer mips, or drops them once nothing has wanted them for a while (sooner when video memory runs short). Loading the file happens on a background thread; only the upload is on the frame.

- `uint32_t requestedResolution(uint32_t mask)`: The largest power of two in a feedback mask (resolutions ORed together), 0 for none.
- `uint32_t feedbackBit(const glm::vec2& dx, const glm::vec2& dy)`: The bit model.frag writes for a pixel whose UV moves by dx and dy to the next pixel: the resolution that maps one texel onto it (2 .. 32768).
- `size_t residentBytes(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels, uint32_t top)`: Bytes of the levels from `top` down of a texture of this format (its KTX2 file's pixel format) and size. (see above)
- `uint32_t tailTop(uint32_t pixelFormat, uint32_t width, uint32_t height, uint32_t levels)`: The smallest top level kept: the first whose levels down fit kTailBytes.
- `struct Decision`: One decision for one texture. `requested`: requestedResolution of what the screen wanted since the last one (0: not seen). Streaming in jumps to the level whose smaller side is the requested size; streaming out waits until nothing has wanted the current size for `unloadAfter` decisions (4 when memory runs short), then drops to the requested size or the tail.
- `Decision decide(uint32_t width, uint32_t height, uint32_t levels, uint32_t top, uint32_t tail, uint32_t requested, bool shortage, uint32_t unloadDelay, uint32_t unloadAfter = 255)`: Decides which mip levels a texture should have, from how big it is on screen.
- `class TextureStreamer`: Loads and drops the mip levels of textures as the camera needs them.
- `bool enabled() const`: Off (the player's setting, KHY_TEXTURE_STREAMING=0, or a GPU whose fragment shaders can't write buffers): open() streams nothing. Turning it off loads what is streamed whole.
- `bool supported() const`: The GPU can write feedback and KHY_TEXTURE_STREAMING isn't 0 (the player may still turn it off).
- `void setEnabled(bool on)`: (see enabled)
- `void setDetail(float detail)`: 0.25 .. 1: the resolution the screen asks for, scaled (the player's "Texture detail": 0.5 keeps every texture at half the size it would have).
- `float detail() const`: (see setDetail)
- `void setMemoryBudget(size_t bytes)`: Bytes the streamed textures may hold (the player's textureMemory); 0: as much as the GPU's video-memory budget allows (it counts as short past 80%).
- `Id open(const std::string& path, bool srgb)`: A streamed texture for `path` (colour when `srgb`), with only its small levels loaded; 0 when it doesn't stream (off, no KTX2 copy, already small).
- `const Texture* texture(Id id) const`: its texture now (it changes as levels come and go; see onReplaced)
- `uint32_t feedbackSlot(std::span<const Id> ids)`: A feedback slot for a material that samples these textures with one UV set; its number goes in model.frag's keep.w. 0 when none of them stream.
- `void pin(Id id)`: Keep these at full size whatever the screen says (an impostor bake, a thumbnail), until unpin; loads them now.
- `void unpin(Id id)`: one pin less: the screen decides again once none is left
- `std::vector<std::function<void(Id)>> onReplaced`: Called with each texture after it changes (its Texture is new): rebuild what binds it.
- `void frame(rhi::CommandList& list)`: Once a frame before the 3D pass (Application's frame compute): reads the feedback of the frame that last used this slot, decides, starts loads and swaps in finished ones.
- `rhi::BufferRef feedback() const`: The buffer model.frag writes (set 0, binding 20); a null ref when off.
- `struct Stats`: Counts of textures, loads and memory.
- `Stats stats() const`: The counts.
