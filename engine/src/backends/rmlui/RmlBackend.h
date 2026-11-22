#pragma once

// Inside the RmlUi backend only (engine/src/backends/rmlui): glue between the engine's UI types and the library.
// No file outside this folder includes it (tools/ci/check_layer.py).

#include "kke/ui/Element.h"

namespace Rml {
class Context;
class Event;
}

namespace kke {
class UiModule;
}

namespace kke::ui::rml {

// Builds the engine's ElementEvent from RmlUi's and calls fn.
void dispatch(Rml::Event& event, const ElementHandler& fn);
// Registers the engine's own tags (<draw>, Element::onDraw). UiModule calls it once after Rml::Initialise.
void registerElements();
// Frees listeners RmlUi let go of (their element or document went). UiModule calls it once a frame and after shutdown.
void collectListeners();
// The module's RmlUi context (null when the UI isn't running).
Rml::Context* context(const UiModule& ui);

} // namespace kke::ui::rml
