#pragma once

// Every Tabler icon by its name ("tree", "camera", "star-filled"), for the editor's icon picker (search by name) and
// for icons saved by name (a group's icon in editor_placed.json). The table is engine/src/EditorIconNames.cpp, made by
// tools/editor/gen_icon_names.py.

#include "kke/EditorUi.h"

#include <optional>
#include <span>
#include <string_view>

namespace kke::ui {

// One icon and the name it is found and saved by.
struct NamedIcon {
    const char* name; // Tabler's own name; the filled ones end in "-filled"
    Icon icon;
};

std::span<const NamedIcon> namedIcons(); // sorted by name
std::optional<Icon> iconByName(std::string_view name); // none: no icon of that name
const char* iconName(Icon icon); // "" when it is not a Tabler icon

} // namespace kke::ui
