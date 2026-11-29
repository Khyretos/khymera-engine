#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace khy {

// Sprites drawn in Aseprite or LibreSprite (.aseprite / .ase), read as they
// are saved, with no export step (ENG-F19, docs/TWO_D.md "Aseprite
// sprites"). Written from the published file format
// (https://github.com/aseprite/aseprite/blob/main/docs/ase-file-specs.md),
// every read bounds-checked: a broken or hostile file is refused, never
// read past. What it gives: each frame flattened (the visible layers
// blended normally, with layer and cel opacity; hidden layers, hidden
// groups and reference layers left out), each frame's duration, and the
// animation tags. RGBA, grayscale and indexed sprites; zlib-compressed and
// raw cels; linked cels. Not read: tilemap layers, blend modes other than
// normal (drawn as normal), slices and user data.
struct AsepriteFile {
    int width = 0, height = 0; // pixels per frame
    // One frame: its pixels and how long it shows.
    struct Frame {
        std::vector<uint8_t> rgba; // width * height * 4, the top row first, straight alpha
        int ms = 100;              // how long it shows
    };
    std::vector<Frame> frames;
    // A named range of frames and how it plays.
    struct Tag {
        std::string name;
        int from = 0, to = 0;  // frames, inclusive
        // How a tag plays: forward, reverse or ping-pong.
        enum class Direction : uint8_t { Forward, Reverse, PingPong, PingPongReverse } direction = Direction::Forward;
        int repeat = 0;        // 0: forever
        // The frames it plays in order, one loop (a ping-pong goes there and back without repeating its ends).
        std::vector<int> sequence() const;
    };
    std::vector<Tag> tags;
    std::vector<std::string> layers; // names, bottom first (for messages and tests)
};

// Reads one from its bytes; false with `error` saying what is wrong.
[[nodiscard]] bool readAseprite(std::span<const uint8_t> bytes, AsepriteFile& out, std::string& error);

// The frames side by side in a sheet (`columns` across, as many rows as it
// takes), for an atlas: width * columns by height * rows pixels.
std::vector<uint8_t> asepriteSheet(const AsepriteFile& file, int columns, int& sheetWidth, int& sheetHeight);

} // namespace khy
