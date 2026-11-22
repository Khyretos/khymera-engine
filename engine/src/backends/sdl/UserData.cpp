#include "kke/UserData.h"

#include <SDL3/SDL.h>

namespace kke {

std::string userDataFolder(const std::string& name) {
    char* pref = SDL_GetPrefPath("KreativeKompas", name.c_str());
    if (!pref) return {};
    std::string out = pref;
    SDL_free(pref);
    return out;
}

} // namespace kke
