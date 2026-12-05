#include "khy/UserData.h"

#include <SDL3/SDL.h>

namespace khy {

std::string userDataFolder(const std::string& name) {
    char* pref = SDL_GetPrefPath("KreativeKompas", name.c_str());
    if (!pref) return {};
    std::string out = pref;
    SDL_free(pref);
    // The same separator on every platform (SDL gives backslashes on Windows; the header promises a trailing '/'), so
    // folder + "saves/x.json" is one kind of path (UserData test on MSYS2, n76). Windows reads '/' as well.
    for (char& c : out)
        if (c == '\\') c = '/';
    return out;
}

} // namespace khy
