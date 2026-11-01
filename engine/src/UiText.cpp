#include "kke/UiText.h"

#include "kke/Log.h"
#include "kke/WorldFonts.h"

#include "FontEngineInterfaceHarfBuzz.h"

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/StringUtilities.h>
#include <RmlUi/Core/TextInputContext.h>

namespace kke::ui {

std::unique_ptr<Rml::FontEngineInterface> makeShapingFontEngine() { return std::make_unique<FontEngineInterfaceHarfBuzz>(); }

int loadWorldFonts(const std::string& language, std::set<std::string>& loaded, const std::string& fontsDir) {
    int n = 0;
    for (const WorldFont& f : worldFonts(language, fontsDir)) {
        const std::string key = f.path + "#" + std::to_string(f.faceIndex);
        if (!loaded.insert(key).second) continue;
        if (Rml::LoadFontFace(f.path, /*fallback_face=*/true, Rml::Style::FontWeight::Auto, f.faceIndex)) {
            ++n;
            if (f.system) log::get("UI")->info("{} text uses the system font {} (face {})", f.script, f.path, f.faceIndex);
        } else
            log::get("UI")->warn("font '{}' (face {}) for {} could not be loaded: that script shows as boxes", f.path, f.faceIndex, f.script);
    }
    return n;
}

void TextComposition::OnActivate(Rml::TextInputContext* input_context) {
    m_context = input_context;
    m_start = m_end = 0;
}

void TextComposition::OnDeactivate(Rml::TextInputContext* input_context) {
    if (m_context == input_context) m_context = nullptr;
    m_start = m_end = 0;
}

void TextComposition::OnDestroy(Rml::TextInputContext* input_context) {
    if (m_context == input_context) m_context = nullptr;
    m_start = m_end = 0;
}

void TextComposition::edit(const std::string& text, int start, int length) {
    if (!m_context) return;
    const int count = static_cast<int>(Rml::StringUtilities::LengthUTF8(text));
    const bool wasComposing = m_start != m_end;
    // A new composition replaces the selection (or starts at the caret).
    if (!wasComposing) m_context->GetSelectionRange(m_start, m_end);
    if (wasComposing || count > 0) m_context->SetText(text, m_start, m_end);
    m_end = m_start + count;
    m_context->SetCompositionRange(m_start, m_end);
    if (count > 0 && start >= 0 && length >= 0) m_context->SetSelectionRange(m_start + start, m_start + start + length);
    else if (wasComposing) m_context->SetCursorPosition(m_end);
    // SDL ends a composition with an empty edit and sends the chosen text as text input.
    if (wasComposing && count == 0) {
        m_context->CommitComposition(Rml::StringView());
        m_start = m_end = 0;
    }
}

} // namespace kke::ui
