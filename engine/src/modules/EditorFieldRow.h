#pragma once

// One row of a panel drawn from a field's description (khy/Parts.h FieldDesc): shared by the Things panel (every part
// kind) and the Zones panel (parts::zoneKind, G696), so the name, tip, range, unit and drag step are written once.

#include "khy/Parts.h"

#include <string>

namespace khy {

// Draws `f` with `v` in it (ImGui ids from `id`): its label (else its name) in a column, its value beside it, its tip and
// range on hover. True when `v` changed this frame.
bool drawDescribedField(const parts::FieldDesc& f, parts::Value& v, const std::string& id);
// Only the value of `f` (a check box, a drag with its range, unit and step, text, a colour or a list of words) with its
// tip and range on hover, for a row whose name is already drawn (ui::prop in a ui::beginProps table). True: changed.
bool drawDescribedValue(const parts::FieldDesc& f, parts::Value& v, const std::string& id);

} // namespace khy
