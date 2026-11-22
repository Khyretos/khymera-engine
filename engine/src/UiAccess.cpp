#include "kke/UiAccess.h"
#include "kke/Parse.h"

#include "kke/Localization.h"

#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Elements/ElementFormControlSelect.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace kke::ui {

namespace {

bool isInteractive(AccessRole role) {
    switch (role) {
    case AccessRole::Button:
    case AccessRole::Link:
    case AccessRole::Tab:
    case AccessRole::CheckBox:
    case AccessRole::RadioButton:
    case AccessRole::Slider:
    case AccessRole::ComboBox:
    case AccessRole::TextInput:
    case AccessRole::PasswordInput:
    case AccessRole::MultilineTextInput: return true;
    default: return false;
    }
}

bool roleFromWord(const std::string& w, AccessRole& role) {
    static const std::unordered_map<std::string, AccessRole> roles = {
        { "button", AccessRole::Button },     { "link", AccessRole::Link },
        { "tab", AccessRole::Tab },           { "checkbox", AccessRole::CheckBox },
        { "switch", AccessRole::CheckBox },   { "radio", AccessRole::RadioButton },
        { "slider", AccessRole::Slider },     { "combobox", AccessRole::ComboBox },
        { "textbox", AccessRole::TextInput }, { "heading", AccessRole::Heading },
        { "img", AccessRole::Image },         { "image", AccessRole::Image },
        { "dialog", AccessRole::Dialog },     { "alertdialog", AccessRole::Dialog },
        { "alert", AccessRole::Alert },       { "group", AccessRole::Group },
        { "label", AccessRole::Label },       { "progressbar", AccessRole::ProgressIndicator },
    };
    const auto it = roles.find(w);
    if (it == roles.end()) return false;
    role = it->second;
    return true;
}

// The role an element has on its own (Group when it is just a container).
AccessRole roleOf(Rml::Element& e, int& level) {
    AccessRole role = AccessRole::Group;
    if (roleFromWord(e.GetAttribute<Rml::String>("role", ""), role)) {
        if (role == AccessRole::Heading) level = e.GetAttribute<int>("aria-level", 2);
        return role;
    }
    const Rml::String& tag = e.GetTagName();
    if (tag == "button") return AccessRole::Button;
    if (tag == "input") {
        const Rml::String type = e.GetAttribute<Rml::String>("type", "text");
        if (type == "checkbox") return AccessRole::CheckBox;
        if (type == "radio") return AccessRole::RadioButton;
        if (type == "range") return AccessRole::Slider;
        if (type == "password") return AccessRole::PasswordInput;
        if (type == "submit" || type == "button") return AccessRole::Button;
        return AccessRole::TextInput;
    }
    if (tag == "select") return AccessRole::ComboBox;
    if (tag == "textarea") return AccessRole::MultilineTextInput;
    if (tag == "progress") return AccessRole::ProgressIndicator;
    if (tag == "img") return AccessRole::Image;
    if (tag == "a" && e.HasAttribute("href")) return AccessRole::Link;
    if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
        level = tag[1] - '0';
        return AccessRole::Heading;
    }
    if (e.HasAttribute("data-event-click") || e.HasAttribute("onclick") || e.GetComputedValues().tab_index() == Rml::Style::TabIndex::Auto)
        return AccessRole::Button;
    return AccessRole::Group;
}

// Visible text under an element, spaces collapsed.
void collectText(Rml::Element& e, std::string& out) {
    if (!e.IsVisible()) return;
    if (auto* text = dynamic_cast<Rml::ElementText*>(&e)) {
        // Right-to-left text is drawn in display order (kke::bidi): a screen
        // reader gets it back in logical order, as it is read.
        out += Localization::get().logical(text->GetText());
        out += ' ';
        return;
    }
    if (e.GetAttribute<Rml::String>("aria-hidden", "") == "true") return;
    for (int i = 0; i < e.GetNumChildren(); ++i) collectText(*e.GetChild(i), out);
}

