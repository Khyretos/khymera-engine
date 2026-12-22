// The manual inside the editor (Kees 2026-11-24: "a Manual tab, a book above Home, showing the manual in the editor").
// The manual ships next to the program as HTML (runtime/manual/, made by tools/docs_site/manual.py; Help > Manual opens
// it in the web browser). Here each page is read from there, its <main> turned into the small Markdown the Code view's
// preview draws (EditorModule::markdownView): headings, paragraphs, lists, code and tables. Links and pictures are not
// followed; Open in browser shows the page with them. No manual folder: a message says where it belongs and offers the
// online one.
#include "khy/modules/EditorModule.h"

#include "khy/Application.h"
#include "khy/EditorIcons.h"
#include "khy/EditorUi.h"
#include "khy/Gui.h"
#include "khy/Platform.h"
#include "khy/RuntimeFolder.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace khy {

namespace fs = std::filesystem;
namespace tb = ui::icons::tb;

namespace {

constexpr const char* kOnline = "https://khyretos.github.io/khymera-engine/manual/";

struct ManualPage {
    fs::path file;
    std::string title, group; // group: "" for the main pages, else the subfolder ("cookbook", "tutorials")
    std::string text;         // the page as Markdown, read when first shown or searched
    bool read = false;
};

struct ManualState {
    bool scanned = false;
    fs::path folder;
    uintmax_t bytes = 0;
    std::vector<ManualPage> pages;
    int picked = -1;
    char filter[128] = {};
    bool searchText = false; // the filter looks inside the pages too (they are read once, then kept)
    int show = 0;            // 0: all documents; 1: the manual's own pages only
};

ManualState& manual() {
    static ManualState s;
    return s;
}

std::string readFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

std::string decodeEntities(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '&') {
            out += s[i];
            continue;
        }
        const size_t end = s.find(';', i);
        if (end == std::string::npos || end - i > 10) {
            out += s[i];
            continue;
        }
        const std::string e = s.substr(i + 1, end - i - 1);
        if (e == "amp") out += '&';
        else if (e == "lt") out += '<';
        else if (e == "gt") out += '>';
        else if (e == "quot") out += '"';
        else if (e == "#39" || e == "apos") out += '\'';
        else if (e == "nbsp") out += ' ';
        else if (e.size() > 1 && e[0] == '#') {
            // A numbered character: "&#39;" or "&#x27;" (the book writes ' as &#x27;: "KHY&#x27;s", 2026-11-25
            // picture). Written back as UTF-8.
            const bool hex = e[1] == 'x' || e[1] == 'X';
            const std::string digits = e.substr(hex ? 2 : 1);
            unsigned long cp = 0;
            bool ok = !digits.empty();
            for (char c : digits) {
                const int d = std::isdigit(static_cast<unsigned char>(c)) ? c - '0'
                            : hex && std::isxdigit(static_cast<unsigned char>(c)) ? std::tolower(static_cast<unsigned char>(c)) - 'a' + 10
                                                                                 : -1;
                if (d < 0) ok = false;
                else cp = cp * (hex ? 16u : 10u) + unsigned(d);
            }
            if (!ok || cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) out += s.substr(i, end - i + 1);
            else if (cp < 0x80) out += char(cp);
            else if (cp < 0x800) {
                out += char(0xC0 | (cp >> 6));
                out += char(0x80 | (cp & 0x3F));
            } else if (cp < 0x10000) {
                out += char(0xE0 | (cp >> 12));
                out += char(0x80 | ((cp >> 6) & 0x3F));
                out += char(0x80 | (cp & 0x3F));
            } else {
                out += char(0xF0 | (cp >> 18));
                out += char(0x80 | ((cp >> 12) & 0x3F));
                out += char(0x80 | ((cp >> 6) & 0x3F));
                out += char(0x80 | (cp & 0x3F));
            }
        } else {
            out += s.substr(i, end - i + 1);
        }
        i = end;
    }
    return out;
}

