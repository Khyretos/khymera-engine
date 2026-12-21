#include "khy/VirtualKeyboard.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace khy {

namespace {
using K = VirtualKeyboard::KeyDef;
using Kd = VirtualKeyboard::Kind;

K ch(const char* label, Key key, const char* shifted = "") {
    K k;
    k.label = label;
    k.shifted = shifted;
    k.key = key;
    return k;
}
K special(const char* label, Key key, float width = 1.0f, bool repeats = false) {
    K k;
    k.label = label;
    k.key = key;
    k.kind = Kd::Key;
    k.width = width;
    k.repeats = repeats;
    return k;
}
K mod(const char* label, Kd kind, Key key, float width = 1.5f) {
    K k;
    k.label = label;
    k.kind = kind;
    k.key = key;
    k.width = width;
    return k;
}
K layerKey(const char* label, VirtualKeyboard::Layer to, float width = 1.5f) {
    K k;
    k.label = label;
    k.kind = Kd::Layer;
    k.target = to;
    k.width = width;
    return k;
}
K space(float width) {
    K k = ch(" ", Key::Space);
    k.label = "space";
    k.shifted = " ";
    k.width = width;
    return k;
}

using Rows = std::vector<std::vector<K>>;

Rows letters() {
    return {
        { ch("1", Key::Num1, "!"), ch("2", Key::Num2, "@"), ch("3", Key::Num3, "#"), ch("4", Key::Num4, "$"), ch("5", Key::Num5, "%"),
          ch("6", Key::Num6, "^"), ch("7", Key::Num7, "&"), ch("8", Key::Num8, "*"), ch("9", Key::Num9, "("), ch("0", Key::Num0, ")"),
          special("<-", Key::Backspace, 1.5f, true) },
        { ch("q", Key::Q), ch("w", Key::W), ch("e", Key::E), ch("r", Key::R), ch("t", Key::T), ch("y", Key::Y), ch("u", Key::U),
          ch("i", Key::I), ch("o", Key::O), ch("p", Key::P) },
        { ch("a", Key::A), ch("s", Key::S), ch("d", Key::D), ch("f", Key::F), ch("g", Key::G), ch("h", Key::H), ch("j", Key::J),
          ch("k", Key::K), ch("l", Key::L), special("Enter", Key::Return, 1.5f) },
        { mod("Shift", Kd::Shift, Key::LeftShift, 1.5f), ch("z", Key::Z), ch("x", Key::X), ch("c", Key::C), ch("v", Key::V), ch("b", Key::B),
          ch("n", Key::N), ch("m", Key::M), ch(",", Key::Comma, "<"), ch(".", Key::Period, ">"), mod("Caps", Kd::Caps, Key::Unknown, 1.5f) },
        { layerKey("123", VirtualKeyboard::Layer::Symbols), layerKey("Game", VirtualKeyboard::Layer::Game), space(5.0f), ch("-", Key::Minus, "_"),
          ch("/", Key::Slash, "?"), special("Esc", Key::Escape, 1.0f) },
    };
}

Rows symbols() {
    return {
        { ch("1", Key::Num1), ch("2", Key::Num2), ch("3", Key::Num3), ch("4", Key::Num4), ch("5", Key::Num5), ch("6", Key::Num6),
          ch("7", Key::Num7), ch("8", Key::Num8), ch("9", Key::Num9), ch("0", Key::Num0), special("<-", Key::Backspace, 1.5f, true) },
        { ch("!", Key::Num1), ch("@", Key::Num2), ch("#", Key::Num3), ch("$", Key::Num4), ch("%", Key::Num5), ch("^", Key::Num6),
          ch("&", Key::Num7), ch("*", Key::Num8), ch("(", Key::Num9), ch(")", Key::Num0) },
        { ch("-", Key::Minus), ch("_", Key::Minus), ch("=", Key::Equals), ch("+", Key::Equals), ch("[", Key::LeftBracket),
          ch("]", Key::RightBracket), ch("{", Key::LeftBracket), ch("}", Key::RightBracket), ch("\\", Key::Backslash), special("Enter", Key::Return, 1.5f) },
        { ch(";", Key::Semicolon), ch(":", Key::Semicolon), ch("'", Key::Apostrophe), ch("\"", Key::Apostrophe), ch(",", Key::Comma), ch(".", Key::Period),
          ch("/", Key::Slash), ch("?", Key::Slash), ch("`", Key::Grave), ch("~", Key::Grave) },
        { layerKey("abc", VirtualKeyboard::Layer::Letters), layerKey("Game", VirtualKeyboard::Layer::Game), space(5.0f), special("Esc", Key::Escape) },
    };
}

Rows game() {
    return {
        { special("Esc", Key::Escape), special("F1", Key::F1), special("F2", Key::F2), special("F3", Key::F3), special("F4", Key::F4),
          special("F5", Key::F5), special("F6", Key::F6), special("F7", Key::F7), special("F8", Key::F8), special("F9", Key::F9),
          special("F10", Key::F10), special("F11", Key::F11), special("F12", Key::F12) },
        { special("Tab", Key::Tab, 1.5f), special("Ins", Key::Insert), special("Home", Key::Home), special("PgUp", Key::PageUp),
          special("Del", Key::Delete), special("End", Key::End), special("PgDn", Key::PageDown), special("<-", Key::Backspace, 1.5f, true) },
        { mod("Ctrl", Kd::Ctrl, Key::LeftCtrl), mod("Alt", Kd::Alt, Key::LeftAlt), mod("Shift", Kd::Shift, Key::LeftShift),
          special("Up", Key::Up, 1.5f, true), special("Enter", Key::Return, 1.5f) },
        { special("Left", Key::Left, 1.5f, true), special("Down", Key::Down, 1.5f, true), special("Right", Key::Right, 1.5f, true), space(4.0f) },
        { layerKey("abc", VirtualKeyboard::Layer::Letters), layerKey("123", VirtualKeyboard::Layer::Symbols) },
    };
}

bool isLetter(const K& k) { return k.kind == Kd::Char && k.label.size() == 1 && std::isalpha(static_cast<unsigned char>(k.label[0])); }
} // namespace