std::string collapse(const std::string& s) {
    std::string out;
    bool space = false;
    for (char c : s) {
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
            space = !out.empty();
            continue;
        }
        if (space) out += ' ';
        space = false;
        out += c;
    }
    return out;
}

std::string textOf(Rml::Element& e) {
    std::string s;
    collectText(e, s);
    return collapse(s);
}

bool hasInteractive(Rml::Element& e) {
    for (int i = 0; i < e.GetNumChildren(); ++i) {
        Rml::Element* c = e.GetChild(i);
        if (!c->IsVisible() || dynamic_cast<Rml::ElementText*>(c)) continue;
        int level = 0;
        if (isInteractive(roleOf(*c, level)) || hasInteractive(*c)) return true;
    }
    return false;
}

void setBounds(AccessNode& n, Rml::Element& e) {
    const Rml::Vector2f at = e.GetAbsoluteOffset(Rml::BoxArea::Border);
    const Rml::Vector2f size = e.GetBox().GetSize(Rml::BoxArea::Border);
    n.x = at.x;
    n.y = at.y;
    n.width = size.x;
    n.height = size.y;
}

uint64_t idOf(const Rml::Element* e) { return static_cast<uint64_t>(reinterpret_cast<uintptr_t>(e)); }

std::string attr(Rml::Element& e, const char* name) { return e.GetAttribute<Rml::String>(name, ""); }

struct Builder {
    AccessTree& tree;
    Rml::Element* focused;
    uint64_t focusId = 0;

    size_t add(AccessNode node) {
        tree.nodes.push_back(std::move(node));
        return tree.nodes.size() - 1;
    }

    AccessNode leaf(Rml::Element& e, AccessRole role, int level) {
        AccessNode n;
        n.id = idOf(&e);
        n.role = role;
        n.level = level;
        setBounds(n, e);
        n.disabled = e.HasAttribute("disabled");
        n.focusable = isInteractive(role) && !n.disabled;
        n.name = attr(e, "aria-label");
        if (n.name.empty()) n.name = attr(e, role == AccessRole::Image ? "alt" : "title");
        auto* control = dynamic_cast<Rml::ElementFormControl*>(&e);
        switch (role) {
        case AccessRole::CheckBox:
        case AccessRole::RadioButton:
            n.checked = (e.HasAttribute("checked") || attr(e, "aria-checked") == "true") ? 1 : 0;
            if (n.name.empty()) n.name = labelFor(e);
            break;
        case AccessRole::Slider:
        case AccessRole::ProgressIndicator: {
            n.hasNumber = true;
            const std::string v = control ? control->GetValue() : attr(e, "value");
            n.number = kke::toDouble((v.empty() ? attr(e, "aria-valuenow") : v).c_str());
            n.minimum = e.GetAttribute<double>("min", e.GetAttribute<double>("aria-valuemin", 0.0));
            n.maximum = e.GetAttribute<double>("max", e.GetAttribute<double>("aria-valuemax", role == AccessRole::Slider ? 100.0 : 1.0));
            n.step = e.GetAttribute<double>("step", 0.0);
            if (n.name.empty()) n.name = labelFor(e);
            break;
        }
        case AccessRole::TextInput:
        case AccessRole::MultilineTextInput:
            if (control) n.value = control->GetValue();
            [[fallthrough]];
        case AccessRole::PasswordInput: // its text stays out of the tree
            if (n.name.empty()) n.name = attr(e, "placeholder");
            if (n.name.empty()) n.name = labelFor(e);
            break;
        case AccessRole::ComboBox:
            if (auto* select = dynamic_cast<Rml::ElementFormControlSelect*>(&e)) {
                const int i = select->GetSelection();
                if (Rml::Element* option = i >= 0 ? select->GetOption(i) : nullptr) n.value = textOf(*option);
            }
            if (n.name.empty()) n.name = labelFor(e);
            break;
        default:
            if (n.name.empty()) n.name = textOf(e);
            break;
        }
        return n;
    }

