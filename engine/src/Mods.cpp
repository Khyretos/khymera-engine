#include "kke/Mods.h"

#include "kke/Log.h"

#include <algorithm>
#include <system_error>

namespace kke {

void Mods::scan(const std::filesystem::path& gameFolder) {
    folder = gameFolder;
    problems.clear();
    std::vector<packs::SearchRoot> roots;
    std::error_code ec;
    for (const char* sub : { "mods", "dlc" })
        if (std::filesystem::is_directory(folder / sub, ec)) roots.push_back({ folder / sub, sub });
    found = packs::discover(roots, &problems);
    std::string error;
    list = {};
    if (!packs::ModList::load(folder / "mods.json", list, &error)) problems.push_back({ "mods.json", error });
    for (const packs::Problem& p : problems) log::get("Mods")->warn("{}: {}", p.pack, p.message);
    resolve();
}

void Mods::resolve() {
    plan = packs::resolve(found, list, options);
    packFiles = packs::Mount();
    for (const packs::PackManifest& m : plan.order) packFiles.addLayer(m.id, m.root);
    if (!found.empty())
        log::get("Mods")->info("{} pack(s) found, {} mounted", found.size(), plan.order.size());
}

bool Mods::save(std::string* error) const { return list.save(folder / "mods.json", error); }

std::string Mods::whyNot(const std::string& id) const {
    for (const packs::Skipped& s : plan.skipped)
        if (s.id == id) return s.reason;
    return {};
}

bool Mods::mounted(const std::string& id) const {
    return std::any_of(plan.order.begin(), plan.order.end(), [&](const packs::PackManifest& m) { return m.id == id; });
}

} // namespace kke
