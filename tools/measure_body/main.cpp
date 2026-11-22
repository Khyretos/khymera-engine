// Prints the tape-measure numbers of every body type (kke/BodyMeasure.h)
// for both genders, before and after the proportion fit, so the body types
// are tuned on numbers and not by eye (docs/CHARACTER_CREATOR_PLAN.md).
//
//   kke_measure_body [pack.kkhpack] [--csv]
//
// The pack defaults to assets/humans/vitruvian.kkhpack (the creator's body),
// then makehuman.kkhpack, looked for from the current folder and two up.
#include "kke/BodyMeasure.h"
#include "kke/Human.h"
#include "kke/HumanBodyTypes.h"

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

void row(bool csv, const char* gender, const char* type, const char* stage, const kke::BodyMeasure& m, int n) {
    if (csv) {
        std::printf("%s,%s,%s,%.3f,%.1f,%.1f,%.1f,%.1f,%.1f,%.3f,%.3f,%.3f,%.3f,%.2f,%d\n", gender, type, stage, m.height,
                    m.bustCirc * 100.0f, m.waistCirc * 100.0f, m.hipCirc * 100.0f, m.shoulderWidth * 100.0f,
                    m.hipWidth * 100.0f, m.waistToHip, m.waistToBust, m.hipToShoulder, m.legToHeight, m.headsTall, n);
    } else {
        std::printf("%-6s %-9s %-6s %s\n", gender, type, stage, kke::describe(m).c_str());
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
        const kke::HumanPack pack = kke::HumanPack::load(path);
        const kke::BodyMeasurer measurer(pack);
        if (csv)
            std::puts("gender,type,stage,height_m,bust_cm,waist_cm,hip_cm,shoulder_cm,hipwidth_cm,waist_hip,waist_bust,hip_shoulder,leg_height,heads,measurements");
        else
            std::printf("pack %s\n", path.c_str());
        for (const bool male : { false, true })
            for (const kke::BodyType& type : kke::bodyTypes()) {
                kke::Human h(pack);
                h.set("macrodetails/Gender", male ? 1.0f : 0.0f);
                // Before: the type's sliders alone. After: held to its targets.
                for (const kke::HumanModifier& m : pack.modifiers())
                    if (kke::isBuildSlider(m)) h.set(m.name, m.macro == "BodyProportions" ? kke::kBodyProportions : m.defaultValue);
                for (const auto* list : { &type.values, male ? &type.male : &type.female })
                    for (const auto& [slider, value] : *list) h.set(slider, value);
                const char* g = male ? "male" : "female";
                row(csv, g, type.name, "sliders", measurer.measure(h), 1);
                if (const auto t = kke::bodyTargets(type.name); t && !male) {
                    const kke::BodyFit fit = kke::fitProportions(h, *t);
                    row(csv, g, type.name, fit.met ? "fitted" : "LIMIT", fit.after, fit.measurements);
                }
            }
    } catch (const std::exception& e) {
        std::cerr << "kke_measure_body: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
