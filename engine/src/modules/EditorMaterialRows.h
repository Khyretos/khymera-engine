#pragma once

// The Inspector's rows for a material's picture, shared by a physics body (EditorInspector.cpp) and a breakable
// (EditorWatchUi.cpp "Soft and breakable").

#include "kke/EditorProps.h"

#include <string>
#include <vector>

namespace kke {

class ScriptModule;

// Texture, Texture size and Texture tint of material `made` (MaterialLibrary), in `section`: set through
// ScriptModule::setMaterialLook, so kept in material_looks.json.
void materialLookProps(const std::string& made, ScriptModule& scripts, std::vector<editor::Prop>& out, const std::string& section = "Made of");
// The "Made of" rows of material `made`: its weight, strengths, how it breaks, dents and folds, edited live in
// MaterialLibrary::shared(). `kept` says where a change goes (empty: the Inspector's "live only" word).
void madeOfProps(const std::string& made, std::vector<editor::Prop>& out, const char* kept = nullptr);

} // namespace kke
