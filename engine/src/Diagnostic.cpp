#include "khy/Diagnostic.h"

#include <nlohmann/json.hpp>

#include <utility>

namespace khy {

std::string_view severityName(Severity s) {
    switch (s) {
    case Severity::Error: return "error";
    case Severity::Warning: return "warning";
    case Severity::Info: return "info";
    case Severity::Hint: return "hint";
    }
    return "warning";
}

std::optional<Severity> severityFromName(std::string_view name) {
    if (name == "error") return Severity::Error;
    if (name == "warning") return Severity::Warning;
    if (name == "info") return Severity::Info;
    if (name == "hint") return Severity::Hint;
    return std::nullopt;
}

namespace {

nlohmann::ordered_json jsonOf(const Diagnostic& d) {
    nlohmann::ordered_json j;
    j["source"] = d.source;
    j["file"] = d.file;
    j["line"] = d.range.line;
    j["col"] = d.range.col;
    j["end_line"] = d.range.endLine;
    j["end_col"] = d.range.endCol;
    j["severity"] = std::string(severityName(d.severity));
    j["code"] = d.code;
    j["message"] = d.message;
    j["tip"] = d.tip;
    if (d.fix) {
        j["fix"] = {{"line", d.fix->range.line}, {"col", d.fix->range.col}, {"end_line", d.fix->range.endLine},
                    {"end_col", d.fix->range.endCol}, {"text", d.fix->text}, {"title", d.fix->title}};
    }
    if (!d.related.empty()) {
        nlohmann::ordered_json r = nlohmann::ordered_json::array();
        for (const DiagnosticRelated& x : d.related)
            r.push_back({{"file", x.file}, {"line", x.line}, {"col", x.col}, {"message", x.message}});
        j["related"] = std::move(r);
    }
    if (d.nodeId) j["node_id"] = *d.nodeId;
    if (!d.pin.empty()) j["pin"] = d.pin;
    return j;
}

} // namespace

std::string toJson(const Diagnostic& d) {
    // Invalid UTF-8 in a message (a script's own bytes quoted back) becomes U+FFFD, never a throw.
    return jsonOf(d).dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string toJson(const std::vector<Diagnostic>& list) {
    nlohmann::ordered_json all = nlohmann::ordered_json::array();
    for (const Diagnostic& d : list) all.push_back(jsonOf(d));
    nlohmann::ordered_json j;
    j["diagnostics"] = std::move(all);
    return j.dump(1, ' ', false, nlohmann::json::error_handler_t::replace);
}

std::string toText(const Diagnostic& d) {
    std::string out = d.file;
    if (d.range.line > 0) {
        out += ":" + std::to_string(d.range.line);
        if (d.range.col > 0) out += ":" + std::to_string(d.range.col);
    }
    out += ": ";
    out += severityName(d.severity);
    out += ": " + d.message;
    if (!d.code.empty()) out += " [" + d.code + "]";
    return out;
}

DiagnosticCounts countDiagnostics(const std::vector<Diagnostic>& list) {
    DiagnosticCounts c;
    for (const Diagnostic& d : list) {
        switch (d.severity) {
        case Severity::Error: ++c.errors; break;
        case Severity::Warning: ++c.warnings; break;
        case Severity::Info: ++c.infos; break;
        case Severity::Hint: ++c.hints; break;
        }
    }
    return c;
}

} // namespace khy
