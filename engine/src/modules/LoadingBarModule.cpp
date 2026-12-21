#include "khy/modules/LoadingBarModule.h"
#include "khy/Text.h"

#include "khy/Application.h"
#include "khy/Log.h"
#include "khy/modules/UiModule.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <typeindex>

namespace khy {

namespace {
const char* kRml = R"(
<rml>
<head>
    <title>Loading</title>
    <style>
        body { font-family: Noto Sans; color: #e8ecf4; pointer-events: none; width: 100%; height: 100%; }
        div { display: block; }
        #box { position: absolute; top: 14dp; left: 30%; width: 40%; padding: 7dp 12dp 9dp 12dp; border-radius: 9dp;
               background-color: #0e1322dd; border: 1dp #2f3a5c; }
        #label { font-size: 15dp; padding-bottom: 5dp; text-align: center; }
        #track { height: 6dp; border-radius: 3dp; background-color: #2a2340; }
        #fill { height: 6dp; border-radius: 3dp; width: 0%; background-color: #f2902a; }
    </style>
</head>
<body><div id="box"><div id="label"></div><div id="track"><div id="fill"></div></div></div></body>
</rml>
)";
} // namespace

std::vector<ModuleDependency> LoadingBarModule::dependencies() const {
    return { { std::type_index(typeid(UiModule)), false, "draws the bar" } };
}

void LoadingBarModule::init(Application& app) { m_app = &app; }

void LoadingBarModule::build() {
    auto* ui = m_app ? m_app->getModule<UiModule>() : nullptr;
    if (!ui || !ui->running() || m_doc) return;
    m_doc = ui->loadText(kRml, "loading_bar");
    if (!m_doc) {
        log::get(name())->error("could not build the loading bar");
        return;
    }
    m_box = m_doc.find("box");
    m_label = m_doc.find("label");
    m_fill = m_doc.find("fill");
    m_doc.show();
}

void LoadingBarModule::show(const std::string& label, float fraction) {
    m_want = true;
    m_text = label;
    if (std::isfinite(fraction)) m_fraction = std::clamp(fraction, 0.0f, 1.0f);
}

void LoadingBarModule::hide() {
    if (m_want) m_fraction = 1.0f;
    m_want = false;
}

void LoadingBarModule::frameStart(const UpdateContext& ctx) {
    // In and out over a fifth of a second; a hidden bar lingers full for a moment, so the end is seen.
    const float target = m_want ? 1.0f : 0.0f;
    m_alpha += (target - m_alpha) * std::min(1.0f, ctx.dt * (m_want ? 8.0f : 3.0f));
    if (!m_want && m_alpha < 0.02f) m_alpha = 0.0f;
    if (m_alpha <= 0.0f && !m_doc) return;
    build();
    if (!m_doc || !m_box) return;
    if (m_alpha != m_shownAlpha) {
        m_shownAlpha = m_alpha;
        if (m_alpha <= 0.0f) m_doc.hide();
        else {
            if (!m_doc.visible()) m_doc.show();
            m_box.setProperty("opacity", khy::floatText(double(m_alpha)));
        }
    }
    if (m_alpha > 0.0f) m_doc.toFront(); // over the menus
    char pct[24];
    std::snprintf(pct, sizeof pct, "  %d%%", static_cast<int>(std::lround(m_fraction * 100.0f)));
    const std::string text = m_text + pct;
    if (text != m_shownText) {
        m_shownText = text;
        m_label.setText(text);
    }
    if (m_fraction != m_shownFraction) {
        m_shownFraction = m_fraction;
        char w[24];
        std::snprintf(w, sizeof w, "%.1f%%", static_cast<double>(m_fraction * 100.0f));
        m_fill.setProperty("width", w);
    }
}

void LoadingBarModule::shutdown() {
    m_doc.close();
    m_box = m_label = m_fill = {};
}

} // namespace khy
