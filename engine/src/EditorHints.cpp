// Guided hints for the editor (khy/EditorHints.h).
#include "khy/EditorHints.h"

#include <algorithm>
#include <cctype>

namespace khy::editor {

std::vector<Hint> modelHints(const ModelFacts& f) {
    std::vector<Hint> out;
    if (!f.canKeep) return out; // nothing could be saved for it: no button would last
    if (f.character && !f.collider)
        out.push_back({ "collider", "This character has no collider: it walks through walls and nothing can hit it.", "Add collider" });
    if ((f.pickup || f.weapon) && !f.grip)
        out.push_back({ "grip", f.weapon ? "This weapon has no grip: a hand would hold it by its middle." : "This pickup has no grip: a hand would hold it by its middle.",
                        "Add grip" });
    if (f.weapon && !f.forward)
        out.push_back({ "forward", "Which way does this weapon point? Set its forward so it is never held back to front.", "Set forward" });
    return out;
}

bool looksLikeWeapon(const std::string& name) {
    std::string n = name;
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    for (const char* w : { "wep_", "weapon", "sword", "pistol", "rifle", "shotgun", "gun_", "_gun", "axe", "spear", "dagger", "katana", "bow_", "mace", "hammer_wep" })
        if (n.find(w) != std::string::npos) return true;
    return false;
}

} // namespace khy::editor
