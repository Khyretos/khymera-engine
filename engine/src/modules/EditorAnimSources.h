#pragma once
// The animation players the editor's Animation panel and clip viewer can
// show (EditorAnimUi.cpp, EditorClipUi.cpp): the ones games named
// (kke/LiveWatch.h), then the models scripts animate, by instance.
#include <cstdint>
#include <string>
#include <vector>

namespace kke {
class AnimPlayer;
class AnimationSet;
class Application;
struct ModelData;

struct AnimSource {
    std::string key;   // "w:Player" (a game's, by name) or "m:12" (a model a script placed)
    std::string label;
    AnimPlayer* player = nullptr;
    uint64_t instance = 0;
    AnimationSet* clips = nullptr; // its set, when known (the clip viewer needs it)
    const ModelData* rig = nullptr; // the skeleton and clips that set was made from
};

// Worked out once per UI frame; the list is good until the next frame.
const std::vector<AnimSource>& animSources(Application* app);

} // namespace kke
