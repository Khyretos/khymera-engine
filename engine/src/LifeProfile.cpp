#include "khy/LifeProfile.h"

#include <algorithm>
#include <cmath>

namespace khy {

bool LifeProfile::complete() const {
    if (name.empty() || age.empty() || home.empty() || doing.empty() || needs.empty() || mood.empty() || species.empty()) return false;
    for (const LifeNeed& n : needs)
        if (n.name.empty() || !std::isfinite(n.value) || n.value < 0.0f || n.value > 1.0f) return false;
    if (kind == Kind::Person) return !job.empty() && !schedule.empty() && years >= 0;
    return true;
}

std::vector<std::string> lifeProfileLines(const LifeProfile& p) {
    std::vector<std::string> out;
    out.push_back(p.name);
    out.push_back(p.kind == LifeProfile::Kind::Person ? "Age " + p.age : p.species + ", " + p.age);
    out.push_back("Lives: " + p.home);
    if (!p.job.empty()) out.push_back("Job: " + p.job);
    out.push_back("Now: " + p.doing);
    std::string needs = "Needs:";
    for (const LifeNeed& n : p.needs)
        needs += " " + n.name + " " + std::to_string(static_cast<int>(std::lround(std::clamp(n.value, 0.0f, 1.0f) * 100.0f))) + "%";
    out.push_back(needs);
    out.push_back("Mood: " + p.mood);
    if (!p.schedule.empty()) {
        out.push_back(p.kind == LifeProfile::Kind::Person ? "Today:" : "Its day:");
        for (const std::string& s : p.schedule) out.push_back("  " + s);
    }
    return out;
}

} // namespace khy
