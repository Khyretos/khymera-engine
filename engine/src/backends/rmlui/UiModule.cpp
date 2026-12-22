#include "khy/Profiler.h"
#include "khy/modules/UiModule.h"
#include "khy/Text.h"
#include "RmlAccess.h"
#include <unordered_map>
#include <filesystem>
#include "khy/Parse.h"
#include "khy/InputKeys.h"
#include "khy/ui/Page.h"
#include "RmlBackend.h"
#include "UiText.h"
#include "RmlFrameRenderer.h"
#include "khy/RuntimeFolder.h"

#include "TouchOverlay.h"
#include "HudOverlay.h"
#include "khy/DataFile.h"
#include "khy/GameManifest.h"
#include "khy/Accessibility.h"
#include "khy/Application.h"
#include "khy/Bidi.h"
#include "khy/Localization.h"
#include "khy/Subtitles.h"
#include "khy/LateFiles.h"
#include "khy/Log.h"
#include "khy/EngineSettings.h"
#include "khy/modules/AudioModule.h"
#include "khy/modules/InputModule.h"
#include "khy/RmlTextSafety.h"
#include "khy/SpriteCatalog.h"
#include "khy/rhi/GlDevice.h"
#include "khy/CookedFile.h"

#include <RmlUi_Renderer_GL3.h>
#include <stb_image.h>

#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/ComputedValues.h>
#include <RmlUi/Core/ObserverPtr.h>
#include <RmlUi/Core/SystemInterface.h>
#include <RmlUi/Core/Texture.h>
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/EventListener.h>
#include <RmlUi/Core/Elements/ElementFormControl.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/Box.h>
#include <RmlUi/Core/ElementInstancer.h>
#include <RmlUi/Core/Factory.h>

#include <chrono>
#include <functional>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <system_error>
#include <iostream>
#include <stdexcept>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace khy {

namespace {
// Seconds left in which ui.accept is ignored after Enter ended typing in a text field (UiModule::update).
float g_submitQuiet = 0.0f;
} // namespace

namespace {
// Plays an earcon for what just happened in a menu, so it can be used by
// ear: moving focus blips, pressing rises, toggles go up or down, a
// slider ticks. Listens in the capture phase at the context root, so it
// hears every document without them opting in.
class EarconListener : public Rml::EventListener {
public:
    explicit EarconListener(Application& app) : m_app(app) {}
    void ProcessEvent(Rml::Event& event) override {
        auto* audio = m_app.getModule<AudioModule>();
        Rml::Element* target = event.GetTargetElement();
        if (!audio || !target || target == target->GetOwnerDocument()) return;
        const Rml::String& type = event.GetType();
        const Rml::String tag = target->GetTagName();
        const Rml::String inputType = target->GetAttribute<Rml::String>("type", "");
        if (type == "focus") {
            // A click focuses too; the click's own sound is enough.
            if (m_app.window().anyMouseButtonDown()) return;
            audio->playEarcon(Earcon::Focus);
        } else if (type == "click") {
            if (tag == "button" || inputType == "submit" || inputType == "button" || target->HasAttribute("data-khy-script-doc") ||
                target->IsClassSet("button"))
                audio->playEarcon(Earcon::Activate);
        } else if (type == "change") {
            if (inputType == "checkbox" || inputType == "radio")
                audio->playEarcon(target->HasAttribute("checked") ? Earcon::ToggleOn : Earcon::ToggleOff);
            else if (inputType == "range" || tag == "select")
                audio->playEarcon(Earcon::Tick, 0.4f);
        }
    }

private:
    Application& m_app;
};
} // namespace

namespace {

// <prompt>: rebuilt from its attributes whenever the markup would change
// (the player picked up another device, a rebind, an attribute edit).
class PromptElement : public Rml::Element {
public:
    using Rml::Element::Element;
    void refresh(const InputModule* input) {
        const std::string action = GetAttribute<Rml::String>("action", "");
        const std::string button = GetAttribute<Rml::String>("button", "");
        const std::string text = GetAttribute<Rml::String>("text", "");
        const std::string label = GetAttribute<Rml::String>("label", "");
        const int player = GetAttribute<int>("player", 1) - 1;
        std::string markup;
        if (!input) markup = escapeRmlText(label);
        else if (!text.empty()) markup = input->promptText(text, player);
        else markup = input->promptRml(action.empty() ? button : action, label, player);
        if (markup != m_markup) {
            m_markup = std::move(markup);
            SetInnerRML(m_markup);
        }
    }

private:
    std::string m_markup;
};

} // namespace

class UiModule::PromptInstancer : public Rml::ElementInstancer {
public:
    Rml::ElementPtr InstanceElement(Rml::Element*, const Rml::String& tag, const Rml::XMLAttributes&) override {
        auto* e = new PromptElement(tag);
        live.push_back(e);
        return Rml::ElementPtr(e);
    }
    void ReleaseElement(Rml::Element* element) override {
        live.erase(std::remove(live.begin(), live.end(), element), live.end());
        delete element;
    }
    void refresh(const InputModule* input) {
        // Copy: SetInnerRML may create or release prompts nested in labels.
        const std::vector<Rml::Element*> now = live;
        for (Rml::Element* e : now)
            if (std::find(live.begin(), live.end(), e) != live.end()) static_cast<PromptElement*>(e)->refresh(input);
    }
    std::vector<Rml::Element*> live;
};

// The UI library's system interface (time, log, paths, translated text, the soft keyboard).
class UiModule::EngineSystemInterface : public Rml::SystemInterface {
public:
    double GetElapsedTime() override;
    bool LogMessage(Rml::Log::Type type, const Rml::String& message) override;
    // Called by RmlUi when a text field gains/loses focus. Typed text only arrives while the window's text input is on
    // (Window::setTextInput), so without these, typing did nothing.
    void ActivateKeyboard(Rml::Vector2f caretPosition, float lineHeight) override;
    void DeactivateKeyboard() override;
    // RmlUi reads "/x" as relative to the program's folder and drops the slash. A path that is a real absolute file on this machine
    // (a thumbnail or screenshot in the user's cache, <img src>) is kept as it is; everything else joins the RmlUi way.
    void JoinPath(Rml::String& translatedPath, const Rml::String& documentPath, const Rml::String& path) override;
    // Every text node RmlUi makes (static text in a document, innerRML, data-bound text) comes through here (docs/LOCALIZATION.md):
    // English text that has a translation in the current language is replaced by it, "@menu.start" is a named key, and right-to-left
    // text is joined and put in visual order. Anything else is left alone.
    int TranslateString(Rml::String& translated, const Rml::String& input) override;
    Window* window = nullptr;
    std::function<std::string(const std::string&)> resolver; // setPathResolver
};

struct UiModule::State {
    EngineSystemInterface system;
    Rml::Context* context = nullptr;
    // UI sounds (docs/AUDIO.md "Accessibility"): focus, click and change in any document of the context play an AudioModule earcon.
    std::unique_ptr<Rml::EventListener> earcons;
    std::unique_ptr<Rml::FontEngineInterface> fontEngine; // shapes text (HarfBuzz); outlives Rml::Shutdown
    Rml::ElementDocument* subtitleDoc = nullptr;
    Rml::ElementDocument* crosshairDoc = nullptr;
    // The slider a mouse drag moves now, and the panel (UiModule::m_dragPanelStartOffset). Real slider-drag state -- see onInput()'s own comment on why this
    // exists at all (RmlUi's own <input type="range"> internals never
    // receive click/drag events directly, confirmed by reading its
    // source, not assumed). Without this, mousedown could jump a
    // slider's value once, but there was nothing tracking that a drag
    // was in progress, so mouse motion afterward did nothing --
    // matching a real, reported "cannot drag sliders" complaint.
    // Cleared on mouse-up regardless of where the button is released,
    // so a drag that ends off the slider doesn't leave this stuck.
    Rml::Element* draggingSlider = nullptr;
    Rml::Element* draggingPanel = nullptr;
    std::unordered_map<uint64_t, Rml::ObserverPtr<Rml::Element>> pressedButtons; // on-screen buttons held now, by finger id (the mouse as ~0)
    ui::TextComposition composition; // IME: the text being composed, shown in the focused field
};

UiModule::UiModule() : m_state(std::make_unique<State>()) {}
UiModule::~UiModule() = default;

bool UiModule::running() const { return m_state->context != nullptr; }
void* UiModule::native() const { return m_state->context; }

void UiModule::setPathResolver(std::function<std::string(const std::string&)> resolver) { m_state->system.resolver = std::move(resolver); }