VirtualKeyboard::VirtualKeyboard(Sink sink) : m_sink(std::move(sink)) { rebuild(); }
VirtualKeyboard::~VirtualKeyboard() = default;

const char* VirtualKeyboard::layerName(Layer layer) {
    return layer == Layer::Letters ? "letters" : layer == Layer::Symbols ? "symbols" : "game";
}

bool VirtualKeyboard::layerFromName(const std::string& name, Layer* out) {
    for (Layer l : { Layer::Letters, Layer::Symbols, Layer::Game })
        if (name == layerName(l)) {
            *out = l;
            return true;
        }
    return false;
}

void VirtualKeyboard::rebuild() {
    const Rows rows = m_layer == Layer::Letters ? letters() : m_layer == Layer::Symbols ? symbols() : game();
    m_keys.clear();
    m_rowStarts.clear();
    for (const auto& row : rows) {
        m_rowStarts.push_back(m_keys.size());
        m_keys.insert(m_keys.end(), row.begin(), row.end());
    }
    m_focus = std::clamp(m_focus, 0, std::max(0, int(m_keys.size()) - 1));
    ++m_serial;
}

void VirtualKeyboard::setFocus(int index) {
    const int to = std::clamp(index, 0, std::max(0, int(m_keys.size()) - 1));
    if (to == m_focus) return;
    m_focus = to;
    ++m_serial;
}

bool VirtualKeyboard::moveFocus(int dx, int dy) {
    if (m_keys.empty() || (dx == 0 && dy == 0)) return false;
    const auto rowOf = [this](int index) {
        size_t r = 0;
        while (r + 1 < m_rowStarts.size() && m_rowStarts[r + 1] <= size_t(index)) ++r;
        return r;
    };
    const size_t row = rowOf(m_focus);
    const size_t from = m_rowStarts[row], to = row + 1 < m_rowStarts.size() ? m_rowStarts[row + 1] : m_keys.size();
    if (dy == 0) {
        const int n = int(to - from);
        const int at = int(size_t(m_focus) - from);
        setFocus(int(from) + ((at + (dx > 0 ? 1 : -1)) % n + n) % n);
        return true;
    }
    if ((dy < 0 && row == 0) || (dy > 0 && row + 1 >= m_rowStarts.size())) return false;
    // The key of the next row whose middle is nearest the cursor's middle (in the drawn layout's units).
    const std::vector<Box> all = boxes(1000.0f, 300.0f, 6.0f);
    const Box& here = all[size_t(m_focus)];
    const size_t target = dy < 0 ? row - 1 : row + 1;
    const float mid = here.x + here.w * 0.5f;
    int best = -1;
    float bestGap = 1e9f;
    for (const Box& b : all) {
        if (rowOf(b.index) != target) continue;
        const float gap = std::abs(b.x + b.w * 0.5f - mid);
        if (gap < bestGap) {
            bestGap = gap;
            best = b.index;
        }
    }
    if (best < 0) return false;
    setFocus(best);
    return true;
}

