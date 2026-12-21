// Prints the tape-measure numbers of every body type (khy/BodyMeasure.h)
// for both genders, before and after the proportion fit, so the body types
// are tuned on numbers and not by eye (docs/CHARACTER_CREATOR_PLAN.md).
//
//   khy_measure_body [pack.kkhpack] [--csv]
//
// The pack defaults to assets/humans/vitruvian.kkhpack (the creator's body),
// then makehuman.kkhpack, looked for from the current folder and two up.
#include "khy/BodyMeasure.h"
#include "khy/Human.h"
#include "khy/HumanBodyTypes.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

std::string findPack(const char* given) {
    namespace fs = std::filesystem;
    if (given) return given;
    for (const char* rel : { "assets/humans/vitruvian.kkhpack", "assets/humans/makehuman.kkhpack" })
        for (const char* up : { "", "../", "../../", "../../../" }) {
            const fs::path p = fs::path(up) / rel;
            if (fs::exists(p)) return p.string();
        }
    return {};
}

void row(bool csv, const char* gender, const char* type, const char* stage, const khy::BodyMeasure& m, int n) {
    if (csv) {
        std::printf("%s,%s,%s,%.3f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.2f,%d\n", gender, type, stage, double(m.height),
                    double(m.bustCirc * 100.0f), double(m.waistCirc * 100.0f), double(m.hipCirc * 100.0f), double(m.shoulderWidth * 100.0f),
                    double(m.hipWidth * 100.0f), double(m.waistToHip), double(m.waistToBust), double(m.hipToShoulder), double(m.legToHeight), double(m.headsTall), n);
    } else {
        std::printf("%-6s %-9s %-6s %s\n", gender, type, stage, khy::describe(m).c_str());
    }
}

} // namespace

int main(int argc, char** argv) {
    const char* given = nullptr;
    bool csv = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--csv") == 0) csv = true;
        else given = argv[i];
    }
    const std::string path = findPack(given);
    if (path.empty()) {
        std::cerr << "no human pack found: pass the path of a .kkhpack\n";
        return 2;
    }
    try {
        const khy::HumanPack pack = khy::HumanPack::load(path);
        const khy::BodyMeasurer measurer(pack);
        if (csv)
            std::puts("gender,type,stage,height_m,bust_cm,waist_cm,hip_cm,shoulder_cm,hipwidth_cm,waist_hip,waist_bust,hip_shoulder,leg_height,heads,measurements");
        else
            std::printf("pack %s\n", path.c_str());
        for (const bool male : { false, true })
            for (const khy::BodyType& type : khy::bodyTypes()) {
                khy::Human h(pack);
                h.set("macrodetails/Gender", male ? 1.0f : 0.0f);
                // Before: the type's sliders alone. After: held to its targets.
                for (const khy::HumanModifier& m : pack.modifiers())
                    if (khy::isBuildSlider(m)) h.set(m.name, m.macro == "BodyProportions" ? khy::kBodyProportions : m.defaultValue);
                for (const auto* list : { &type.values, male ? &type.male : &type.female })
                    for (const auto& [slider, value] : *list) h.set(slider, value);
                const char* g = male ? "male" : "female";
                row(csv, g, type.name, "sliders", measurer.measure(h), 1);
                if (const auto t = khy::bodyTargets(type.name); t && !male) {
                    const khy::BodyFit fit = khy::fitProportions(h, *t);
                    row(csv, g, type.name, fit.met ? "fitted" : "LIMIT", fit.after, fit.measurements);
                }
            }
    } catch (const std::exception& e) {
        std::cerr << "khy_measure_body: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