    // A field's name from the text just before it (a settings row: "Music volume" [slider]).
    static std::string labelFor(Rml::Element& e) {
        if (const std::string id = e.GetId(); !id.empty())
            if (Rml::ElementDocument* doc = e.GetOwnerDocument()) {
                Rml::ElementList labels;
                doc->GetElementsByTagName(labels, "label");
                for (Rml::Element* l : labels)
                    if (l->GetAttribute<Rml::String>("for", "") == id) return textOf(*l);
            }
        // Else the nearest text before it, up to three levels out: <div class="row"><span>Music</span><div><input/></div></div>.
        Rml::Element* at = &e;
        for (int depth = 0; at && depth < 3; ++depth, at = at->GetParentNode()) {
            if (at->GetTagName() == "label") return textOf(*at);
            for (Rml::Element* s = at->GetPreviousSibling(); s; s = s->GetPreviousSibling())
                if (int level = 0; s->IsVisible() && !isInteractive(roleOf(*s, level)) && !hasInteractive(*s)) {
                    const std::string t = textOf(*s);
                    if (!t.empty()) return t;
                }
        }
        return {};
    }

    // Adds the nodes under `e` to the node at `parent`.
    void walk(Rml::Element& e, size_t parent) {
        for (int i = 0; i < e.GetNumChildren(); ++i) {
            Rml::Element* c = e.GetChild(i);
            if (!c->IsVisible() || attr(*c, "aria-hidden") == "true") continue;
            if (auto* text = dynamic_cast<Rml::ElementText*>(c)) {
                const std::string t = collapse(text->GetText());
                if (t.empty()) continue;
                AccessNode n;
                n.id = idOf(c);
                n.role = AccessRole::Label;
                n.name = t;
                setBounds(n, *c);
                tree.nodes[parent].children.push_back(n.id);
                add(std::move(n));
                continue;
            }
            int level = 0;
            const AccessRole role = roleOf(*c, level);
            const bool interactive = isInteractive(role);
            if (interactive || role == AccessRole::Heading || role == AccessRole::Image || role == AccessRole::ProgressIndicator ||
                (role == AccessRole::Group && !hasInteractive(*c) && !textOf(*c).empty())) {
                // One node for it and everything in it: its text is its name.
                AccessNode n = leaf(*c, role == AccessRole::Group ? AccessRole::Label : role, level);
                if (n.name.empty() && n.value.empty() && !interactive && role != AccessRole::ProgressIndicator) continue;
                if (focused && (focused == c || isAncestor(c, focused))) focusId = n.id;
                tree.nodes[parent].children.push_back(n.id);
                add(std::move(n));
                continue;
            }
            if (role == AccessRole::Group && attr(*c, "role").empty() && attr(*c, "aria-label").empty()) {
                walk(*c, parent); // a plain container: its contents belong to the parent
                continue;
            }
            AccessNode n = leaf(*c, role, level);
            n.name = attr(*c, "aria-label");
            tree.nodes[parent].children.push_back(n.id);
            const size_t at = add(std::move(n));
            walk(*c, at);
        }
    }

    static bool isAncestor(const Rml::Element* a, const Rml::Element* e) {
        for (const Rml::Element* p = e ? e->GetParentNode() : nullptr; p; p = p->GetParentNode())
            if (p == a) return true;
        return false;
    }
};

Rml::Element* findIn(Rml::Element* e, uint64_t id) {
    if (idOf(e) == id) return e;
    for (int i = 0; i < e->GetNumChildren(); ++i)
        if (Rml::Element* hit = findIn(e->GetChild(i), id)) return hit;
    return nullptr;
}

std::string number(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", v);
    return buf;
}

} // namespace