// The page's <main> as the small Markdown markdownView draws. Tags it doesn't know are dropped, their text kept.
std::string htmlToMarkdown(const std::string& html) {
    // The page's own text: what is inside <main ...> (the book's pages have <main id="content">), not its menu.
    size_t from = html.find("<main"), to = html.rfind("</main>");
    if (from != std::string::npos && from + 5 < html.size() && (html[from + 5] == '>' || html[from + 5] == ' ')) from = html.find('>', from);
    else from = std::string::npos;
    from = from == std::string::npos ? 0 : from + 1;
    if (to == std::string::npos || to < from) to = html.size();
    std::string out;
    bool pre = false;
    std::string row; // a table row being built: "| a | b |"
    bool inRow = false, headerRow = false, ruleDone = false;
    auto newline = [&](int n) {
        while (!out.empty() && out.back() == ' ') out.pop_back();
        int have = 0;
        for (size_t k = out.size(); k > 0 && out[k - 1] == '\n'; --k) ++have;
        for (int k = have; k < n; ++k) out += '\n';
    };
    auto emit = [&](const std::string& text) {
        if (inRow) row += text;
        else out += text;
    };
    size_t i = from;
    while (i < to) {
        if (html[i] == '<') {
            const size_t end = html.find('>', i);
            if (end == std::string::npos) break;
            std::string tag = html.substr(i + 1, end - i - 1);
            i = end + 1;
            const bool close = !tag.empty() && tag[0] == '/';
            if (close) tag.erase(0, 1);
            std::string name;
            for (char c : tag) {
                if (std::isalnum(static_cast<unsigned char>(c))) name += char(std::tolower(static_cast<unsigned char>(c)));
                else break;
            }
            if (!close && (name == "script" || name == "style" || name == "head" || name == "nav")) {
                // Not text: a page's scripts, styles, head (its title is shown above) and the site's menu. The page read
                // "try{var t=localStorage..." at its top (cloud picture, 2026-11-25).
                const size_t closing = html.find("</" + name, i);
                if (closing == std::string::npos || closing >= to) break;
                i = html.find('>', closing);
                i = i == std::string::npos ? to : i + 1;
                continue;
            }
            if (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6') {
                if (!close) {
                    newline(2);
                    out += std::string(size_t(name[1] - '0'), '#') + " ";
                } else {
                    // The book's heading links ("I want to...#"): the "#" is a link to the heading, not words of it.
                    while (!out.empty() && (out.back() == '#' || out.back() == ' ') && out.find_last_not_of("# ") != std::string::npos &&
                           out[out.find_last_not_of("# ")] != '\n')
                        out.pop_back();
                    newline(2);
                }
            } else if (name == "p" || name == "div" || name == "ul" || name == "ol" || name == "blockquote") {
                if (!inRow) newline(close ? 2 : 1);
            } else if (name == "br") {
                if (!inRow) newline(1);
            } else if (name == "li" && !close) {
                newline(1);
                out += "- ";
            } else if (name == "pre") {
                newline(1);
                out += "```";
                newline(1);
                pre = !close;
            } else if (name == "tr") {
                if (!close) {
                    inRow = true;
                    headerRow = false;
                    row = "|";
                } else {
                    inRow = false;
                    newline(1);
                    out += row;
                    newline(1);
                    if (headerRow && !ruleDone) {
                        size_t cols = 0;
                        for (char c : row) cols += c == '|' ? 1 : 0;
                        std::string rule = "|";
                        for (size_t k = 1; k < cols; ++k) rule += "---|";
                        out += rule;
                        newline(1);
                        ruleDone = true;
                    }
                }
            } else if (name == "table") {
                ruleDone = false;
                newline(2);
            } else if ((name == "td" || name == "th") && inRow) {
                if (!close) {
                    row += ' ';
                    headerRow = headerRow || name == "th";
                } else {
                    row += " |";
                }
            } else if (name == "img" && !close) {
                const size_t alt = tag.find("alt=\"");
                std::string what = alt == std::string::npos ? std::string() : tag.substr(alt + 5, tag.find('"', alt + 5) - alt - 5);
                emit("[picture" + (what.empty() ? std::string() : ": " + decodeEntities(what)) + "]");
            }
            continue;
        }
        const size_t next = std::min(html.find('<', i), to);
        std::string text = decodeEntities(html.substr(i, next - i));
        i = next;
        if (pre) {
            out += text;
            continue;
        }
        // Outside code a line break in the source is a space, as in HTML.
        std::string flat;
        for (char c : text) {
            const char d = (c == '\n' || c == '\r' || c == '\t') ? ' ' : c;
            if (d == ' ' && !flat.empty() && flat.back() == ' ') continue;
            flat += d;
        }
        if (inRow) std::replace(flat.begin(), flat.end(), '|', '/');
        if (!inRow && (out.empty() || out.back() == '\n')) {
            const size_t a = flat.find_first_not_of(' ');
            flat = a == std::string::npos ? std::string() : flat.substr(a);
        }
        emit(flat);
    }
    return out;
}

