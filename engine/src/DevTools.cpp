#include "khy/DevTools.h"

#include <cstdlib>

namespace khy::dev {

const char* env(const char* name) {
    if constexpr (kEnabled) {
        return name ? std::getenv(name) : nullptr;
    } else {
        (void)name;
        return nullptr;
    }
}

bool flag(const char* name) {
    const char* v = env(name);
    return v && *v && !(v[0] == '0' && v[1] == 0);
}

bool proofRun() {
    static constexpr const char* kProofEnv[] = { "KHY_SCENARIO", "KHY_INPUT_PLAYBACK", "KHY_SHOTS", "KHY_QUIT_AT_FRAME", "KHY_SKIP_INTRO",
                                                 "KHY_OPTION_PROOF" };
    for (const char* name : kProofEnv)
        if (flag(name)) return true;
    return false;
}

} // namespace khy::dev
