# khy/Ktx2.h

KTX 2.0 (Khronos' GPU texture container), the subset the engine cooks and reads (ENG-F60): one 2D image with its mips, no layers, faces or supercompression. khy_texcook writes BC7 ones next to the PNGs and khy::Texture prefers them (docs/ASSETS.md "Compressed textures").

- `struct Image`: A KTX 2 image: its format, size and levels.
- `bool isKtx2(const uint8_t* bytes, size_t size)`: True when the bytes start like a KTX 2 file.
- `[[nodiscard]] bool read(const uint8_t* bytes, size_t size, Image& out, std::string* error = nullptr)`: False (with `error`) when the bytes aren't a KTX2 file this subset reads, or a level is cut short.
- `std::vector<uint8_t> write(const Image& image)`: A complete file: header, level index, data format descriptor, then the levels smallest first, as the format wants.
- `size_t levelSize(uint32_t pixelFormat, uint32_t width, uint32_t height)`: Bytes in one level of `format`: 16 per block for BC7 (4x4) and ASTC (4x4 or 6x6), 4 per texel for RGBA8; 0 for a format this subset doesn't know.
- `bool isSrgb(uint32_t pixelFormat)`: one of the sRGB formats this subset knows
- `bool isAstc(uint32_t pixelFormat)`: ASTC 4x4 or 6x6
- `uint32_t astcBlock(uint32_t pixelFormat)`: ASTC's block width (= height here), 0 for other formats.