void VirtualKeyboard::pressFocus(bool down) {
    if (down) press(kPadPointer, m_focus);
    else release(kPadPointer);
}

void VirtualKeyboard::setLayer(Layer layer) {
    if (layer == m_layer) return;
    for (const Down& d : std::vector<Down>(m_down)) release(d.pointer); // the keys go up; Shift, Ctrl and Alt stay on across layers
    m_layer = layer;
    rebuild();
}

std::vector<VirtualKeyboard::Box> VirtualKeyboard::boxes(float width, float height, float gap) const {
    std::vector<Box> out;
    const size_t rows = m_rowStarts.size();
    if (!rows) return out;
    const float rowH = (height - gap * float(rows - 1)) / float(rows);
    for (size_t r = 0; r < rows; ++r) {
        const size_t from = m_rowStarts[r], to = r + 1 < rows ? m_rowStarts[r + 1] : m_keys.size();
        float units = 0;
        for (size_t i = from; i < to; ++i) units += m_keys[i].width;
        const float unit = (width - gap * float(to - from - 1)) / units;
        float x = 0;
        for (size_t i = from; i < to; ++i) {
            const float w = unit * m_keys[i].width;
            out.push_back({ int(i), x, float(r) * (rowH + gap), w, rowH });
            x += w + gap;
        }
    }
    return out;
}

int VirtualKeyboard::keyAt(float x, float y, float width, float height, float gap) const {
    // The gaps belong to the nearest key: a finger between two keys still hits one (padding of half a gap each side).
    const float half = gap * 0.5f;
    for (const Box& b : boxes(width, height, gap))
        if (x >= b.x - half && x <= b.x + b.w + half && y >= b.y - half && y <= b.y + b.h + half) return b.index;
    return -1;
}