std::string titleOf(const std::string& html, const fs::path& file) {
    const size_t a = html.find("<title>"), b = html.find("</title>");
    std::string t = a != std::string::npos && b != std::string::npos && b > a ? decodeEntities(html.substr(a + 7, b - a - 7)) : file.stem().string();
    // The book's "Page · Khymera manual" (book.py): the page's own name only.
    for (const std::string_view tail : { std::string_view(" \u00b7 Khymera manual"), std::string_view(" - Khymera manual") })
        if (t.size() > tail.size() && t.compare(t.size() - tail.size(), tail.size(), tail) == 0) t.erase(t.size() - tail.size());
    return t;
}

void scan(ManualState& s) {
    s.scanned = true;
    s.pages.clear();
    s.bytes = 0;
    const char* base = runtimeBasePath();
    s.folder = fs::path(base ? base : "") / "manual";
    std::error_code ec;
    if (!fs::is_regular_file(s.folder / "index.html", ec)) return;
    s.folder = fs::absolute(s.folder, ec);
    for (fs::recursive_directory_iterator it(s.folder, ec), end; it != end; it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        s.bytes += it->file_size(ec);
        const fs::path& f = it->path();
        if (f.extension() != ".html" || f.filename() == "search.html") continue;
        // Only the start of the file for its title: the text is read when the page is shown.
        std::ifstream in(f, std::ios::binary);
        std::string head(2048, '\0');
        in.read(head.data(), std::streamsize(head.size()));
        head.resize(size_t(in.gcount()));
        const fs::path rel = fs::relative(f, s.folder, ec);
        // A page that only sends the browser on (the folder's index.html points at manual/index.html) is left out:
        // its target is the start page below.
        if (head.find("http-equiv=\"refresh\"") != std::string::npos) continue;
        ManualPage p;
        p.file = f;
        p.title = titleOf(head, f);
        p.group = rel.has_parent_path() ? rel.begin()->string() : std::string();
        s.pages.push_back(std::move(p));
    }
    std::sort(s.pages.begin(), s.pages.end(), [](const ManualPage& a, const ManualPage& b) {
        // The manual's own pages first, then the documents beside it (docs/*.md), then the rest by folder.
        const auto rank = [](const std::string& g) { return g == "manual" ? 0 : g.empty() ? 1 : 2; };
        if (rank(a.group) != rank(b.group)) return rank(a.group) < rank(b.group);
        if (a.group != b.group) return a.group < b.group;
        // A folder's front page (index.html) before its other pages; the group's own front page before a subfolder's.
        const size_t da = size_t(std::distance(a.file.begin(), a.file.end())), db = size_t(std::distance(b.file.begin(), b.file.end()));
        const bool ia = a.file.filename() == "index.html", ib = b.file.filename() == "index.html";
        if (ia && ib && da != db) return da < db;
        if (ia != ib) return ia;
        return a.title < b.title;
    });
    // The start page: the manual's own front page ("The Khymera Engine manual", docs/manual/index.md), else
    // the first index.html.
    s.picked = -1;
    for (size_t i = 0; i < s.pages.size() && s.picked < 0; ++i)
        if (s.pages[i].group == "manual" && s.pages[i].file.filename() == "index.html" && s.pages[i].file.parent_path().filename() == "manual") s.picked = int(i);
    for (size_t i = 0; i < s.pages.size() && s.picked < 0; ++i)
        if (s.pages[i].file.filename() == "index.html") s.picked = int(i);
    if (s.picked < 0 && !s.pages.empty()) s.picked = 0;
}

void readPage(ManualPage& p) {
    if (p.read) return;
    p.read = true;
    p.text = htmlToMarkdown(readFile(p.file));
}

std::string lower(std::string t) {
    for (char& c : t) c = char(std::tolower(static_cast<unsigned char>(c)));
    return t;
}

std::string sizeWords(uintmax_t bytes) {
    char b[32];
    std::snprintf(b, sizeof b, "%.1f MB", double(bytes) / (1024.0 * 1024.0));
    return b;
}

} // namespace

bool EditorModule::openManualPage(const std::string& docPath) {
    // docs/X.md is runtime/manual/X.html (tools/docs_site/offline_manual.py); an anchor (#part) is left off.
    ManualState& s = manual();
    if (!s.scanned) scan(s);
    std::string rel = docPath.substr(0, docPath.find('#'));
    if (rel.rfind("docs/", 0) == 0) rel = rel.substr(5);
    if (rel.size() > 3 && rel.compare(rel.size() - 3, 3, ".md") == 0) rel = rel.substr(0, rel.size() - 3) + ".html";
    const fs::path want = s.folder / rel;
    for (size_t i = 0; i < s.pages.size(); ++i) {
        std::error_code ec;
        if (s.pages[i].file == want || fs::equivalent(s.pages[i].file, want, ec)) {
            s.picked = int(i);
            m_tab = Tab::Manual;
            return true;
        }
    }
    return false;
}

