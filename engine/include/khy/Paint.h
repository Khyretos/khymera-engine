#pragma once
// Paint (G448): a model copy's own three colours and a decal, for vehicles and anything else a player or a game
// customises (a company's trucks in its colours, a team's cars). No new pass and no new shader: a model's paintable
// parts are materials with slot names, and painting sets those materials' colours for that copy
// (ModelModule::setMaterialColor, one push-constant colour per draw) and the decal material's picture
// (ModelModule::setMaterialTexture). Slot names, case does not matter, and a ".<anything>" after one keeps several
// parts in one slot ("Paint.doors"):
//
//   Paint (or Paint1)  the main colour       Paint2  the secondary colour
//   Paint3             the tertiary colour   Decal   the decal: its picture in place of the material's (a logo, a number)
//
// A model gets them from its file (a stand-in made with those material names) or from the game's model_cuts.json,
// which cuts an atlas's paint swatch into a material of its own as the model loads (khy/ModelFaceCut.h: name it
// "Paint", "plain": true for a flat colour). Lua: models.paint(instance, {main, secondary, tertiary, decal}),
// vehicle.paint(id, ...); the editor's Inspector > Surfaces > Paint sets the same and Save keeps it.
// Learned from (ideas only): Forza's and GTA's livery primary/secondary/pearl colour slots, Unity's
// MaterialPropertyBlock (one renderer's own colour without a new material).
#include <nlohmann/json_fwd.hpp>

#include <glm/glm.hpp>

#include <optional>
#include <string>
#include <string_view>

namespace khy {

// One copy's paint. A colour that is not set draws the material's own; an empty decal the material's own picture.
struct Paint {
    std::optional<glm::vec3> main, secondary, tertiary; // sRGB 0..1
    std::string decal;                                  // a picture file (resolved path); "" its own
    bool operator==(const Paint&) const = default;
    // nothing set: the model draws as its materials are
    bool empty() const { return !main && !secondary && !tertiary && decal.empty(); }
};

// The paint slots: None (a material that takes no paint), Main, Secondary, Tertiary (colours), Decal (a picture).
enum class PaintSlot { None, Main, Secondary, Tertiary, Decal };
// The paint slot a material's name puts it in ("Paint2.doors" -> Secondary; "Body" -> None).
PaintSlot paintSlotOf(std::string_view materialName);
// The colour a paint gives a slot (nullopt: none, or the Decal slot).
std::optional<glm::vec3> paintColour(const Paint& paint, PaintSlot slot);

// Paint as JSON: {"main": [r, g, b], "secondary": ..., "tertiary": ..., "decal": "file"}; unset parts left out.
nlohmann::json paintToJson(const Paint& paint);
// False with `error` when the JSON is not that shape (a colour not 3 numbers 0..1, a decal not text).
bool paintFromJson(const nlohmann::json& j, Paint& out, std::string* error = nullptr);

} // namespace khy
