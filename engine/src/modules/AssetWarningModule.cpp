#include "khy/modules/AssetWarningModule.h"

#include "khy/Application.h"
#include "khy/AssetWarnings.h"
#include "khy/modules/UiModule.h"

#include <typeindex>

namespace khy {

std::vector<ModuleDependency> AssetWarningModule::dependencies() const {
    return { { std::type_index(typeid(UiModule)), false, "draws the banner" } };
}

std::string AssetWarningModule::markupFor(const std::string& text) {
    if (text.empty()) return {};
    std::string body;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        std::string safe;
        for (char c : line) {
            if (c == '<') safe += "&lt;";
            else if (c == '>') safe += "&gt;";
            else if (c == '&') safe += "&amp;";
            else safe += c;
        }
        body += (start == 0 ? "<div class=\"aw1\">" : "<div class=\"aw2\">") + safe + "</div>";
        start = end + 1;
    }
    return "<rml><head><title>Missing assets</title><style>"
           "body { font-family: Noto Sans; pointer-events: none; width: 100%; height: 100%; } div { display: block; }"
           "#aw { position: absolute; left: 0; right: 0; top: 0; background-color: #b3121ce6; color: #ffffff; padding: 6dp 12dp; }"
           ".aw1 { font-size: 22dp; font-weight: bold; } .aw2 { font-size: 16dp; }"
           "</style></head><body class=\"over-menu\"><div id=\"aw\">" + body + "</div></body></rml>";
}

void AssetWarningModule::frameStart(const UpdateContext&) {
    const std::string text = assetwarn::bannerText();
    if (text == m_shownText) return;
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running()) return; // try again next frame
    m_shownText = text;
    if (m_doc) m_doc.close();
    if (text.empty()) return;
    m_doc = ui->loadText(markupFor(text), "asset_warning");
    if (m_doc) {
        m_doc.show();
        m_doc.toFront();
    }
}

void AssetWarningModule::shutdown() {
    if (m_doc) m_doc.close();
}

} // namespace khy
