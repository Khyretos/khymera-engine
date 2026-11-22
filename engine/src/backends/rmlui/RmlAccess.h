#pragma once

// Inside the RmlUi backend only: the screen reader's tree (kke/UiAccess.h) built from RmlUi's documents.

#include "kke/UiAccess.h"

namespace Rml {
class Context;
class Element;
} // namespace Rml

namespace kke::ui {

// The tree of the context's visible documents, under a window named `title`.
AccessTree accessTree(Rml::Context& context, const std::string& title);

// The element behind a node id, if it is still in the context (looked up,
// never dereferenced from the id).
Rml::Element* elementFor(Rml::Context& context, uint64_t id);

} // namespace kke::ui
