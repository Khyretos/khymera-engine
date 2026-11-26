#pragma once

// Static checks of the game's pages (.rml) and of the scripts that fill them, so a wrong id or a binding to nothing becomes a
// line in the Problems panel with its file and line instead of a page that quietly stays empty (task 74).
//
// Nothing here needs a UI or a game running: the checks read text. ScriptModule runs them when a script or a page is loaded
// or saved and logs each finding as "file:line: text", which is the form the Problems panel reads a location from.

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace kke::uicheck {

// One thing wrong: where, and what it says (the text alone, without the location).
struct Finding {
    std::string file; // the script or page the finding is in
    int line = 0; // 1-based
    std::string text; // what is wrong, in plain words
    // "file:line: text", the form the Problems panel parses a location from.
    std::string message() const;
};

// Every `id="..."` in a page, with the line it is on.
std::set<std::string> idsOf(const std::string& markup);

// The data bindings in a page (data-model, data-if, data-for, data-class-x, data-attr-x, data-style-x, data-value, data-rml, data-event-x
// and {{ expressions }}) that name a value `published` does not hold. `published` is what the game puts into the page's data model; a page
// a script loads gets nothing published, so every binding there is reported. Names a data-for makes (its row and index) are not reported.
std::vector<Finding> bindings(const std::string& file, const std::string& markup, const std::set<std::string>& published = {});

// The ui.text / ui.rml / ui.class / ui.property / ui.onClick / ... calls in a script that name an id the page does not have. A page is
// known by the variable `local hud = ui.load("hud.rml")` gave it; `readPage(name)` returns that page's text (nullopt: not found, which
// is not reported here: ui.load itself says so). Only string-literal ids are checked.
std::vector<Finding> ids(const std::string& scriptFile, const std::string& script,
                         const std::function<std::optional<std::string>(const std::string&)>& readPage);

// The style sheets (`<link ... href="x.rcss">`) a page names, as written.
std::vector<std::string> styleSheetsOf(const std::string& markup);

} // namespace kke::uicheck