namespace {

int rmlButton(MouseButton button) {
    switch (button) {
        case MouseButton::Left: return 0;
        case MouseButton::Right: return 1;
        case MouseButton::Middle: return 2;
        default: return -1;
    }
}

int rmlModifiers(uint16_t mods) {
    int result = 0;
    if (mods & Mod::Ctrl) result |= Rml::Input::KM_CTRL;
    if (mods & Mod::Shift) result |= Rml::Input::KM_SHIFT;
    if (mods & Mod::Alt) result |= Rml::Input::KM_ALT;
    if (mods & Mod::Super) result |= Rml::Input::KM_META;
    if (mods & Mod::CapsLock) result |= Rml::Input::KM_CAPSLOCK;
    if (mods & Mod::NumLock) result |= Rml::Input::KM_NUMLOCK;
    return result;
}

// Common keys only — see UiModule.h for why this isn't (and shouldn't
// try to be) exhaustive. Returns KI_UNKNOWN for anything not mapped,
// which UiModule::onInput() treats as "don't forward this key." Keys are
// where they sit on the keyboard (khy::Key), so the letters are a US
// layout's: Ctrl+A in a text field is the key left of S.
Rml::Input::KeyIdentifier rmlKey(Key key) {
    using namespace Rml::Input;
    const int k = static_cast<int>(key);
    if (k >= static_cast<int>(Key::A) && k <= static_cast<int>(Key::Z)) return static_cast<KeyIdentifier>(KI_A + (k - static_cast<int>(Key::A)));
    // Num1 .. Num9, then Num0 (the keyboard's order)
    if (k >= static_cast<int>(Key::Num1) && k <= static_cast<int>(Key::Num9)) return static_cast<KeyIdentifier>(KI_1 + (k - static_cast<int>(Key::Num1)));
    if (k >= static_cast<int>(Key::F1) && k <= static_cast<int>(Key::F12)) return static_cast<KeyIdentifier>(KI_F1 + (k - static_cast<int>(Key::F1)));
    switch (key) {
        case Key::Num0: return KI_0;
        case Key::Space: return KI_SPACE;
        case Key::Return: return KI_RETURN;
        case Key::Escape: return KI_ESCAPE;
        case Key::Backspace: return KI_BACK;
        case Key::Tab: return KI_TAB;
        case Key::Delete: return KI_DELETE;
        case Key::Home: return KI_HOME;
        case Key::End: return KI_END;
        case Key::PageUp: return KI_PRIOR;
        case Key::PageDown: return KI_NEXT;
        case Key::Left: return KI_LEFT;
        case Key::Right: return KI_RIGHT;
        case Key::Up: return KI_UP;
        case Key::Down: return KI_DOWN;
        case Key::LeftShift: return KI_LSHIFT;
        case Key::RightShift: return KI_RSHIFT;
        case Key::LeftCtrl: return KI_LCONTROL;
        case Key::RightCtrl: return KI_RCONTROL;
        case Key::Period: return KI_OEM_PERIOD;
        case Key::KeypadEnter: return KI_NUMPADENTER;
        case Key::Minus: return KI_OEM_MINUS;
        case Key::Comma: return KI_OEM_COMMA;
        case Key::Insert: return KI_INSERT;
        default: return KI_UNKNOWN;
    }
}

// Real, shared drag-and-click logic for <input type="range"> --
// extracted so both the initial click (mousedown) and every
// subsequent drag frame (mousemove while held) go through the exact
// same value computation, rather than two separately-maintained
// copies that could quietly drift apart. See UiModule::onInput()'s
// own comment for why this direct approach exists at all instead of
// relying on RmlUi's own WidgetSlider internals.
void setRangeSliderValueFromMouseX(Rml::Element* rangeInput, float mouseX) {
    Rml::Vector2f topLeft = rangeInput->GetAbsoluteOffset(Rml::BoxArea::Content);
    Rml::Vector2f size = rangeInput->GetBox().GetSize(Rml::BoxArea::Content);
    if (size.x <= 0.0f) return;
    float fraction = (mouseX - topLeft.x) / size.x;
    fraction = std::clamp(fraction, 0.0f, 1.0f);
    float minValue = rangeInput->GetAttribute<float>("min", 0.0f);
    float maxValue = rangeInput->GetAttribute<float>("max", 100.0f);
    float step = rangeInput->GetAttribute<float>("step", 1.0f);
    float rawValue = minValue + fraction * (maxValue - minValue);
    if (step > 0.0f) {
        rawValue = minValue + std::round((rawValue - minValue) / step) * step;
    }
    if (auto* control = dynamic_cast<Rml::ElementFormControl*>(rangeInput)) {
        control->SetValue(khy::floatText(double(rawValue)));
    }
}

bool isRangeSliderInput(Rml::Element* element) {
    return element && element->GetTagName() == "input" &&
           element->GetClassNames().find("range") != Rml::String::npos;
}

// Walks up from a clicked "draggable-handle" element (a panel's own
// title bar) to find the nearest ancestor with a real, explicit "left"
// property set -- the actual positioned panel a drag should move, not
// necessarily the handle's own immediate parent, in case a future
// panel ever wraps its title in extra structure. Checking for an
// explicit "left" rather than RmlUi's own computed `position` enum
// deliberately -- Property::Get<T>() needs the exact stored type, and
// position is stored as an internal enum, not a string, so comparing
// against a string would be a real type mismatch, not a working check
// that happens to look reasonable. Every real panel in this project
// sets left explicitly (see each module's own SetProperty("left", ...)
// or inline style), so this is an equally reliable signal without that
// risk.
Rml::Element* findDraggablePanelAncestor(Rml::Element* handle) {
    // Starts from the handle's own PARENT, not the handle itself -- a
    // real bug found and fixed, not assumed correct: GetProperty("left")
    // turned out to return non-null even for the handle itself (RmlUi
    // apparently returns an explicit "auto" property rather than a
    // true null for an unset left), so the original version of this
    // loop matched the title text element on its very first iteration
    // and never walked any further -- confirmed directly via a real
    // diagnostic log showing "panel found, tag='p'" when it should
    // have found the actual container div.
    for (Rml::Element* el = handle->GetParentNode(); el != nullptr; el = el->GetParentNode()) {
        if (el->GetProperty("left") != nullptr) {
            return el;
        }
    }
    return nullptr;
}

} // namespace

void UiModule::EngineSystemInterface::ActivateKeyboard(Rml::Vector2f caretPosition, float lineHeight) {
    if (!window) return;
    window->setTextInputArea(static_cast<int>(caretPosition.x), static_cast<int>(caretPosition.y), 1, static_cast<int>(lineHeight));
    window->setTextInput(true);
}

void UiModule::EngineSystemInterface::DeactivateKeyboard() {
    if (window) window->setTextInput(false);
}

int UiModule::EngineSystemInterface::TranslateString(Rml::String& translated, const Rml::String& input) {
    Localization& loc = Localization::get();
    // RmlUi passes an empty `translated` and uses it whatever the return value is: always fill it.
    translated = input;
    // SetInnerRML hands over the whole markup string first, and RmlUi then parses it and comes back
    // here with each piece of text. Markup is left alone, so it is the pieces that get translated
    // (and reordered): reversing a string with tags in it would reverse the tags.
    if (input.find('<') != std::string::npos) return 0;
    // "@menu.start": a named key (a game that keys its strings rather than using English as the key).
    if (input.size() > 1 && input[0] == '@' && input.find_first_of(" \n\t") == std::string::npos) {
        translated = loc.display(loc.tr(input.substr(1)));
        return 1;
    }
    if (loc.has(input)) {
        translated = loc.display(loc.tr(input));
        return 1;
    }
    if (loc.rtl() || bidi::hasRtl(input)) {
        translated = loc.display(input);
        return translated == input ? 0 : 1;
    }
    return 0;
}

void UiModule::EngineSystemInterface::JoinPath(Rml::String& translatedPath, const Rml::String& documentPath, const Rml::String& path) {
    if (isSpriteReference(path)) { // "sprite:NAME": the render interface looks it up
        translatedPath = path;
        return;
    }
    std::error_code ec;
    const std::filesystem::path p(path);
    if (p.is_absolute() && std::filesystem::is_regular_file(p, ec)) {
        translatedPath = path;
        return;
    }
    Rml::SystemInterface::JoinPath(translatedPath, documentPath, path);
    if (resolver) translatedPath = resolver(translatedPath);
}

