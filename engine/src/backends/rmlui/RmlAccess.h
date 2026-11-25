#pragma once

// Inside the RmlUi backend only: the screen reader's tree (kke/UiAccess.h) built from RmlUi's documents.

#include "kke/UiAccess.h"

#include <cstdint>
#include <unordered_map>

namespace Rml {
class Context;
class Element;
class ElementDocument;
} // namespace Rml

namespace kke::ui {

// The tree of the context's visible documents, under a window named `title`.
AccessTree accessTree(Rml::Context& context, const std::string& title);

// The element behind a node id, if it is still in the context (looked up,
// never dereferenced from the id).
Rml::Element* elementFor(Rml::Context& context, uint64_t id);

// KKE_ALLOC_STATS only: what the game changed in each document since the last Update (a change dirties that whole
// document's layout, so the slow-frame log names the document and what changed in it).
struct MutationTally {
    uint32_t markup = 0, text = 0, property = 0, cls = 0, attr = 0, add = 0, remove = 0;
};
extern bool g_countMutations;
std::unordered_map<const Rml::ElementDocument*, MutationTally>& mutationTally();

} // namespace kke::ui