const char* roleWord(AccessRole role) {
    switch (role) {
    case AccessRole::Window: return "window";
    case AccessRole::Document: return "page";
    case AccessRole::Dialog: return "dialog";
    case AccessRole::Alert: return "alert";
    case AccessRole::Group: return "group";
    case AccessRole::Label: return "text";
    case AccessRole::Heading: return "heading";
    case AccessRole::Image: return "image";
    case AccessRole::Button: return "button";
    case AccessRole::Link: return "link";
    case AccessRole::Tab: return "tab";
    case AccessRole::CheckBox: return "check box";
    case AccessRole::RadioButton: return "radio button";
    case AccessRole::Slider: return "slider";
    case AccessRole::ComboBox: return "list";
    case AccessRole::TextInput: return "text field";
    case AccessRole::PasswordInput: return "password field";
    case AccessRole::MultilineTextInput: return "text area";
    case AccessRole::ProgressIndicator: return "progress";
    }
    return "";
}

const AccessNode* AccessTree::find(uint64_t id) const {
    for (const AccessNode& n : nodes)
        if (n.id == id) return &n;
    return nullptr;
}

AccessTree accessTree(Rml::Context& context, const std::string& title) {
    AccessTree tree;
    AccessNode root;
    root.id = kRootId;
    root.role = AccessRole::Window;
    root.name = title;
    root.width = static_cast<float>(context.GetDimensions().x);
    root.height = static_cast<float>(context.GetDimensions().y);
    tree.nodes.push_back(root);
    Builder b{ tree, context.GetFocusElement() };
    for (int i = 0; i < context.GetNumDocuments(); ++i) {
        Rml::ElementDocument* doc = context.GetDocument(i);
        if (!doc || !doc->IsVisible() || doc->GetAttribute<Rml::String>("aria-hidden", "") == "true") continue;
        AccessNode d;
        d.id = idOf(doc);
        AccessRole role = AccessRole::Document;
        if (doc->IsModal()) role = AccessRole::Dialog;
        roleFromWord(doc->GetAttribute<Rml::String>("role", ""), role);
        d.role = role;
        d.name = doc->GetAttribute<Rml::String>("aria-label", doc->GetTitle());
        setBounds(d, *doc);
        const size_t at = b.add(std::move(d));
        b.walk(*doc, at);
        if (b.tree.nodes[at].children.empty()) {
            b.tree.nodes.erase(b.tree.nodes.begin() + static_cast<std::ptrdiff_t>(at));
            continue;
        }
        tree.nodes[0].children.push_back(tree.nodes[at].id);
    }
    if (b.focusId) tree.focus = b.focusId;
    return tree;
}

std::vector<const AccessNode*> changedNodes(const AccessTree& before, const AccessTree& after) {
    std::unordered_map<uint64_t, const AccessNode*> old;
    for (const AccessNode& n : before.nodes) old.emplace(n.id, &n);
    std::vector<const AccessNode*> out;
    for (const AccessNode& n : after.nodes) {
        const auto it = old.find(n.id);
        if (it == old.end() || !(*it->second == n)) out.push_back(&n);
    }
    return out;
}

Rml::Element* elementFor(Rml::Context& context, uint64_t id) {
    if (id == kRootId) return nullptr;
    for (int i = 0; i < context.GetNumDocuments(); ++i)
        if (Rml::Element* hit = findIn(context.GetDocument(i), id)) return hit;
    return nullptr;
}

std::string spoken(const AccessNode& node) {
    Localization& loc = Localization::get();
    auto word = [&](const std::string& w) {
        std::string key = "a11y.role." + w;
        for (char& c : key)
            if (c == ' ') c = '_';
        return loc.has(key) ? loc.tr(key) : w;
    };
    std::string out = node.name;
    auto part = [&](const std::string& s) {
        if (s.empty()) return;
        if (!out.empty()) out += ", ";
        out += s;
    };
    if (node.role != AccessRole::Label) part(word(roleWord(node.role)));
    if (node.role == AccessRole::Heading && node.level > 0) out += " " + std::to_string(node.level);
    if (node.checked >= 0) part(word(node.checked ? "checked" : "not checked"));
    if (node.hasNumber) {
        if (node.role == AccessRole::ProgressIndicator && node.maximum > 0)
            part(number(std::round(100.0 * node.number / node.maximum)) + "%");
        else
            part(number(node.number));
    }
    part(node.value);
    if (node.disabled) part(word("unavailable"));
    return out;
}

} // namespace kke::ui