std::string VirtualKeyboard::textOf(const KeyDef& k) const {
    if (k.kind != Kd::Char) return {};
    const bool up = m_shift != Mod::Off || (m_caps && isLetter(k));
    if (!up) return k.label == "space" ? " " : k.label;
    if (!k.shifted.empty()) return k.shifted;
    std::string s = k.label;
    if (isLetter(k)) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::string VirtualKeyboard::labelOf(int index) const {
    if (index < 0 || size_t(index) >= m_keys.size()) return {};
    const KeyDef& k = m_keys[size_t(index)];
    if (k.kind != Kd::Char || k.label == "space") return k.label;
    return textOf(k);
}

bool VirtualKeyboard::held(int index) const {
    return std::any_of(m_down.begin(), m_down.end(), [&](const Down& d) { return d.index == index; });
}

void VirtualKeyboard::emitKey(Key key, bool down) {
    if (key != Key::Unknown && m_sink.key) m_sink.key(key, down);
}

void VirtualKeyboard::setMod(Mod& m, Mod to, Key key) {
    if (m == to) return;
    const bool wasOn = m != Mod::Off, isOn = to != Mod::Off;
    m = to;
    if (wasOn != isOn) emitKey(key, isOn);
    ++m_serial;
}

void VirtualKeyboard::modPress(Mod& m, Key key, bool doubleTapLocks) {
    if (m == Mod::Off) setMod(m, Mod::Once, key);
    else if (m == Mod::Once && doubleTapLocks && m_sinceShiftTap < 0.4) setMod(m, Mod::Locked, key);
    else setMod(m, Mod::Off, key);
}

void VirtualKeyboard::afterKey() {
    // One-shot modifiers are spent by the key that used them, unless a finger still holds the modifier's key down.
    Mod* mods[3] = { &m_shift, &m_ctrl, &m_alt };
    const Key modKeys[3] = { Key::LeftShift, Key::LeftCtrl, Key::LeftAlt };
    for (int i = 0; i < 3; ++i) {
        if (*mods[i] != Mod::Once) continue;
        if (m_hold[i].down) m_hold[i].used = true;
        else setMod(*mods[i], Mod::Off, modKeys[i]);
    }
}

void VirtualKeyboard::press(uint64_t pointer, int index) {
    release(pointer); // sliding onto another key lets go of the first
    if (index < 0 || size_t(index) >= m_keys.size()) return;
    const KeyDef k = m_keys[size_t(index)];
    switch (k.kind) {
    case Kd::Shift:
        modPress(m_shift, Key::LeftShift, true);
        holdMod(0, pointer, m_shift);
        m_sinceShiftTap = 0.0;
        return;
    case Kd::Ctrl:
        modPress(m_ctrl, Key::LeftCtrl, false);
        holdMod(1, pointer, m_ctrl);
        return;
    case Kd::Alt:
        modPress(m_alt, Key::LeftAlt, false);
        holdMod(2, pointer, m_alt);
        return;
    case Kd::Caps:
        m_caps = !m_caps;
        ++m_serial;
        return;
    case Kd::Layer: setLayer(k.target); return;
    case Kd::Char:
    case Kd::Key: break;
    }
    Down d;
    d.pointer = pointer;
    d.index = index;
    d.nextRepeat = 0.4;
    m_down.push_back(d);
    emitKey(k.key, true);
    if (k.kind == Kd::Char && m_ctrl == Mod::Off && m_alt == Mod::Off && m_sink.text) m_sink.text(textOf(k));
}

void VirtualKeyboard::holdMod(int which, uint64_t pointer, Mod now) {
    m_hold[which] = { pointer, now != Mod::Off, false }; // pressed it off again: nothing to hold
}

int VirtualKeyboard::keyHeldBy(uint64_t pointer) const {
    for (const Down& d : m_down)
        if (d.pointer == pointer) return d.index;
    return -1;
}

void VirtualKeyboard::release(uint64_t pointer) {
    // The finger that held a modifier lets go: it is spent if a key was typed meanwhile, else it waits for the next key.
    Mod* mods[3] = { &m_shift, &m_ctrl, &m_alt };
    const Key modKeys[3] = { Key::LeftShift, Key::LeftCtrl, Key::LeftAlt };
    for (int i = 0; i < 3; ++i) {
        ModHold& h = m_hold[i];
        if (!h.down || h.pointer != pointer) continue;
        h.down = false;
        if (h.used && *mods[i] == Mod::Once) setMod(*mods[i], Mod::Off, modKeys[i]);
        h.used = false;
    }
    for (size_t i = 0; i < m_down.size();) {
        if (m_down[i].pointer != pointer) {
            ++i;
            continue;
        }
        const KeyDef k = m_keys[size_t(m_down[i].index)];
        m_down.erase(m_down.begin() + long(i));
        emitKey(k.key, false);
        afterKey();
    }
}

void VirtualKeyboard::pointerDown(uint64_t pointer, float x, float y, float width, float height, float gap) {
    const int index = keyAt(x, y, width, height, gap);
    if (index >= 0) press(pointer, index);
}

bool VirtualKeyboard::tap(Key key, const std::string& text) {
    if (key == Key::Unknown && text.empty()) return false;
    emitKey(key, true);
    if (!text.empty() && m_sink.text) m_sink.text(text);
    m_taps.push_back({ key, 1 }); // released after a frame, so a game polling its keys sees it
    return true;
}

void VirtualKeyboard::type(const std::string& utf8) {
    for (char c : utf8) {
        const std::string s(1, c);
        Key key = Key::Unknown;
        // khy::Key has SDL's numbers: A..Z are 4..29, 1..9 are 30..38, 0 is 39.
        if (std::isalpha(static_cast<unsigned char>(c))) key = Key(int(Key::A) + (std::toupper(static_cast<unsigned char>(c)) - 'A'));
        else if (std::isdigit(static_cast<unsigned char>(c))) key = c == '0' ? Key::Num0 : Key(int(Key::Num1) + (c - '1'));
        else if (c == ' ') key = Key::Space;
        else if (c == '\n') key = Key::Return;
        if (c == '\n') tap(key);
        else tap(key, s);
    }
}

void VirtualKeyboard::tick(double dt) {
    m_sinceShiftTap += dt;
    for (size_t i = 0; i < m_taps.size();) {
        if (--m_taps[i].frames <= 0) {
            emitKey(m_taps[i].key, false);
            m_taps.erase(m_taps.begin() + long(i));
        } else ++i;
    }
    for (Down& d : m_down) {
        d.heldFor += dt;
        const KeyDef& k = m_keys[size_t(d.index)];
        if (!k.repeats || d.heldFor < d.nextRepeat) continue;
        d.nextRepeat = d.heldFor + 0.05;
        emitKey(k.key, true); // a repeat: a new key-down with no key-up between
    }
}

void VirtualKeyboard::releaseAll() {
    const std::vector<Down> down = m_down;
    for (const Down& d : down) release(d.pointer);
    for (const Tap& t : m_taps) emitKey(t.key, false);
    m_taps.clear();
    setMod(m_shift, Mod::Off, Key::LeftShift);
    setMod(m_ctrl, Mod::Off, Key::LeftCtrl);
    setMod(m_alt, Mod::Off, Key::LeftAlt);
    for (ModHold& h : m_hold) h = ModHold{};
}

} // namespace khy
