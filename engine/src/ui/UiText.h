#pragma once

#include <RmlUi/Core/FontEngineInterface.h>
#include <RmlUi/Core/TextInputHandler.h>
#include <RmlUi/Core/Texture.h> // Rml::Texture defined, not only forward-declared beside kke::Texture (clang-tidy forward-declaration-namespace)

#include <memory>
#include <set>
#include <string>

namespace Rml {
class TextInputContext;
}

namespace kke::ui {

// The game UI's font engine (docs/LOCALIZATION.md "Fonts"): RmlUi's HarfBuzz
// engine (third_party/rmlui-harfbuzz), so Devanagari, Thai and the other scripts
// that build syllables from several letters come out right, each run of a
// string shaped with its own script's rules. Set it with
// Rml::SetFontEngineInterface() before Rml::Initialise() and keep it alive
// until after Rml::Shutdown(). Text arrives in display order (kke::bidi
// already joined and reordered right-to-left text), so it is laid out left
// to right.
std::unique_ptr<Rml::FontEngineInterface> makeShapingFontEngine();

// Loads the world fonts (kke/WorldFonts.h) for `language` as fallback faces,
// skipping any in `loaded` ("path#face"), which it adds to. Returns how many
// it loaded now.
int loadWorldFonts(const std::string& language, std::set<std::string>& loaded, const std::string& fontsDir = "assets/fonts");

// Typing with an input method (IME: Japanese, Chinese, Korean, ...): the
// text being composed shows in the focused text field, underlined, and the
// IME's candidate window opens at the caret (SystemInterface::ActivateKeyboard
// sets SDL's text input area). Set with Rml::SetTextInputHandler() before
// Rml::Initialise(). Adapted from RmlUi's SDL backend (MIT).
class TextComposition : public Rml::TextInputHandler {
public:
    void OnActivate(Rml::TextInputContext* input_context) override;
    void OnDeactivate(Rml::TextInputContext* input_context) override;
    void OnDestroy(Rml::TextInputContext* input_context) override;
    // SDL_EVENT_TEXT_EDITING: the composition as it stands (`text`, UTF-8),
    // with the IME's own selection inside it (`start`, `length` in
    // characters; -1 when it has none). An empty `text` ends the
    // composition; the committed text then arrives as SDL_EVENT_TEXT_INPUT.
    void edit(const std::string& text, int start, int length);
    bool composing() const { return m_start != m_end; }
    Rml::TextInputContext* active() const { return m_context; }

private:
    Rml::TextInputContext* m_context = nullptr;
    int m_start = 0, m_end = 0; // the composition's range in the field, in characters
};

} // namespace kke::ui
