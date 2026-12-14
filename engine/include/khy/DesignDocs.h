#pragma once
// A game's own design documents (G454, Kees 2026-12-08: "the design documents of the game itself in the project of the
// game, with their pictures, so you don't have to look anywhere else, and the assistant can read them"): the project's
// notes (README.md, IDEA.md, TASKS.md...) and every page in its docs/ folder, with the pictures beside them. The editor's
// Docs panel shows them (its Game tab) and the assistant reads them with its `design` tool (tools/agent/khy_agent.py
// op_design lists them in the same order).
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace khy::designdocs {

// A picture a page shows: what it is (the alt text) and the file or address as the page names it.
struct Picture {
    std::string alt; // what the picture shows, as the page says it
    std::string ref; // the file (relative to the page) or the web address
};

// A Markdown line that is only a picture: `![alt](path "title")` or `<img src="path" alt="...">`, spaces round it allowed.
// False for any other line (a picture inside a sentence stays text).
inline bool pictureLine(std::string_view line, Picture& out) {
    const size_t a = line.find_first_not_of(" \t");
    const size_t b = line.find_last_not_of(" \t\r");
    if (a == std::string_view::npos) return false;
    line = line.substr(a, b - a + 1);
    if (line.size() > 4 && line.substr(0, 2) == "![" && line.back() == ')') {
        const size_t close = line.find("](");
        if (close == std::string_view::npos) return false;
        out.alt = std::string(line.substr(2, close - 2));
        std::string_view ref = line.substr(close + 2, line.size() - close - 3);
        if (!ref.empty() && ref.front() == '<') { // <a path with spaces.png>
            const size_t end = ref.find('>');
            ref = end == std::string_view::npos ? std::string_view() : ref.substr(1, end - 1);
        } else if (const size_t sp = ref.find_first_of(" \t"); sp != std::string_view::npos) {
            ref = ref.substr(0, sp); // the "title" after it dropped
        }
        out.ref = std::string(ref);
        return !out.ref.empty();
    }
    if (line.size() > 5 && line.substr(0, 4) == "<img" && line.back() == '>') {
        auto attr = [&](std::string_view name) -> std::string {
            for (size_t at = line.find(name); at != std::string_view::npos; at = line.find(name, at + 1)) {
                const size_t q = at + name.size();
                if (at == 0 || (line[at - 1] != ' ' && line[at - 1] != '\t') || q + 1 >= line.size() || line[q] != '=') continue;
                const char quote = line[q + 1];
                if (quote != '"' && quote != '\'') continue;
                const size_t end = line.find(quote, q + 2);
                if (end != std::string_view::npos) return std::string(line.substr(q + 2, end - q - 2));
            }
            return {};
        };
        out.ref = attr("src");
        out.alt = attr("alt");
        return !out.ref.empty();
    }
    return false;
}

// A piece of a Markdown line: plain text, or a link's text with where it goes. Links are `[text](target "title")`,
// `[text](<a target with spaces>)`, a picture inside a sentence `![alt](file)` (its alt text, linking the file) and
// `<https://...>`. A `[` with no `](...)` after it stays text.
struct Span {
    std::string text;
    std::string target; // empty: plain text
};

// A line cut into its plain text and its links, in order.
inline std::vector<Span> spans(std::string_view line) {
    auto out = std::vector<Span>();
    auto plain = std::string();
    auto flushPlain = [&] {
        if (!plain.empty()) out.push_back({ plain, {} });
        plain.clear();
    };
    for (size_t i = 0; i < line.size();) {
        const bool pic = line[i] == '!' && i + 1 < line.size() && line[i + 1] == '[';
        if (line[i] == '[' || pic) {
            const size_t open = i + (pic ? 1 : 0);
            const size_t close = line.find(']', open + 1);
            if (close != std::string_view::npos && close + 1 < line.size() && line[close + 1] == '(') {
                std::string_view ref = line.substr(close + 2);
                size_t used = std::string_view::npos;
                if (!ref.empty() && ref.front() == '<') {
                    const size_t end = ref.find('>');
                    if (end != std::string_view::npos && end + 1 < ref.size() && ref[end + 1] == ')') {
                        used = end + 2;
                        ref = ref.substr(1, end - 1);
                    }
                } else if (const size_t end = ref.find(')'); end != std::string_view::npos) {
                    used = end + 1;
                    ref = ref.substr(0, end);
                    if (const size_t sp = ref.find_first_of(" \t"); sp != std::string_view::npos) ref = ref.substr(0, sp); // the "title"
                }
                if (used != std::string_view::npos && !ref.empty()) {
                    flushPlain();
                    auto text = std::string(line.substr(open + 1, close - open - 1));
                    out.push_back({ text.empty() ? std::string(ref) : text, std::string(ref) });
                    i = close + 2 + used;
                    continue;
                }
            }
        } else if (line[i] == '<' && (line.compare(i + 1, 7, "http://") == 0 || line.compare(i + 1, 8, "https://") == 0)) {
            if (const size_t end = line.find('>', i); end != std::string_view::npos && line.substr(i, end - i).find(' ') == std::string_view::npos) {
                flushPlain();
                auto url = std::string(line.substr(i + 1, end - i - 1));
                out.push_back({ url, url });
                i = end + 1;
                continue;
            }
        }
        plain += line[i++];
    }
    flushPlain();
    return out;
}

// The line as read: each link's text in place of its Markdown.
inline std::string unlinked(std::string_view line) {
    auto s = std::string();
    for (const Span& sp : spans(line)) s += sp.text;
    return s;
}

// Whether a link leaves the project: a web or mail address (opened in the browser), not a page or file beside the page.
inline bool webTarget(std::string_view target) {
    return target.find("://") != std::string_view::npos || target.rfind("mailto:", 0) == 0;
}

// Where a picture a page names is on disk: beside the page (or under it), or the path itself when absolute. Empty for a
// web address (http://, https://, data:), which the editor does not fetch.
inline std::filesystem::path resolve(const std::filesystem::path& page, const std::string& ref) {
    if (ref.find("://") != std::string::npos || ref.rfind("data:", 0) == 0) return {};
    const auto p = std::filesystem::path(ref);
    return p.is_absolute() ? p : (page.parent_path() / p).lexically_normal();
}

// The file a page's link goes to: read beside the page, with its #part dropped. Empty for a web link or a bare #part.
inline std::filesystem::path linkFile(const std::filesystem::path& page, std::string target) {
    if (webTarget(target)) return {};
    if (const size_t hash = target.find('#'); hash != std::string::npos) target.erase(hash);
    if (target.empty()) return {};
    return resolve(page, target);
}

// The design pages of a project folder: its own *.md by name, then every *.md under docs/ by path.
inline std::vector<std::filesystem::path> pages(const std::filesystem::path& project) {
    namespace fs = std::filesystem;
    std::vector<fs::path> top, docs;
    std::error_code ec;
    for (fs::directory_iterator it(project, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec) && it->path().extension() == ".md") top.push_back(it->path());
    const fs::path d = project / "docs";
    if (fs::is_directory(d, ec))
        for (fs::recursive_directory_iterator it(d, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec) && it->path().extension() == ".md") docs.push_back(it->path());
    std::sort(top.begin(), top.end());
    std::sort(docs.begin(), docs.end());
    top.insert(top.end(), docs.begin(), docs.end());
    return top;
}

// A page's title: its first "# " heading, else its file name without .md.
inline std::string title(const std::filesystem::path& page) {
    auto in = std::ifstream(page);
    for (std::string line; std::getline(in, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("# ", 0) == 0) return line.substr(2);
    }
    return page.stem().string();
}

} // namespace khy::designdocs
