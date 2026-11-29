// docs/SETTINGS_REFERENCE.md, written from the settings catalog itself (G149, Kees 2026-11-28: every setting, how to
// turn it on in code, its parameters, the GPU and CPU it needs, like the Unity, Godot and Unreal pages). Generated, so
// it can't drift: tests/test_settings_catalog.cpp fails when the page and the catalog differ
// (KHY_UPDATE_DOCS=1 writes it anew).
//
// Credit (idea only, nothing copied): Godot writes its class reference from the engine itself (--doctool,
// https://docs.godotengine.org/en/stable/contributing/documentation/updating_the_class_reference.html); one entry per
// setting with its default and range follows Godot's ProjectSettings page and Unity's Quality settings manual
// (https://docs.unity3d.com/Manual/class-QualitySettings.html).
#include "khy/SettingsCatalog.h"

#include <cstdio>
#include <string>

namespace khy {

namespace {

std::string quoted(const std::string& v, SettingInfo::Kind kind) {
    if (kind == SettingInfo::Kind::Toggle) return v;
    if (kind == SettingInfo::Kind::Slider) return v;
    return "\"" + v + "\"";
}

std::string number(float v) {
    char buf[32];
    std::snprintf(buf, sizeof buf, "%g", double(v));
    return buf;
}

// A table cell: no pipes or newlines.
std::string cell(std::string s) {
    for (char& c : s)
        if (c == '|' || c == '\n') c = ' ';
    return s;
}

} // namespace

std::string settingsReferenceMarkdown() {
    const EngineSettings defaults{};
    std::string md;
    md += "# Settings reference\n\n";
    md += "Every player setting of the engine: what it does, its key, its range or choices, its default, what it needs\n"
          "from the computer, and how a game reads or changes it. **Generated from the settings catalog**\n"
          "(`engine/src/SettingsCatalog.cpp`, by `engine/src/SettingsReference.cpp`): do not edit by hand. After changing\n"
          "the catalog, run `KHY_UPDATE_DOCS=1 khy_tests --gtest_filter=SettingsCatalog.TheReferencePageIsCurrent`.\n\n"
          "The Settings menu, Lua's `settings.*` and this page all come from that one list. The menu itself, the game's own\n"
          "settings and the load screen are in [GAME_SHELL.md](GAME_SHELL.md).\n\n";
    md += "## Using a setting from a game\n\n"
          "Lua (any script, live; the menu shows the change):\n\n"
          "```lua\n"
          "settings.set(\"graphics.bloom\", false)          -- by key; numbers are clamped into range\n"
          "local q = settings.get(\"graphics.quality\")     -- \"high\"\n"
          "settings.set(\"graphics.quality\", \"medium\")     -- a preset sets the costly ones together\n"
          "hook.Add(\"Settings\", \"mine\", function(key) print(key, settings.get(key)) end) -- every change\n"
          "settings.open(\"Graphics\")                       -- the menu, on that tab\n"
          "```\n\n"
          "C++ (a module, through the catalog, so ranges and checks hold):\n\n"
          "```cpp\n"
          "#include \"khy/SettingsCatalog.h\"\n"
          "#include \"khy/modules/SettingsModule.h\"\n"
          "auto* settings = app.getModule<khy::SettingsModule>();\n"
          "std::string why;\n"
          "if (khy::setSettingValue(*khy::findSetting(\"graphics.bloom\"), settings->settings(), \"false\", &why)) {\n"
          "    settings->apply(); // live\n"
          "    settings->save();  // kept in settings.json (what the menu's Apply does)\n"
          "}\n"
          "```\n\n"
          "A game's own setting (its own row on any tab, saved with the player's others) is `settings.add{...}` in Lua or\n"
          "`GameShellModule::addGameSetting` in C++ ([GAME_SHELL.md](GAME_SHELL.md), \"The game's own settings\").\n\n";
    md += "## Adding a setting to the engine\n\n"
          "1. A field in `EngineSettings` (`engine/include/khy/EngineSettings.h`), with its default, `sanitize` and the two JSON\n"
          "   lines (read and write).\n"
          "2. What applies it: `SettingsModule::apply` (`engine/src/modules/SettingsModule.cpp`), live where it can be;\n"
          "   otherwise mark the entry `restart`.\n"
          "3. One entry in `engine/src/SettingsCatalog.cpp` on its tab and heading: `b.toggle`, `b.slider` or `b.choice`, with\n"
          "   its words and a one-sentence hint (what it does and what it costs). Mark `vulkanOnly` if the OpenGL tier lacks it,\n"
          "   `needs` (or `optionNeeds` per choice) for ray tracing, variable-rate shading or processor threads: the menu\n"
          "   greys out what this machine can't run and says why.\n"
          "4. The words in Dutch and Spanish (`assets/locales/nl.json`, `es.json`), and this page again (the command above).\n"
          "   `tests/test_settings_catalog.cpp` checks all of it.\n"
          "5. If it costs frame time, put it in the quality presets (`applyQualityPreset`).\n\n";
    md += "## What \"needs\" means\n\n"
          "| Need | What the machine must have | The menu without it |\n|---|---|---|\n"
          "| Vulkan only | the Vulkan renderer (not the OpenGL tier) | the row greyed out: \"Vulkan only\" |\n"
          "| " + settingNeedText(SettingNeed{ SettingNeed::RayQuery, 0 }) + " | a GPU with VK_KHR_ray_query and its acceleration structures | that row or choice greyed out with the reason |\n"
          "| " + settingNeedText(SettingNeed{ SettingNeed::SoftwareRays, 0 }) + " | Vulkan 1.2 buffer device addresses (almost every desktop driver) | the same |\n"
          "| " + settingNeedText(SettingNeed{ SettingNeed::ShadingRate, 0 }) + " | VK_KHR_fragment_shading_rate with a shading-rate image | the same |\n"
          "| processor threads | at least that many hardware threads | that choice greyed out |\n\n";
    for (int t = 0; t < kSettingsTabCount; ++t) {
        const SettingsTab tab = static_cast<SettingsTab>(t);
        if (tab == SettingsTab::Game) continue;
        md += std::string("## ") + settingsTabName(tab) + "\n\n";
        std::string group;
        for (const SettingInfo& i : settingsCatalog()) {
            if (i.tab != tab) continue;
            if (i.group != group) {
                group = i.group;
                if (!group.empty()) md += "### " + group + "\n\n";
            }
            md += "#### " + i.label + "\n\n";
            md += i.hint + "\n\n";
            md += "| | |\n|---|---|\n";
            md += "| Key | `" + i.key + "` |\n";
            std::string kind;
            switch (i.kind) {
            case SettingInfo::Kind::Toggle: kind = "on / off (`true`, `false`)"; break;
            case SettingInfo::Kind::Slider:
                kind = std::string(i.whole ? "whole number" : "number") + " from " + number(i.min) + " to " + number(i.max) +
                       (i.step > 0.0f ? ", in steps of " + number(i.step) : std::string());
                break;
            case SettingInfo::Kind::Choice: kind = i.dynamic ? "one of this machine's (filled in by the menu)" : "one of the choices below"; break;
            }
            md += "| Kind | " + cell(kind) + " |\n";
            if (!i.dynamic) md += "| Default | `" + cell(quoted(settingValue(i, defaults), i.kind)) + "` |\n";
            std::string needs = i.vulkanOnly ? "Vulkan only" : "";
            if (const std::string n = settingNeedText(i.needs); !n.empty()) needs += (needs.empty() ? "" : "; ") + n;
            md += "| Needs | " + (needs.empty() ? std::string("any computer the engine runs on") : cell(needs)) + " |\n";
            if (i.restart) md += "| Takes effect | the next time the game starts |\n";
            if (i.display) md += "| Display | asks the player to keep it (15 s), else puts the old one back |\n";
            md += "| Lua | `settings.set(\"" + i.key + "\", " + cell(quoted(i.dynamic ? std::string("...") : settingValue(i, defaults), i.kind)) + ")` |\n\n";
            if (i.kind == SettingInfo::Kind::Choice && !i.dynamic && !i.options.empty()) {
                md += "| Value | Shown as | Needs |\n|---|---|---|\n";
                for (size_t k = 0; k < i.options.size(); ++k) {
                    const std::string v = k < i.values.size() ? i.values[k] : std::to_string(k);
                    const std::string n = k < i.optionNeeds.size() ? settingNeedText(i.optionNeeds[k]) : std::string();
                    md += "| `" + cell(v) + "` | " + cell(i.options[k]) + " | " + (n.empty() ? std::string("-") : cell(n)) + " |\n";
                }
                md += "\n";
            }
        }
    }
    md += "## Quality presets\n\n"
          "`graphics.quality` (`low`, `medium`, `high`, `ultra`) sets the costly settings together: shadows, anti-aliasing,\n"
          "light, detail, textures, clouds and render scale (`applyQualityPreset`). High is the engine's default, the best\n"
          "look that holds 60 fps. Taste settings (depth of field, motion blur, brightness, the weather amounts) stay as the\n"
          "player set them. Any row changed by hand shows the preset as Custom.\n";
    return md;
}

} // namespace khy