void EditorModule::manualPage() {
    ManualState& s = manual();
    if (!s.scanned) scan(s);
    const float fs = gui::fontSize();
    if (s.pages.empty()) {
        const std::string where = s.folder.string();
        ui::emptyState(tb::BookOff, "Manual not found",
                       ("The manual belongs in " + where + " next to the program. Restore that folder (it comes with every build and "
                        "install), or read the manual online.")
                           .c_str());
        if (ui::button(tb::World, "Open the manual online", kOnline)) platform::openUrl(kOnline);
        gui::sameLine();
        if (ui::button(tb::Refresh, "Look again", "Read the folder again (after you restored it).")) s.scanned = false;
        return;
    }
    // The list on the left: a filter, then the pages by group.
    ui::beginSplit("##manualSplit", 16.0f, 0.26f);
    gui::beginChild("##manualList", glm::vec2(0.0f, 0.0f));
    ui::titleBand(tb::Book, "Manual");
    ui::info("Manual", ("The engine's manual, " + std::to_string(s.pages.size()) + " pages, " + sizeWords(s.bytes) + " in " + s.folder.string() +
                        ". Help > Manual (Shift+F1) opens the same pages in your web browser, with their links and pictures.")
                           .c_str());
    gui::setNextItemWidth(-1.0f);
    gui::inputTextWithHint("##manualFilter", "Find a page", s.filter, sizeof s.filter);
    ui::explain("Find a page", "Shows the pages whose title holds these letters; tick Inside pages to look in their text too.");
    gui::checkbox("Inside pages", &s.searchText);
    ui::tip("Also look in every page's text (the first time reads all pages, a second or two).");
    // Which pages the list holds: every document that came with the engine, or the manual's own chapters.
    gui::radioButton("All documents", &s.show, 0);
    ui::tip("List every document that comes with the engine: the manual, the guides, the API pages and the notes.");
    gui::radioButton("The manual", &s.show, 1); // under it: side by side they don't fit a narrow list
    ui::tip("List only the manual's own chapters, the place to start reading.");
    gui::beginChild("##manualRows", glm::vec2(0.0f, 0.0f));
    const std::string q = lower(s.filter);
    std::string group = "\x01";
    for (size_t i = 0; i < s.pages.size(); ++i) {
        ManualPage& p = s.pages[i];
        if (s.show == 1 && p.group != "manual") continue;
        if (!q.empty()) {
            bool hit = lower(p.title).find(q) != std::string::npos;
            if (!hit && s.searchText) {
                readPage(p);
                hit = lower(p.text).find(q) != std::string::npos;
            }
            if (!hit) continue;
        }
        if (p.group != group) {
            group = p.group;
            gui::dummy(glm::vec2(0.0f, fs * 0.2f));
            gui::textDisabled("%s", group == "manual" ? "The manual" : group.empty() ? "Other documents" : group.c_str());
        }
        gui::pushId(int(i));
        if (ui::selectable(p.file == s.folder / "manual" / "index.html" ? tb::Home : tb::FileText, p.title.c_str(), int(i) == s.picked,
                           p.file.string().c_str()))
            s.picked = int(i);
        gui::popId();
    }
    gui::endChild();
    gui::endChild();
    ui::splitNext();
    // The page.
    gui::beginChild("##manualPage", glm::vec2(0.0f, 0.0f), gui::ChildFlags::AlwaysUseWindowPadding);
    if (s.picked >= 0 && s.picked < int(s.pages.size())) {
        ManualPage& p = s.pages[size_t(s.picked)];
        readPage(p);
        if (ui::button(tb::World, "Open in browser", "This page in your web browser, with its links and pictures.")) {
            std::error_code ec;
            const std::string where = fs::absolute(p.file, ec).generic_string();
            platform::openUrl((where.rfind('/', 0) == 0 ? "file://" : "file:///") + where);
        }
        gui::sameLine();
        gui::textDisabled("%s", p.group.empty() ? p.file.filename().string().c_str() : (p.group + "/" + p.file.filename().string()).c_str());
        gui::separator();
        markdownView(p.text);
    } else {
        ui::emptyState(tb::Book, "Pick a page", "Click a page on the left to read it here.");
    }
    gui::endChild();
    ui::endSplit();
}

} // namespace khy