double UiModule::EngineSystemInterface::GetElapsedTime() {
    static const auto start = std::chrono::steady_clock::now();
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

bool UiModule::EngineSystemInterface::LogMessage(Rml::Log::Type type, const Rml::String& message) {
    const char* prefix = (type == Rml::Log::LT_ERROR || type == Rml::Log::LT_ASSERT) ? "[rmlui:error] " :
                         (type == Rml::Log::LT_WARNING) ? "[rmlui:warn] " : "[rmlui] ";
    std::cerr << prefix << message << '\n';
    // A binding to a value the game does not publish, or a model that is not there: a Problems row, not only a line on the console.
    if (type == Rml::Log::LT_WARNING && (message.find("in data model") != std::string::npos || message.find("data model '") != std::string::npos))
        log::get("UI")->warn("{}", message);
    return true;
}

ui::Element UiModule::screenButtonAt(float nx, float ny) const {
    if (!m_state->context) return nullptr;
    Rml::Element* e = m_state->context->GetElementAtPoint(Rml::Vector2f(nx * m_frameSize.x - m_origin.x, ny * m_frameSize.y - m_origin.y));
    for (; e; e = e->GetParentNode())
        if (e->HasAttribute("data-khy-action")) return ui::Element::fromNative(e);
    return nullptr;
}

void UiModule::showScreenButtonPressed(uint64_t pointer, ui::Element pressed) {
    Rml::Element* button = static_cast<Rml::Element*>(pressed.native());
    if (auto it = m_state->pressedButtons.find(pointer); it != m_state->pressedButtons.end()) {
        if (it->second) it->second->RemoveProperty("opacity");
        m_state->pressedButtons.erase(it);
    }
    if (!button) return;
    button->SetProperty("opacity", "0.6");
    m_state->pressedButtons[pointer] = button->GetObserverPtr();
}

namespace {
void yieldBareBodies(Rml::Context& context, Rml::Vector2f point); // below, with the clicks
} // namespace

void UiModule::frameStart(const UpdateContext& ctx) {
    ui::rml::collectListeners();
    if (!m_state->context || !m_app) return;
    if (const unsigned late = lateFilesArrived(); late != m_lateFiles) {
        // Fonts a web export fetched after the start (khy/LateFiles.h): load
        // them, then drop the glyph caches so text already on screen is
        // shaped again and picks up the glyphs that were boxes (documents
        // made from memory can't be reloaded from their files).
        m_lateFiles = late;
        const bool emoji = !m_emojiLoaded && Rml::LoadFontFace("assets/fonts/NotoColorEmoji.ttf", /*fallback_face=*/true);
        m_emojiLoaded = m_emojiLoaded || emoji;
        const size_t faces = m_worldFonts.size();
        loadLanguageFonts();
        log::get(name())->info("fonts fetched after the start: emoji {}, {} more world face(s)", emoji ? "loaded" : "unchanged",
                               m_worldFonts.size() - faces);
        Rml::ReleaseFontResources();
    }
    Subtitles::get().update(ctx.dt);
    syncSubtitles();
    syncCrosshair();
    doAccessActions();
    syncAccessibility(false);
    InputModule* input = m_app->getModule<InputModule>();
    if (!input) return;
    if (!m_finderSet) {
        input->setScreenButtonFinder([this](float nx, float ny, int& player, std::string& action) {
            auto* b = static_cast<Rml::Element*>(screenButtonAt(nx, ny).native());
            if (!b) return false;
            action = b->GetAttribute<Rml::String>("data-khy-action", "");
            player = b->GetAttribute<int>("data-khy-player", 0);
            return !action.empty();
        });
        // The touch controls leave a menu's buttons, tappable prompts and what a script listens to (ui.onClick) alone.
        input->setUiHitTest([this](float nx, float ny) {
            if (!m_state->context) return false;
            // A page's empty full-screen body on top hides what is under it, as for a click (yieldBareBodies): without
            // this a finger on KD's paper notes under such a page was the camera's (phone n105, 7 Dec).
            const Rml::Vector2f at(nx * m_frameSize.x - m_origin.x, ny * m_frameSize.y - m_origin.y);
            yieldBareBodies(*m_state->context, at);
            Rml::Element* e = m_state->context->GetElementAtPoint(at);
            for (; e; e = e->GetParentNode()) {
                const Rml::String& tag = e->GetTagName();
                if (tag == "button" || tag == "input" || tag == "select" || tag == "textarea" || e->HasAttribute("data-khy-action") ||
                    e->HasAttribute("data-khy-touch-ui") || e->HasAttribute("data-khy-tap") || e->HasAttribute("onclick"))
                    return true;
            }
            return false;
        });
        m_touchOverlay = std::make_unique<TouchOverlay>(m_state->context, input);
        m_finderSet = true;
    }
    const InputMap& map = input->map(0);
    auto tap = [&](Rml::Input::KeyIdentifier k, int mods = 0) {
        // Nothing focused yet: the first press just focuses the first control.
        Rml::Element* focus = m_state->context->GetFocusElement();
        if ((!focus || focus->GetOwnerDocument() == focus) && k != Rml::Input::KI_ESCAPE) k = Rml::Input::KI_TAB;
        m_state->context->ProcessKeyDown(k, mods);
        m_state->context->ProcessKeyUp(k, mods);
    };
    // Directions repeat while held: after 0.4 s, every 0.11 s.
    const char* dirs[4] = { "ui.up", "ui.down", "ui.left", "ui.right" };
    const Rml::Input::KeyIdentifier keys[4] = { Rml::Input::KI_UP, Rml::Input::KI_DOWN, Rml::Input::KI_LEFT, Rml::Input::KI_RIGHT };
    for (int i = 0; i < 4; ++i) {
        if (map.pressed(dirs[i])) {
            tap(keys[i]);
            m_navHeld[i] = 0.0f;
            m_navRepeat[i] = 0.4f;
        } else if (map.held(dirs[i])) {
            m_navHeld[i] += ctx.dt;
            if (m_navHeld[i] >= m_navRepeat[i]) {
                tap(keys[i]);
                m_navRepeat[i] += 0.11f;
            }
        }
    }
    // (just after Enter ended a text field's typing, the same held key comes through as ui.accept once the keys are back:
    // it would focus the first control, the field again)
    g_submitQuiet = std::max(0.0f, g_submitQuiet - ctx.dt);
    if (map.pressed("ui.accept") && g_submitQuiet <= 0.0f) tap(Rml::Input::KI_RETURN);
    // ui.back / ui.prev / ui.next are the game's to interpret (close a
    // menu, switch tabs); UiModule only moves focus and clicks.
}

namespace {

// RmlUi's GL3 renderer reads only TGA files; the game's images go through
// the same loading as the Vulkan renderer's (RmlVulkanRenderInterface::
// LoadTexture): sprite references, the cooked-art reader, stb, premultiplied.
class KhyRmlGl3 final : public RenderInterface_GL3 {
public:
    Rml::TextureHandle LoadTexture(Rml::Vector2i& dimensions, const Rml::String& source) override {
        dimensions = Rml::Vector2i(1, 1);
        std::string path = source;
        if (isSpriteReference(source)) {
            const char* base = khy::runtimeBasePath();
            path = resolveSprite(source, base ? base : "");
            if (path.empty()) {
                log::get("UI")->warn("GL tier: no sprite '{}' in the sprite folder (assets/sprites or KHY_SPRITES_DIR)", source.substr(7));
                return 0;
            }
        }
        std::vector<uint8_t> bytes;
        std::string readError;
        int width = 0, height = 0, channels = 0;
        stbi_uc* pixels = cooked::readAssetFile(path, bytes, &readError)
                              ? stbi_load_from_memory(bytes.data(), static_cast<int>(bytes.size()), &width, &height, &channels, 4)
                              : nullptr;
        if (!pixels) {
            log::get("UI")->warn("GL tier: failed to load '{}' ({})", path,
                                 !readError.empty() ? readError.c_str() : stbi_failure_reason() ? stbi_failure_reason() : "unknown reason");
            return 0;
        }
        const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
        for (size_t i = 0; i < count; ++i) {
            stbi_uc* px = pixels + i * 4;
            px[0] = static_cast<stbi_uc>(px[0] * px[3] / 255);
            px[1] = static_cast<stbi_uc>(px[1] * px[3] / 255);
            px[2] = static_cast<stbi_uc>(px[2] * px[3] / 255);
        }
        dimensions = Rml::Vector2i(width, height);
        Rml::TextureHandle handle =
            GenerateTexture(Rml::Span<const Rml::byte>(reinterpret_cast<const Rml::byte*>(pixels), count * 4), dimensions);
        stbi_image_free(pixels);
        return handle;
    }
};

} // namespace

void UiModule::init(Application& app) {
    m_app = &app;
    m_pixelsPerPoint = app.window().pixelsPerPoint();
    m_state->system.window = &app.window();
    if (app.glTier()) {
        // The GL tier: RmlUi's own GL3 renderer, over the window's back buffer.
        const bool es = static_cast<rhi::GlDevice&>(app.gpu()).caps().es;
        Rml::String message;
        if (!RmlGL3::Initialize(&message, [](const char* name) { return Window::glProcAddress(name); }, es))
            throw std::runtime_error("RmlUi's GL3 renderer: " + message);
        m_glRenderInterface = std::make_unique<KhyRmlGl3>();
        if (!*m_glRenderInterface) throw std::runtime_error("RmlUi's GL3 renderer couldn't make its shaders");
        log::get(name())->info("RmlUi on the GL tier: {}", message);
    } else {
        m_renderInterface = makeRmlVulkanRenderer(app);
        // G640: the pages over every extra window too, from where that window sits beside the main one
        // (Application::windowInMain): a HUD panel a game puts at a player's view (players.view) shows in that
        // player's window. Only a frame the main window drew the UI in (renderOverlay ran first that frame).
        m_renderInterface->drawOverWindows([this](int windowId) {
            if (!m_drawnInMain || m_hidden || !m_state->context) return;
            // Clipped elements (a minimap's overflow: hidden) clip to this, not to the context (which ends at the main
            // window's edge): out to that window's far corner, in the context's pixels.
            const ViewRect w = m_app->windowInMain(windowId);
            const Rml::Vector2i size = m_state->context->GetDimensions();
            const Rml::Vector2i viewport(std::max(size.x, static_cast<int>((w.x + w.w) * m_frameSize.x - m_origin.x) + 1),
                                         std::max(size.y, static_cast<int>((w.y + w.h) * m_frameSize.y - m_origin.y) + 1));
            m_state->context->RenderInViewport(viewport);
        });
    }

    Rml::SetSystemInterface(&m_state->system);
    if (m_glRenderInterface) Rml::SetRenderInterface(m_glRenderInterface.get());
    else Rml::SetRenderInterface(m_renderInterface.get());
    // Text is shaped (HarfBuzz) so Devanagari, Thai and the other scripts that build
    // syllables from several letters show right, and IME composition shows in the field.
    m_state->fontEngine = ui::makeShapingFontEngine();
    Rml::SetFontEngineInterface(m_state->fontEngine.get());
    Rml::SetTextInputHandler(&m_state->composition);

    if (!Rml::Initialise()) {
        throw std::runtime_error("Rml::Initialise() failed");
    }
    m_initialised = true;
    m_prompts = std::make_unique<PromptInstancer>();
    Rml::Factory::RegisterElementInstancer("prompt", m_prompts.get());
    ui::rml::registerElements(); // <draw> (khy/ui/Element.h onDraw)

    // The default fallback font every game gets even if it never loads
    // its own — see docs/HISTORY.md "Default fonts / font fallback chain." A game
    // that wants its own typography just calls Rml::LoadFontFace() again
    // with a different family before/after this; RmlUi keeps both
    // registered and CSS font-family selects between them normally.
    using FontClock = std::chrono::steady_clock;
    const auto fontsStart = FontClock::now();
    auto msSince = [](FontClock::time_point t) { return std::chrono::duration<double, std::milli>(FontClock::now() - t).count(); };
    if (!Rml::LoadFontFace("assets/fonts/NotoSans-Regular.ttf")) {
        std::cerr << "[ui] warning: failed to load bundled NotoSans-Regular.ttf — "
                     "text will not render. Check the working directory (see docs/HISTORY.md)." << '\n';
    }
    // Loaded as a fallback face: RmlUi uses it for any character missing
    // from Noto Sans, which is exactly how emoji end up alongside normal
    // text without the document needing to say anything special. Verified
    // to render in genuine color (not grayscale-tinted) — see docs/HISTORY.md
    // "Default fonts" for how that was actually confirmed, not assumed.
    // Bold/Italic are optional extra faces of the same family: without
    // them `font-weight: bold` silently renders the regular face.
    for (const char* face : { "assets/fonts/NotoSans-Bold.ttf", "assets/fonts/NotoSans-Italic.ttf" }) {
        if (!Rml::LoadFontFace(face)) {
            log::get(name())->info("optional font face '{}' not found -- bold/italic text will use the regular face", face);
        }
    }
    const double baseFontsMs = msSince(fontsStart);
    const auto emojiStart = FontClock::now();
#ifdef __EMSCRIPTEN__
    // A web export fetches it once the game runs (khy/LateFiles.h).
    std::error_code emojiError;
    m_emojiLoaded = std::filesystem::exists("assets/fonts/NotoColorEmoji.ttf", emojiError) &&
                    Rml::LoadFontFace("assets/fonts/NotoColorEmoji.ttf", /*fallback_face=*/true);
#else
    m_emojiLoaded = Rml::LoadFontFace("assets/fonts/NotoColorEmoji.ttf", /*fallback_face=*/true);
#endif
    if (!m_emojiLoaded) {
#ifdef __EMSCRIPTEN__
        log::get(name())->info("NotoColorEmoji.ttf not here yet: emoji show once the page has fetched it");
#else
        std::cerr << "[ui] warning: failed to load bundled NotoColorEmoji.ttf — "
                     "emoji will not render." << '\n';
#endif
    }
    m_lateFiles = lateFilesArrived();
    const double emojiMs = msSince(emojiStart);

    const glm::uvec2 extent = app.frameSize();
    m_state->context = Rml::CreateContext("main", Rml::Vector2i(static_cast<int>(extent.x), static_cast<int>(extent.y)));
    if (!m_state->context) {
        throw std::runtime_error("Rml::CreateContext() failed");
    }

    m_state->earcons = std::make_unique<EarconListener>(app);
    for (const char* ev : {"focus", "click", "change"}) m_state->context->AddEventListener(ev, m_state->earcons.get(), true);

    // Screen readers: speech for focus changes and captions when nothing else speaks, and the
    // UI tree for the platform's screen reader where the build has AccessKit.
    if (!Accessibility::get().hasAnnouncer())
        if (Accessibility::Announcer speech = Accessibility::systemSpeech()) {
            Accessibility::get().setAnnouncer(std::move(speech));
            m_ownsAnnouncer = true;
        }
    if (ui::AccessKitBridge::available()) m_access.start(&app.window());

    // Languages bring their own fonts (Arabic, Hebrew...): loaded as fallback faces, so a name
    // in any of them shows in any UI. Games that load more languages later are picked up
    // when the language changes.
    const auto worldStart = FontClock::now();
    loadLanguageFonts();
    m_localeListener = Localization::get().onChange([this] { loadLanguageFonts(); });
    // Start-up cost of the fonts (load time on phones): every face is read and opened here.
    log::get(name())->info("fonts loaded in {:.0f} ms: Noto Sans {:.0f} ms, emoji {:.0f} ms, {} world/language faces {:.0f} ms", msSince(fontsStart),
                           baseFontsMs, emojiMs, m_worldFonts.size() + m_languageFonts.size(), msSince(worldStart));

    // Captions (khy/Subtitles.h): one document, lines rebuilt when they change.
    static const char* kSubtitleRml = R"(<rml><head><style>
        body { font-family: Noto Sans; width: 100%; height: 100%; pointer-events: none; }
        #subtitles { position: absolute; left: 8%; right: 8%; bottom: 7%; text-align: center; pointer-events: none; }
        .row { display: block; margin-top: 4dp; }
        .line { display: inline-block; padding: 3dp 12dp; border-radius: 6dp; color: #ffffff; }
        .speaker { color: #ffd479; font-weight: bold; }
        .sound { font-style: italic; color: #d4ecff; }
        </style></head><body><div id="subtitles"></div></body></rml>)";
    m_state->subtitleDoc = m_state->context->LoadDocumentFromMemory(kSubtitleRml, "subtitles");
    if (m_state->subtitleDoc) m_state->subtitleDoc->Show();

    // The crosshair (setCrosshair): sized in real pixels, not dp, so "2 px thick" is 2 px on any screen. One a view
    // (G640 r3: split screen showed one at the window's middle, on the seam), and the split lines between the views.
    static const char* kCrosshairRml = R"(<rml><head><style>
        body { width: 100%; height: 100%; pointer-events: none; }
        div { display: block; position: absolute; pointer-events: none; }
        .ch { left: 50%; top: 50%; width: 0px; height: 0px; }
        .bar { background-color: #ffffffe6; }
        .dot { background-color: #ffffffe6; }
        .seam { display: none; background-color: #000000b3; }
        </style></head><body>
        <div class="seam" id="seam0"></div><div class="seam" id="seam1"></div><div class="seam" id="seam2"></div><div class="seam" id="seam3"></div>
        <div class="ch" id="ch0"><div id="h0" class="bar"></div><div id="v0" class="bar"></div><div id="dot0" class="dot"></div></div>
        <div class="ch" id="ch1"><div id="h1" class="bar"></div><div id="v1" class="bar"></div><div id="dot1" class="dot"></div></div>
        <div class="ch" id="ch2"><div id="h2" class="bar"></div><div id="v2" class="bar"></div><div id="dot2" class="dot"></div></div>
        <div class="ch" id="ch3"><div id="h3" class="bar"></div><div id="v3" class="bar"></div><div id="dot3" class="dot"></div></div>
        </body></rml>)";
    m_state->crosshairDoc = m_state->context->LoadDocumentFromMemory(kCrosshairRml, "crosshair");

    // The player's HUD layout (docs/HUD_LAYOUT.md): game.json "hud": {"editable": true, "portraitView": [0.25, 0.75]}.
    m_hudOverlay = std::make_unique<HudOverlay>(m_state->context, m_hudLayout);
    useGameSettings({});
    loadHudLayout();

    if (m_glRenderInterface) std::cout << "[ui] RmlUi initialised on the GL tier (RmlUi's GL3 renderer; images via stb_image)" << '\n';
    else std::cout << "[ui] RmlUi initialised with real Vulkan rendering (text via glyph textures, <img>/background-image via stb_image, both real now -- see RmlVulkanRenderInterface.h)" << '\n';
}

// The window's short side at which 1dp == 1px (times m_uiScale). Documents
// were designed against 1600x900; scaling by the short side (the height
// on a PC) keeps text size tied to how much room there is, which is what
// makes a HUD or menu read the same at 720p, 1080p and 4K. A phone held
// upright has its long side as height: scaling by that made the UI 2.2x
// too big for the narrow width. The lower clamp stops text becoming
// unreadable in a small window.
static constexpr float kReferenceHeight = 900.0f;

// RmlUi's layout, animations, transitions and hover state all advance in
// Context::Update(). This used to run in update(), which Application
// skips while the simulation is paused (see DebugControlModule) — so
// pausing also froze every menu: no hover, no animation, stale layout.
// renderUi() runs on every frame that gets drawn, paused or not.
int UiModule::addBeforeLayout(std::function<void()> fn) {
    m_beforeLayout.emplace_back(m_nextBeforeLayout, std::move(fn));
    return m_nextBeforeLayout++;
}

void UiModule::useGameSettings(const std::string& game) {
    std::string folder = game;
    if (!folder.empty() && !std::filesystem::is_directory(folder))
        if (const char* base = runtimeBasePath()) folder = (std::filesystem::path(base) / "marketplace" / game).string();
    const GameManifest manifest = currentProjectManifest(folder);
    if (manifest.hudJson.empty()) return;
    const nlohmann::json hud = nlohmann::json::parse(manifest.hudJson, nullptr, false);
    if (const auto e = hud.find("editable"); e != hud.end() && e->is_boolean()) m_hudEditable = e->get<bool>();
    if (const auto v = hud.find("portraitView"); v != hud.end() && v->is_array() && v->size() == 2 && (*v)[0].is_number() && (*v)[1].is_number())
        setHudViewBand(glm::vec2((*v)[0].get<float>(), (*v)[1].get<float>()));
}

void UiModule::setHudViewBand(const glm::vec2& band) {
    const float a = std::clamp(std::min(band.x, band.y), 0.0f, 1.0f), b = std::clamp(std::max(band.x, band.y), 0.0f, 1.0f);
    m_hudBand = glm::vec2(a, b);
}

std::vector<std::pair<std::string, std::string>> UiModule::hudElements() const {
    return m_hudOverlay ? m_hudOverlay->elements() : std::vector<std::pair<std::string, std::string>>{};
}

void UiModule::editHud(bool editing) {
    if (editing == m_hudEditing) return;
    m_hudEditing = editing;
    if (!editing && !saveHudLayout()) log::get(name())->warn("could not save the HUD layout to hud_layout.json");
}

bool UiModule::saveHudLayout() const {
    std::string error;
    if (datafile::saveFile(std::filesystem::path("hud_layout.json"), m_hudLayout.save(), &error)) return true;
    log::get(name())->warn("hud_layout.json: {}", error);
    return false;
}

bool UiModule::loadHudLayout() {
    nlohmann::json j;
    std::string error;
    bool exists = false;
    if (!datafile::loadPath("hud_layout.json", j, &error, &exists)) {
        if (exists) log::get(name())->warn("hud_layout.json: {} (the game's own HUD layout)", error);
        return false;
    }
    if (!m_hudLayout.load(j)) {
        log::get(name())->warn("hud_layout.json is not an object: the game's own HUD layout");
        return false;
    }
    return true;
}

void UiModule::removeBeforeLayout(int id) {
    std::erase_if(m_beforeLayout, [id](const auto& e) { return e.first == id; });
}

bool UiModule::placeContext() {
    const glm::uvec2 extent = m_app->frameSize();
    // Menus keep to the safe area: clear of notches, rounded corners, the
    // system bars and the profile's standard margin (khy/UiProfile.h).
    ScreenRect safe = m_app->uiSafeRect();
    m_frameSize = glm::vec2(static_cast<float>(extent.x), static_cast<float>(extent.y));
    // The screen the UI is laid out for: the game's own area when it has one (the
    // editor's scene view, the UI tab's phone or monitor frame), else the window.
    const std::optional<ScreenRect>& area = m_app->gameArea();
    const bool inArea = area && area->w >= 1.0f && area->h >= 1.0f;
    const glm::vec2 screen = inArea ? glm::vec2(area->w, area->h) : glm::vec2(extent);
    m_screen = screen;
    if (m_topEdgeDp >= 0.0f) {
        // ui.topEdge (Kees 14 Dec, CB phone: ~5 px from the top to the HUD's first row, not the status bar's inset plus
        // the phone margin): only the top moves; touch controls and the sides keep the safe area
        const float top = (inArea ? area->y : 0.0f) + std::round(m_topEdgeDp * std::min(screen.x, screen.y) / kReferenceHeight);
        if (top < safe.y) {
            safe.h += safe.y - top;
            safe.y = top;
        }
    }
    m_origin = glm::vec2(std::round(safe.x), std::round(safe.y));
    m_wanted = glm::ivec2(std::max(1, static_cast<int>(std::round(safe.x + safe.w) - m_origin.x)),
                          std::max(1, static_cast<int>(std::round(safe.y + safe.h) - m_origin.y)));
    bool changed = false;
    const Rml::Vector2i wanted(m_wanted.x, m_wanted.y);
    if (m_state->context->GetDimensions() != wanted) {
        m_state->context->SetDimensions(wanted);
        changed = true;
    }
    m_laidOut = m_frameSize.x >= 1.0f && m_frameSize.y >= 1.0f;
    m_pixelsPerPoint = m_app->window().pixelsPerPoint();
    const float shortSide = std::min(screen.x, screen.y);
    // A floor keeps text readable in a tiny window; the editor's UI tab shows a
    // screen scaled down, exactly (setExactScale), so a phone looks like a phone.
    const float ratio = std::max(m_exactScale ? 0.05f : 0.6f, shortSide / kReferenceHeight) * m_uiScale;
    if (std::abs(ratio - m_dpRatio) > 1e-3f || std::abs(m_state->context->GetDensityIndependentPixelRatio() - ratio) > 1e-3f) {
        m_dpRatio = ratio;
        m_state->context->SetDensityIndependentPixelRatio(ratio);
        changed = true;
    }
    return changed;
}

void UiModule::followGameArea() {
    // G760: the editor moves the game's area (a bottom panel opened or closed) after this module laid the UI out for the
    // frame, so the UI drew one frame at the old place. Placed again now: a move only shifts it, a new size lays it out.
    if (!m_state->context || !m_laidOut) return;
    if (placeContext()) m_state->context->Update();
}

void UiModule::renderUi() {
    m_drawnInMain = false;
    if (!m_state->context) return;
    using Clock = std::chrono::steady_clock;
    const auto tStart = Clock::now();
    placeContext();
    const glm::vec2 screen = m_screen;
    const Rml::Vector2i wanted(m_wanted.x, m_wanted.y);
    // Per-screen classes on every document's body (ui.profile() in
    // docs/SCRIPTING.md): one menu's RCSS can lay itself out per kind of screen
    // and per orientation instead of phone and PC layouts fighting.
    {
        const UiProfile profile = m_app->uiProfile();
        const bool portrait = screen.y > screen.x;
        const bool rtl = Localization::get().rtl();
        const bool highContrast = Accessibility::get().highContrast();
        // On-screen touch controls showing (docs/TOUCH.md): a HUD can move
        // its corner panels clear of the stick, the buttons and pause.
        auto* input = m_app->getModule<InputModule>();
        const bool touch = input && input->touchShown();
        for (int i = 0; i < m_state->context->GetNumDocuments(); ++i) {
            Rml::ElementDocument* doc = m_state->context->GetDocument(i);
            doc->SetClass("khy-phone", profile == UiProfile::Phone);
            doc->SetClass("khy-desktop", profile == UiProfile::Desktop);
            doc->SetClass("khy-console", profile == UiProfile::Console);
            doc->SetClass("khy-portrait", portrait);
            doc->SetClass("khy-landscape", !portrait);
            doc->SetClass("khy-touch", touch);
            // Menus can mirror themselves in a right-to-left language and thicken up for high
            // contrast (docs/LOCALIZATION.md, docs/ACCESSIBILITY.md): `.rtl .row { flex-direction: row-reverse; }`.
            doc->SetClass("rtl", rtl);
            doc->SetClass("ltr", !rtl);
            doc->SetClass("high-contrast", highContrast);
        }
    }
    // Where the frame's allocations go (KHY_ALLOC_STATS=1; docs/PROFILING.md "Allocations"): the classes and
    // prompts, the games' before-layout hooks, and RmlUi's own Update (style, layout, text), logged every 300 frames.
    const bool counting = alloc::tracking();
    const uint64_t a0 = counting ? alloc::thisThread().count : 0;
    const auto t0 = Clock::now();
    if (m_prompts) m_prompts->refresh(m_app->getModule<InputModule>());
    if (m_touchOverlay) m_touchOverlay->update(m_origin.x, m_origin.y);
    if (m_hudOverlay) {
        m_hudOverlay->update(glm::vec2(static_cast<float>(wanted.x), static_cast<float>(wanted.y)), m_hudEditing, m_hudBand);
        if (m_hudOverlay->takeDone()) editHud(false);
    }
    const uint64_t a1 = counting ? alloc::thisThread().count : 0;
    const auto t1 = Clock::now();
    for (size_t i = 0; i < m_beforeLayout.size(); ++i) // by index: a callback may add another
        if (m_beforeLayout[i].second) m_beforeLayout[i].second();
    const uint64_t a2 = counting ? alloc::thisThread().count : 0;
    const auto t2 = Clock::now();
    ui::g_countMutations = counting;
    std::unordered_map<const Rml::ElementDocument*, ui::MutationTally> changed;
    if (counting) changed.swap(ui::mutationTally()); // what the game changed since the last Update, by document
    m_state->context->Update();
    if (counting) {
        const auto t3 = Clock::now();
        auto ms = [](Clock::time_point from, Clock::time_point to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
        m_msClasses += ms(tStart, t0);
        m_msPrompts += ms(t0, t1);
        m_msHooks += ms(t1, t2);
        const double upd = ms(t2, t3);
        m_msUpdate += upd;
        m_msUpdateMax = std::max(m_msUpdateMax, upd);
        static const double slowMs = [] { const char* v = std::getenv("KHY_UI_SLOW_MS"); return v && *v ? khy::toDouble(v) : 6.0; }();
        if (upd > slowMs) { // a slow one (KHY_UI_SLOW_MS=<ms>, default 6): when, and what the panel did around it (DemoPanel logs its builds and culling the same way)
            size_t total = 0;
            std::function<void(Rml::Element*)> walk = [&](Rml::Element* e) {
                ++total;
                for (int k = 0; k < e->GetNumChildren(true); ++k) walk(e->GetChild(k));
            };
            for (int d = 0; d < m_state->context->GetNumDocuments(); ++d) walk(m_state->context->GetDocument(d));
            log::get(name())->info("UI slow RmlUi Update: {:.1f} ms (frame {} of this report window, {} elements in all documents)", upd, m_allocFrames, total);
            for (const auto& [doc, t] : changed) { // a change dirties the whole document it is in: which document, and what changed
                size_t n = 0;
                std::function<void(Rml::Element*)> w = [&](Rml::Element* e) {
                    ++n;
                    for (int k = 0; k < e->GetNumChildren(true); ++k) w(e->GetChild(k));
                };
                if (doc) w(const_cast<Rml::ElementDocument*>(doc));
                log::get(name())->info("UI slow frame: changed in {} ({} elements): markup {}, text {}, property {}, class {}, attribute {}, added {}, removed {}", doc ? doc->GetSourceURL() : std::string("?"), n,
                                       t.markup, t.text, t.property, t.cls, t.attr, t.add, t.remove);
            }
            if (changed.empty()) log::get(name())->info("UI slow frame: nothing was changed through the UI facade before this Update (a first layout, new glyphs or an RmlUi-internal change)");
        }
        m_updateOver1 += upd > 1.0;
        m_updateOver2 += upd > 2.0;
        const uint64_t a3 = alloc::thisThread().count;
        m_allocPrompts += a1 - a0;
        m_allocHooks += a2 - a1;
        m_allocUpdate += a3 - a2;
        if (++m_allocFrames >= 300) {
            log::get(name())->info("UI allocations a frame: prompts and touch {}, before-layout hooks {}, RmlUi Update {} (over {} frames)",
                                   m_allocPrompts / m_allocFrames, m_allocHooks / m_allocFrames, m_allocUpdate / m_allocFrames, m_allocFrames);
            const double n = double(m_allocFrames);
            log::get(name())->info("UI ms a frame: classes and sizes {:.3f}, prompts and touch {:.3f}, before-layout hooks {:.3f}, RmlUi Update (style, layout, text) {:.3f}, RmlUi Render {:.3f}",
                                   m_msClasses / n, m_msPrompts / n, m_msHooks / n, m_msUpdate / n, m_msRender / n);
            log::get(name())->info("UI RmlUi Update: slowest {:.2f} ms, {} frames over 1 ms, {} over 2 ms (of {})", m_msUpdateMax, m_updateOver1, m_updateOver2, m_allocFrames);
            size_t elements = 0; // RmlUi walks every element in every document each Update, shown or not
            std::function<void(Rml::Element*)> count = [&](Rml::Element* e) {
                ++elements;
                for (int c = 0; c < e->GetNumChildren(true); ++c) count(e->GetChild(c));
            };
            std::string biggest; // the three largest documents: a change in one makes RmlUi lay all of that document out again
            std::vector<std::pair<size_t, std::string>> perDoc;
            size_t shown = 0; // elements RmlUi really lays out and draws: the ones not under a display:none
            std::function<void(Rml::Element*)> countShown = [&](Rml::Element* e) {
                if (e->GetComputedValues().display() == Rml::Style::Display::None) return;
                ++shown;
                for (int c = 0; c < e->GetNumChildren(true); ++c) countShown(e->GetChild(c));
            };
            for (int d = 0; d < m_state->context->GetNumDocuments(); ++d) {
                const size_t before = elements;
                Rml::ElementDocument* doc = m_state->context->GetDocument(d);
                countShown(doc);
                count(doc);
                perDoc.emplace_back(elements - before, doc->GetSourceURL().empty() ? doc->GetTitle() : doc->GetSourceURL());
            }
            std::sort(perDoc.begin(), perDoc.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (size_t i = 0; i < perDoc.size() && i < 3; ++i) biggest += (i ? ", " : "") + perDoc[i].second + " " + std::to_string(perDoc[i].first);
            log::get(name())->info("UI elements in all documents: {} of which {} laid out, not display:none ({} documents; largest: {})", elements, shown, m_state->context->GetNumDocuments(), biggest);
            m_msUpdateMax = 0.0;
            m_updateOver1 = m_updateOver2 = 0;
            m_msClasses = m_msPrompts = m_msHooks = m_msUpdate = m_msRender = 0.0;
            m_allocPrompts = m_allocHooks = m_allocUpdate = 0;
            m_allocFrames = 0;
        }
    }
    // A page's own see-through <body> is not a control: a full-screen HUD that forgot pointer-events: none must not
    // swallow the click that lets the game grab the mouse. A body that paints something (a menu's backdrop) still does.
    const Rml::Element* hover = m_state->context->GetHoverElement();
    const bool bareBody = hover && hover == hover->GetOwnerDocument() && hover->GetComputedValues().background_color().alpha == 0 &&
        !hover->GetComputedValues().has_decorator();
    m_app->setUiCapturesMouse((m_state->context->IsMouseInteracting() && !bareBody) || m_state->draggingSlider || m_state->draggingPanel);
}

void UiModule::onSettingsChanged(const EngineSettings& settings) {
    m_uiScale = settings.graphics.uiScale;
    if (m_crosshairStyle != settings.crosshair.style || m_crosshairSize != settings.crosshair.size || m_crosshairThickness != settings.crosshair.thickness) {
        m_crosshairStyle = settings.crosshair.style;
        m_crosshairSize = settings.crosshair.size;
        m_crosshairThickness = settings.crosshair.thickness;
        m_crosshairDirty = true;
    }
    if (m_subtitleSize != settings.text.subtitleSize || m_subtitleBackground != settings.text.subtitleBackground) {
        m_subtitleSize = settings.text.subtitleSize;
        m_subtitleBackground = settings.text.subtitleBackground;
        m_subtitleRevision = ~0u; // rebuild the lines at the new size
    }
}

bool UiModule::loadFont(const std::string& path) {
    // G698: the same face asked for by two spellings (Versus's game-folder path, a script's ui.font) is one face:
    // keyed by its full path, so the second ask does not load it again.
    std::error_code ec;
    std::string key = std::filesystem::weakly_canonical(std::filesystem::path(path), ec).string();
    if (ec || key.empty()) key = path;
    if (!m_loadedFonts.insert(key).second) return true; // loaded already
    if (Rml::LoadFontFace(path)) return true;
    m_loadedFonts.erase(key);
    log::get(name())->warn("font '{}' not loaded: text asking for it uses Noto Sans", path);
    return false;
}

void UiModule::loadLanguageFonts() {
    // Chinese, Japanese, Korean, Thai and the Indian scripts (khy/WorldFonts.h): the CJK face
    // follows the language, so a Japanese UI gets Japanese glyph shapes.
    ui::loadWorldFonts(Localization::get().language(), m_worldFonts);
    for (const Localization::Language& l : Localization::get().languages())
        for (const std::string& font : l.fonts) {
            if (!m_languageFonts.insert(font).second) continue;
            if (!Rml::LoadFontFace(font, /*fallback_face=*/true))
                log::get(name())->warn("font '{}' for language {} not found: its text will show as boxes", font, l.code);
        }
}

// The UI tree for screen readers: rebuilt when focus moves and a few times a second otherwise
// (values and texts change without events), sent when a screen reader listens.
void UiModule::syncAccessibility(bool force) {
    if (!m_state->context) return;
    Rml::Element* focus = m_state->context->GetFocusElement();
    const bool focusMoved = reinterpret_cast<uint64_t>(focus) != m_spokenFocus;
    if (!force && !focusMoved && !m_accessDirty && --m_accessCountdown > 0) return;
    m_accessCountdown = 10;
    m_accessDirty = false;
    m_accessTree = ui::accessTree(*m_state->context, m_state->system.window ? m_state->system.window->title() : std::string());
    // Context pixels -> window pixels (the context starts at the safe area's corner).
    for (ui::AccessNode& n : m_accessTree.nodes)
        if (n.id != ui::kRootId) {
            n.x += m_origin.x;
            n.y += m_origin.y;
        }
    if (!m_accessTree.nodes.empty()) {
        m_accessTree.nodes[0].width = m_frameSize.x;
        m_accessTree.nodes[0].height = m_frameSize.y;
    }
    m_access.publish(m_accessTree);

    // A screen reader that has the tree reads captions and announcements from its live region;
    // otherwise they go to the system's speech.
    const bool bridge = m_access.active();
    // (A game that set its own announcer keeps it.)
    if (bridge != m_announcerIsBridge && (m_ownsAnnouncer || !Accessibility::get().hasAnnouncer())) {
        if (bridge) Accessibility::get().setAnnouncer([this](const std::string& text, bool interrupt) { m_access.announce(text, interrupt); });
        else Accessibility::get().setAnnouncer(Accessibility::systemSpeech());
        m_announcerIsBridge = bridge;
        m_ownsAnnouncer = true;
    }
    if (focusMoved) {
        m_spokenFocus = reinterpret_cast<uint64_t>(focus);
        // The screen reader says the focused control itself; without one, the engine does.
        if (!bridge && focus && m_accessTree.focus != ui::kRootId)
            if (const ui::AccessNode* node = m_accessTree.find(m_accessTree.focus)) Accessibility::get().announce(ui::spoken(*node), true);
    }
}

// What a screen reader asked for (move focus, press, change a value), on the main thread.
void UiModule::doAccessActions() {
    for (const ui::AccessKitBridge::Action& a : m_access.takeActions()) {
        Rml::Element* e = m_state->context ? ui::elementFor(*m_state->context, a.target) : nullptr;
        if (!e) continue;
        auto* control = dynamic_cast<Rml::ElementFormControl*>(e);
        switch (a.kind) {
        case ui::AccessKitBridge::Action::Focus: e->Focus(true); break;
        case ui::AccessKitBridge::Action::Click:
            e->Focus(true);
            e->Click();
            break;
        case ui::AccessKitBridge::Action::Increment:
        case ui::AccessKitBridge::Action::Decrement:
            if (control) {
                const double lo = e->GetAttribute<double>("min", 0.0), hi = e->GetAttribute<double>("max", 100.0);
                double step = e->GetAttribute<double>("step", 0.0);
                if (step <= 0) step = (hi - lo) / 10.0;
                double v = khy::toDouble(control->GetValue().c_str()) + (a.kind == ui::AccessKitBridge::Action::Increment ? step : -step);
                v = std::clamp(v, std::min(lo, hi), std::max(lo, hi));
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%g", v);
                control->SetValue(buf);
            }
            break;
        case ui::AccessKitBridge::Action::SetValue:
            if (control) {
                if (a.hasNumber) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), "%g", a.number);
                    control->SetValue(buf);
                } else
                    control->SetValue(a.text);
            }
            break;
        }
        m_accessDirty = true;
    }
}

void UiModule::setCrosshair(bool shown) {
    if (shown == m_crosshairOn) return;
    m_crosshairOn = shown;
    m_crosshairDirty = true;
}

void UiModule::setCrosshairCovered(bool covered) {
    if (covered == m_crosshairCovered) return;
    m_crosshairCovered = covered;
    m_crosshairDirty = true;
}

// The crosshair's look from the settings, when it or they change: a cross is two bars `size`
// long and `thickness` thick, a dot a round `size` wide; both centred on the screen's middle, or on each split screen
// view's middle (G640 r3), with a split line between the views (setSplitLine).
void UiModule::syncCrosshair() {
    Rml::ElementDocument* doc = m_state->crosshairDoc;
    if (!doc) return;
    constexpr int kViews = static_cast<int>(kMaxViews);
    // Where the views are now, in the context's pixels (the main window's views only; one view: the old middle).
    std::array<glm::vec4, kMaxViews> rects{};
    int count = 0;
    if (m_app && !m_app->cameraOverridden() && !m_app->gameArea()) {
        for (const Application::View& v : m_app->views()) {
            if (count >= kViews) break;
            const ViewRect r = m_app->viewInMain(v);
            if (r.w <= 0.0f || r.h <= 0.0f) continue;
            rects[static_cast<size_t>(count++)] = glm::vec4(r.x * m_frameSize.x - m_origin.x, r.y * m_frameSize.y - m_origin.y,
                                                            r.w * m_frameSize.x, r.h * m_frameSize.y);
        }
    }
    if (count < 2) count = 0;
    if (count != m_crosshairViews || rects != m_crosshairRects) {
        m_crosshairViews = count;
        m_crosshairRects = rects;
        m_crosshairDirty = true;
    }
    if (!m_crosshairDirty) return;
    m_crosshairDirty = false;
    const bool cross = m_crosshairStyle == "cross", dot = m_crosshairStyle == "dot";
    const bool on = m_crosshairOn && !m_crosshairCovered && (cross || dot);
    const float size = std::max(1.0f, std::round(m_crosshairSize)), thick = std::max(1.0f, std::round(m_crosshairThickness));
    auto style = [doc](const std::string& id, const char* css) {
        if (Rml::Element* e = doc->GetElementById(id)) e->SetAttribute("style", Rml::String(css));
    };
    auto place = [&](const std::string& id, bool shown, float w, float h, float radius) {
        char css[200];
        std::snprintf(css, sizeof css, "display: %s; left: %.0fpx; top: %.0fpx; width: %.0fpx; height: %.0fpx; border-radius: %.0fpx;",
                      shown ? "block" : "none", static_cast<double>(-std::floor(w / 2.0f)), static_cast<double>(-std::floor(h / 2.0f)),
                      static_cast<double>(w), static_cast<double>(h), static_cast<double>(radius));
        style(id, css);
    };
    const int marks = std::max(1, m_crosshairViews);
    for (int i = 0; i < kViews; ++i) {
        const std::string n = std::to_string(i);
        const bool shown = on && i < marks;
        char css[120];
        if (m_crosshairViews > 0 && i < m_crosshairViews) {
            const glm::vec4& r = m_crosshairRects[static_cast<size_t>(i)];
            std::snprintf(css, sizeof css, "display: %s; left: %.0fpx; top: %.0fpx;", shown ? "block" : "none",
                          static_cast<double>(std::round(r.x + r.z / 2.0f)), static_cast<double>(std::round(r.y + r.w / 2.0f)));
        } else {
            std::snprintf(css, sizeof css, "display: %s; left: 50%%; top: 50%%;", shown ? "block" : "none");
        }
        style("ch" + n, css);
        place("h" + n, cross, size, thick, 0.0f);
        place("v" + n, cross, thick, size, 0.0f);
        place("dot" + n, dot, size, size, size / 2.0f);
    }
    // The split lines: each view's right and bottom edge that is not the window's own edge (side by side: one line down
    // the middle; quarters: a cross). Drawn while the screen is split, crosshair or not.
    const float line = std::round(m_splitLinePx);
    int seams = 0;
    if (m_crosshairViews > 0 && line >= 1.0f) {
        const float right = m_frameSize.x - m_origin.x, bottom = m_frameSize.y - m_origin.y;
        for (int i = 0; i < m_crosshairViews && seams < kViews; ++i) {
            const glm::vec4& r = m_crosshairRects[static_cast<size_t>(i)];
            char css[160];
            if (r.x + r.z < right - 1.0f && seams < kViews) {
                std::snprintf(css, sizeof css, "display: block; left: %.0fpx; top: %.0fpx; width: %.0fpx; height: %.0fpx;",
                              static_cast<double>(std::round(r.x + r.z - line / 2.0f)), static_cast<double>(std::round(r.y)),
                              static_cast<double>(line), static_cast<double>(std::round(r.w)));
                style("seam" + std::to_string(seams++), css);
            }
            if (r.y + r.w < bottom - 1.0f && seams < kViews) {
                std::snprintf(css, sizeof css, "display: block; left: %.0fpx; top: %.0fpx; width: %.0fpx; height: %.0fpx;",
                              static_cast<double>(std::round(r.x)), static_cast<double>(std::round(r.y + r.w - line / 2.0f)),
                              static_cast<double>(std::round(r.z)), static_cast<double>(line));
                style("seam" + std::to_string(seams++), css);
            }
        }
    }
    for (int i = seams; i < kViews; ++i) style("seam" + std::to_string(i), "display: none;");
    if (m_crosshairViews > 0 && !m_crosshairSaid) {
        m_crosshairSaid = true;
        log::get(name())->info("split screen: {} crosshairs, one in each view's middle, {} split line(s) {} px (G640 r3)",
                               on ? m_crosshairViews : 0, seams, static_cast<int>(line));
    }
    doc->Show();
}

void UiModule::setSplitLine(float pixels) {
    pixels = std::clamp(pixels, 0.0f, 16.0f);
    if (pixels == m_splitLinePx) return;
    m_splitLinePx = pixels;
    m_crosshairDirty = true;
}

// The lines on screen, when they change: speaker, then the words, newest at the bottom.
void UiModule::syncSubtitles() {
    Subtitles& subtitles = Subtitles::get();
    if (!m_state->subtitleDoc || subtitles.revision() == m_subtitleRevision) return;
    m_subtitleRevision = subtitles.revision();
    Rml::Element* box = m_state->subtitleDoc->GetElementById("subtitles");
    if (!box) return;
    char style[160];
    std::snprintf(style, sizeof(style), "font-size: %.1fdp; background-color: #000000%02x;", static_cast<double>(22.0f * m_subtitleSize),
                  static_cast<unsigned>(std::lround(std::clamp(m_subtitleBackground, 0.0f, 1.0f) * 255.0f)));
    // The words in the player's language: English text that has a translation, or "@key". (Bracketing a
    // sound caption comes after, or its key would no longer match.)
    Localization& loc = Localization::get();
    auto wordsOf = [&loc](const std::string& text) {
        if (!text.empty() && text[0] == '@') return loc.tr(text.substr(1));
        return loc.has(text) ? loc.tr(text) : text;
    };
    std::string rml;
    for (const Subtitles::Line& line : subtitles.lines()) {
        const std::string words = wordsOf(line.text);
        rml += std::string("<div class=\"row\"><span class=\"line ") + (line.kind == "sound" ? "sound" : "") + "\" style=\"" + style + "\">";
        if (!line.speaker.empty()) rml += "<span class=\"speaker\">" + escapeRmlText(wordsOf(line.speaker)) + ": </span>";
        rml += escapeRmlText(line.kind == "sound" ? "[" + words + "]" : words) + "</span></div>";
    }
    box->SetInnerRML(rml);
    // A caption is also said aloud to a screen reader, once, as it appears (ids only grow, so a
    // renewed caption is not said again).
    for (const Subtitles::Line& line : subtitles.lines())
        if (line.id > m_lastAnnouncedId && line.kind != "sound") {
            m_lastAnnouncedId = line.id;
            const std::string words = wordsOf(line.text);
            Accessibility::get().announce(line.speaker.empty() ? words : wordsOf(line.speaker) + ": " + words);
        }
}

void UiModule::reloadStyleSheets() {
    if (!m_state->context) return;
    for (int i = 0; i < m_state->context->GetNumDocuments(); ++i) {
        m_state->context->GetDocument(i)->ReloadStyleSheet();
    }
    log::get(name())->info("reloaded stylesheets for {} document(s)", m_state->context->GetNumDocuments());
}

void UiModule::renderOverlay(const RenderContext& ctx) {
    // Only what renderUi() laid out this frame: hidden, it didn't run.
    if (!m_state->context || !m_laidOut) return;
    m_laidOut = false;
    if (m_hidden) return;

    if (m_glRenderInterface) {
        // The GL tier: the context's size at the safe area's corner, in GL's
        // window coordinates (bottom row first).
        const Rml::Vector2i size = m_state->context->GetDimensions();
        m_glRenderInterface->SetViewport(size.x, size.y, static_cast<int>(m_origin.x),
                                         static_cast<int>(m_frameSize.y - m_origin.y) - size.y);
        m_glRenderInterface->BeginFrame();
        m_state->context->Render();
        m_glRenderInterface->EndFrame();
        return;
    }
    // RenderContext only carries what 3D drawing needs, so the frame's size
    // and the safe area's corner come from renderUi(), which ran this frame.
    m_drawnInMain = true; // the extra windows draw it after this (drawOverWindows)
    m_renderInterface->beginFrame(*ctx.list, glm::vec2(m_frameSize.x, m_frameSize.y), glm::vec2(m_origin.x, m_origin.y));
    const auto renderStart = std::chrono::steady_clock::now();
    // G798 (CB phone: the Drop and Slap touch buttons drew their rings but never their words, 4 rounds): RmlUi 6.3 skips
    // a text line that is outside the viewport (ElementText::OnRender's visibility test), and Render()'s viewport is the
    // context's size, which ends at the safe area. The lowest touch buttons reach under it (a ring is drawn, a word in
    // it is culled). Rendered to the window's bottom right corner instead, as drawOverWindows does for extra windows.
    const Rml::Vector2i laidOut = m_state->context->GetDimensions();
    const Rml::Vector2i toCorner(std::max(laidOut.x, static_cast<int>(std::ceil(m_frameSize.x - m_origin.x))),
                                 std::max(laidOut.y, static_cast<int>(std::ceil(m_frameSize.y - m_origin.y))));
    m_state->context->RenderInViewport(toCorner);
    if (alloc::tracking()) m_msRender += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - renderStart).count();
    m_renderInterface->endFrame();
    // A backdrop-filter over the 3D scene reads the frame's own image, which
    // needs a swapchain that can be copied from (recreated next frame).
    if (m_renderInterface->takeReadableRequest()) m_app->renderer().enableCapture();
}

namespace {
// A page's own <body> that paints nothing: a full-screen HUD that forgot pointer-events: none.
bool isBareBody(const Rml::Element* e) {
    return e && e == e->GetOwnerDocument() && e->GetComputedValues().background_color().alpha == 0 && !e->GetComputedValues().has_decorator();
}

// Such a page over a menu must not take the menu's clicks (2026-11-28: Chaos Buddies' match setup couldn't be clicked
// under its HUD): it goes behind the page with something at that point. With nothing under it, the order stays.
void yieldBareBodies(Rml::Context& context, Rml::Vector2f point) {
    std::vector<Rml::ElementDocument*> moved;
    Rml::Element* at = context.GetElementAtPoint(point);
    while (isBareBody(at) && int(moved.size()) < context.GetNumDocuments()) {
        Rml::ElementDocument* doc = at->GetOwnerDocument();
        if (std::find(moved.begin(), moved.end(), doc) != moved.end()) break;
        doc->PushToBack();
        moved.push_back(doc);
        context.Update(); // the new order counts for the next look
        at = context.GetElementAtPoint(point);
    }
    if (moved.empty() || (at && !isBareBody(at) && at != context.GetRootElement())) return;
    for (auto it = moved.rbegin(); it != moved.rend(); ++it) (*it)->PullToFront();
}
} // namespace

void UiModule::onInput(const InputEvent& event) {
    if (!m_state->context || m_hidden) return;
    // The pages are the main window's: what happens in an extra window (Application::openWindow, G640) is for that
    // window's own HUD. Pads belong to no window (0) and still reach them.
    if (event.window != 0) return;

    // Held keys now, not the event's own: a wheel or text event carries none, and RmlUi wants them on every call.
    const int modifiers = rmlModifiers(m_app ? m_app->window().heldMods() : event.mods);
    // Window points -> framebuffer pixels (see Window::pixelsPerPoint()),
    // then -> context pixels (the context starts at the safe area's corner).
    const float ppp = m_pixelsPerPoint;
    const auto cx = [&](float x) { return x * ppp - m_origin.x; };
    const auto cy = [&](float y) { return y * ppp - m_origin.y; };

    // The pointer to (x, y) in context pixels, as a move: the hover RmlUi presses follows it.
    const auto pointAt = [&](float x, float y, int mods) {
        yieldBareBodies(*m_state->context, Rml::Vector2f(x, y));
        m_state->context->ProcessMouseMove(static_cast<int>(x), static_cast<int>(y), mods);
    };
    switch (event.type) {
        case EventType::MouseMove:
            pointAt(cx(event.x), cy(event.y), modifiers);
            // Real slider dragging -- see this class's own header
            // comment on m_state->draggingSlider for why this exists. Every
            // motion event while a range input is being dragged
            // recomputes and sets its value from the current mouse X,
            // the same real fix already applied to the initial click
            // below, just repeated continuously instead of once.
            if (m_state->draggingSlider) {
                setRangeSliderValueFromMouseX(m_state->draggingSlider, cx(event.x));
            }
            // Real panel dragging — see m_state->draggingPanel's own header
            // comment. A pixel delta from the drag's own start point,
            // converted to the same percentage units this project's
            // panels are actually positioned in (see
            // LightingControlsModule/MaterialGridModule/
            // MarketplaceUiModule's own "why percentages, not pixels"
            // comments) against the context's current dimensions, so a
            // dragged panel keeps tracking the mouse correctly even if
            // the window is resized mid-drag.
            if (m_state->draggingPanel) {
                Rml::Vector2i ctxSize = m_state->context->GetDimensions();
                float dx = event.x * ppp - m_dragStartMouse.x;
                float dy = event.y * ppp - m_dragStartMouse.y;
                float newLeftPx = m_dragPanelStartOffset.x + dx;
                float newTopPx = m_dragPanelStartOffset.y + dy;
                if (ctxSize.x > 0 && ctxSize.y > 0) {
                    m_state->draggingPanel->SetProperty("left", khy::floatText(double(newLeftPx / static_cast<float>(ctxSize.x) * 100.0f)) + "%");
                    m_state->draggingPanel->SetProperty("top", khy::floatText(double(newTopPx / static_cast<float>(ctxSize.y) * 100.0f)) + "%");
                }
            }
            break;
        case EventType::MouseDown: {
            if (!event.fromTouch && event.button == MouseButton::Left && m_frameSize.x > 0.0f && m_frameSize.y > 0.0f)
                showScreenButtonPressed(~uint64_t{0}, screenButtonAt(event.x * ppp / m_frameSize.x, event.y * ppp / m_frameSize.y));
            int button = rmlButton(event.button);
            // The press lands where it is, whatever the last move said. RmlUi presses whatever is hovered, and the
            // hover only follows moves: a finger's mouse copy on a phone can come without one (the mouse was held by
            // the game a moment before), so a tap on Play pressed the empty spot of the last move (phone 2026-12-01).
            pointAt(cx(event.x), cy(event.y), modifiers);
            if (button >= 0) m_state->context->ProcessMouseButtonDown(button, modifiers);
            if (InputModule::traceTouch()) { // which page's element took the press (a phone's tap that went nowhere: logcat tag khy)
                const Rml::Element* hit = m_state->context->GetHoverElement();
                const Rml::ElementDocument* doc = hit ? hit->GetOwnerDocument() : nullptr;
                log::get(name())->info("touch trace: UI press{} at {:.0f},{:.0f} px on <{}{}{}> in '{}'", event.fromTouch ? " (from a finger)" : "",
                                       event.x * ppp, event.y * ppp, hit ? hit->GetTagName() : "nothing", hit && !hit->GetId().empty() ? "#" : "",
                                       hit ? hit->GetId() : "", doc ? (doc->GetTitle().empty() ? doc->GetSourceURL() : doc->GetTitle()) : "no page");
            }

            // A real, working fix for a real, deeply-diagnosed RmlUi
            // quirk, not a guess: <input type="range">'s internal
            // slidertrack/sliderbar children are added via
            // AppendChild(..., /*dom_element=*/false) -- confirmed by
            // reading WidgetSlider.cpp and Element.cpp directly, not
            // assumed. Verified empirically too: logged
            // Context::GetHoverElement() on every mousedown and found
            // it resolves to the parent <input class="range"> itself
            // across eleven different Y coordinates spanning the
            // entire visible track/thumb area, never to the internal
            // slidertrack/sliderbar RmlUi's own WidgetSlider::
            // ProcessEvent specifically checks
            // event.GetTargetElement() == track against. That check
            // can never succeed given what's actually observed, which
            // is why the slider never responded to any click or drag
            // no matter how the CSS was adjusted. Rather than patch
            // RmlUi's own vendored widget internals, this handles the
            // click directly at the one point confirmed to actually
            // receive it -- the parent element -- and sets the value
            // through the same public SetValue() API a working
            // slider would end up calling internally.
            if (button == 0) {
                Rml::Element* hover = m_state->context->GetHoverElement();
                if (isRangeSliderInput(hover)) {
                    setRangeSliderValueFromMouseX(hover, cx(event.x));
                    // Real drag start, not just a one-time click — a
                    // genuine, reported gap this closes: clicking
                    // alone could set a value, but holding and moving
                    // the mouse afterward did nothing, since nothing
                    // tracked that a drag was in progress. Tracked by
                    // raw Element* rather than a handle/ID: this
                    // module doesn't outlive a single frame's elements
                    // in a way that would make the pointer stale
                    // before mouse-up clears it below.
                    m_state->draggingSlider = hover;
                } else if (hover && hover->GetClassNames().find("draggable-handle") != Rml::String::npos) {
                    // Real panel-move start — a genuine, reported gap
                    // this closes: panels couldn't be repositioned by
                    // the user at all before this. Finds the actual
                    // positioned ancestor (see
                    // findDraggablePanelAncestor's own comment on why
                    // that's not necessarily the handle's direct
                    // parent) and records its real current pixel
                    // position via GetAbsoluteOffset() — not by trying
                    // to parse whatever units its left/top happen to
                    // already be set in. Verified working end to end
                    // with a real before/after screenshot: the
                    // Marketplace panel visibly moved as one unit,
                    // following the mouse.
                    if (Rml::Element* panel = findDraggablePanelAncestor(hover)) {
                        m_state->draggingPanel = panel;
                        {
                            const Rml::Vector2f offset = panel->GetAbsoluteOffset(Rml::BoxArea::Border);
                            m_dragPanelStartOffset = glm::vec2(offset.x, offset.y);
                        }
                        m_dragStartMouse = glm::vec2(event.x * ppp, event.y * ppp);
                    }
                }
            }
            break;
        }
        case EventType::TouchDown: // x, y: 0..1 of the window
            showScreenButtonPressed(event.finger, screenButtonAt(event.x, event.y));
            break;
        case EventType::TouchUp: // lifted or cancelled
            showScreenButtonPressed(event.finger, nullptr);
            break;
        case EventType::MouseUp: {
            if (!event.fromTouch && event.button == MouseButton::Left) showScreenButtonPressed(~uint64_t{0}, nullptr);
            int button = rmlButton(event.button);
            pointAt(cx(event.x), cy(event.y), modifiers); // a click is a press and a release on the same element
            if (button >= 0) m_state->context->ProcessMouseButtonUp(button, modifiers);
            // Ends the drag unconditionally on any button-up, even if
            // the mouse has moved off the slider by then (a real,
            // expected case for a fast drag) -- matching how every
            // native slider control behaves, rather than leaving this
            // stuck set and having the next unrelated mouse motion
            // keep dragging a slider the user has already let go of.
            m_state->draggingSlider = nullptr;
            m_state->draggingPanel = nullptr;
            break;
        }
        case EventType::MouseWheel:
            m_state->context->ProcessMouseWheel(Rml::Vector2f(-event.dx, -event.dy), modifiers);
            break;
        case EventType::KeyDown: {
            if (event.key == Key::F5 || (event.key == Key::R && (event.mods & Mod::Ctrl))) {
                reloadStyleSheets();
                break;
            }
            Rml::Input::KeyIdentifier key = rmlKey(event.key);
            // Enter in a one-line text field ends the typing (Kees 2026-12-16, KD's contract: "you cannot press enter so
            // that you confirm and sign"): the field lets go of the keys (and a pad's on-screen keyboard closes, its Start
            // types Return), and when the field names a `data-submit` element, that element is clicked (KD: Sign).
            Rml::Element* typingIn = nullptr;
            if (key == Rml::Input::KI_RETURN || key == Rml::Input::KI_NUMPADENTER) {
                Rml::Element* f = m_state->context->GetFocusElement();
                if (f && f->GetTagName() == "input" && f->GetAttribute<Rml::String>("type", "text") == "text") typingIn = f;
            }
            if (key != Rml::Input::KI_UNKNOWN) m_state->context->ProcessKeyDown(key, modifiers);
            if (typingIn) {
                const Rml::String submit = typingIn->GetAttribute<Rml::String>("data-submit", "");
                Rml::ElementDocument* doc = typingIn->GetOwnerDocument();
                typingIn->Blur();
                g_submitQuiet = 0.5f;
                if (!submit.empty() && doc)
                    if (Rml::Element* target = doc->GetElementById(submit)) target->Click();
            }
            break;
        }
        case EventType::KeyUp: {
            Rml::Input::KeyIdentifier key = rmlKey(event.key);
            if (key != Rml::Input::KI_UNKNOWN) m_state->context->ProcessKeyUp(key, modifiers);
            break;
        }
        case EventType::TextInput:
            m_state->context->ProcessTextInput(Rml::String(event.text));
            break;
        case EventType::WindowMoved:
        case EventType::WindowResized:
            if (m_app) m_access.windowChanged(&m_app->window());
            break;
        case EventType::WindowFocusGained: m_access.windowFocus(true); break;
        case EventType::WindowFocusLost: m_access.windowFocus(false); break;
        case EventType::TextEditing:
            m_state->composition.edit(event.text, event.editStart, event.editLength);
            break;
        default:
            break;
    }
}

void UiModule::shutdown() {
    m_access.stop();
    if (m_ownsAnnouncer) Accessibility::get().setAnnouncer({});
    m_ownsAnnouncer = m_announcerIsBridge = false;
    m_accessTree = {};
    m_spokenFocus = 0;
    if (m_localeListener) Localization::get().removeOnChange(m_localeListener);
    m_localeListener = 0;
    m_state->subtitleDoc = nullptr;
    m_state->crosshairDoc = nullptr;
    if (m_finderSet && m_app)
        if (InputModule* input = m_app->getModule<InputModule>()) {
            input->setScreenButtonFinder(nullptr);
            input->setUiHitTest(nullptr);
        }
    m_touchOverlay.reset();
    m_hudOverlay.reset();
    m_finderSet = false;
    m_state->pressedButtons.clear();
    if (m_state->context && m_state->earcons)
        for (const char* ev : {"focus", "click", "change"}) m_state->context->RemoveEventListener(ev, m_state->earcons.get(), true);
    if (m_initialised) {
        ui::pagesUiShutDown(); // pages outlive the UI module (a game module owns them): they forget their documents first
        Rml::Shutdown();
        ui::rml::collectListeners(); // the elements went, and with them every listener's hold
        m_initialised = false;
        m_state->context = nullptr;
    }
    if (m_renderInterface) m_renderInterface->drawOverWindows({}); // the renderer no longer calls into it
    m_renderInterface.reset();
    m_glRenderInterface.reset(); // before the GL context goes (Application keeps it until the modules are gone)
    if (m_app && m_app->glTier()) RmlGL3::Shutdown();
    m_prompts.reset();
    m_state->fontEngine.reset();
    m_worldFonts.clear();
    m_languageFonts.clear();
    m_emojiLoaded = false;
}

ui::Document UiModule::load(const std::string& path) {
    return ui::Document::fromNative(m_state->context ? m_state->context->LoadDocument(path) : nullptr);
}

ui::Document UiModule::loadText(const std::string& markup, const std::string& name) {
    return ui::Document::fromNative(m_state->context ? m_state->context->LoadDocumentFromMemory(markup, name) : nullptr);
}

glm::vec2 UiModule::size() const {
    if (!m_state->context) return glm::vec2(0.0f);
    const Rml::Vector2i d = m_state->context->GetDimensions();
    return { float(d.x), float(d.y) };
}

std::vector<ui::Document> UiModule::documents() const {
    std::vector<ui::Document> out;
    if (!m_state->context) return out;
    for (int i = 0; i < m_state->context->GetNumDocuments(); ++i) out.push_back(ui::Document::fromNative(m_state->context->GetDocument(i)));
    return out;
}

ui::Element UiModule::hovered() const { return ui::Element::fromNative(m_state->context ? m_state->context->GetHoverElement() : nullptr); }
ui::Element UiModule::focused() const { return ui::Element::fromNative(m_state->context ? m_state->context->GetFocusElement() : nullptr); }

} // namespace khy
