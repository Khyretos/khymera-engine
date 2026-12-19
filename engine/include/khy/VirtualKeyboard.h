#pragma once
// An on-screen keyboard (task 231): the keys of a keyboard as buttons a finger, the mouse or a controller can press, for
// phones, kiosks, streaming and players without a keyboard. Pure logic, no drawing: keys go out through a Sink (the live
// game feeds Window::injectKey and injectText, so games and text fields hear them exactly as real keys). The drawing and the
// pointer are VirtualKeyboardModule's (khy/modules/VirtualKeyboardModule.h). Tested in tests/test_virtual_keyboard.cpp.
//
// A key is held for as long as the pointer is on it (a game reading W held sees it), a tap from code holds it one frame.
// Shift, Ctrl and Alt are sticky: one tap holds it for the next key, a second quick tap on Shift locks it (caps), a tap on
// a lit one turns it off. While Ctrl or Alt is held a letter sends its key but no text.
#include "khy/InputKeys.h"

#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>
#include <utility>

namespace khy {

// The keyboard's keys and what pressing them does (see the top of this file).
class VirtualKeyboard {
public:
    // Which set of keys is shown.
    enum class Layer : uint8_t { Letters, Symbols, Game };
    // What a key does: types, presses a key, a modifier, or switches the layer.
    enum class Kind : uint8_t { Char, Key, Shift, Caps, Ctrl, Alt, Layer };
    // A modifier's state: off, on for the next key, or locked.
    enum class Mod : uint8_t { Off, Once, Locked };

    // Where its keys go. Both may be empty (tests set them).
    struct Sink {
        std::function<void(Key key, bool down)> key;
        std::function<void(const std::string& utf8)> text;
    };

    // One key of a layer.
    struct KeyDef {
        std::string label;   // what is drawn
        std::string shifted; // Char: the text with Shift (empty: the label in capitals for a letter, else the label)
        Key key = Key::Unknown;
        Kind kind = Kind::Char;
        float width = 1.0f;  // in key widths
        Layer target = Layer::Letters; // Layer: where it goes
        bool repeats = false; // held down it repeats (Backspace, arrows)
    };
    // One key's rectangle, in the pixels of the area given to boxes().
    struct Box {
        int index = 0; // into keys(): the flat list of the shown layer
        float x = 0, y = 0, w = 0, h = 0;
    };

    explicit VirtualKeyboard(Sink sink = {});
    ~VirtualKeyboard();

    // Where the keys go.
    void setSink(Sink sink) { m_sink = std::move(sink); }
    // The layer shown.
    Layer layer() const { return m_layer; }
    // Shows another layer: held keys go up, Shift, Ctrl and Alt stay on.
    void setLayer(Layer layer);
    // "letters", "symbols" or "game".
    static const char* layerName(Layer layer);
    // The layer with that name; false for none.
    static bool layerFromName(const std::string& name, Layer* out);

    // The keys of the shown layer, row by row, and where each row starts in keys().
    const std::vector<KeyDef>& keys() const { return m_keys; }
    const std::vector<size_t>& rowStarts() const { return m_rowStarts; } // index in keys() of each row's first key
    // The keys laid out to fill width x height (a gap of `gap` pixels between them); every row is as tall as the others.
    std::vector<Box> boxes(float width, float height, float gap = 4.0f) const;
    // The key at a point of that area, -1 for none.
    int keyAt(float x, float y, float width, float height, float gap = 4.0f) const;
    // What the key says now (Shift and caps applied).
    std::string labelOf(int index) const;

    // A pointer (a finger id, 0 for the mouse) goes down on a key, or lifts. Down on a new key while one is held moves on.
    void press(uint64_t pointer, int index);
    void release(uint64_t pointer); // the pointer lifts: its key goes up (a held modifier is spent if a key was typed)
    // The key (not a modifier) this pointer holds down now, -1 for none: a finger that slides onto another key moves on.
    int keyHeldBy(uint64_t pointer) const; // the key a finger holds down, -1 for none
    // The same by position.
    void pointerDown(uint64_t pointer, float x, float y, float width, float height, float gap = 4.0f);
    void pointerUp(uint64_t pointer) { release(pointer); } // the same as release
    // From code: a key held for one frame (text for a character). false for an unknown key name.
    bool tap(Key key, const std::string& text = {});
    // Typed text, one tap per character that has a key (the rest goes out as text only).
    void type(const std::string& utf8);
    // Once a frame: key repeat, the release of taps, the double-tap window of Shift.
    void tick(double dt);
    // Lets go of everything held (the keyboard closes, or the window loses focus).
    void releaseAll();

    // A controller's cursor on the keys: the d-pad or a stick moves it, a button presses the key under it (kPadPointer).
    static constexpr uint64_t kPadPointer = ~uint64_t(0);
    // The key the cursor is on (an index into keys()).
    int focus() const { return m_focus; }
    // Puts the cursor on a key (kept inside the shown layer).
    void setFocus(int index);
    // Moves the cursor one key that way: dx wraps round its row, dy goes to the key above or below nearest in x (false at
    // the top or bottom row, or for dx = dy = 0).
    bool moveFocus(int dx, int dy);
    // The button under the cursor goes down or up: the key is held as long as the button is.
    void pressFocus(bool down);

    // The state of Shift, Ctrl and Alt, Caps, and whether a key is held now.
    Mod shift() const { return m_shift; }
    Mod ctrl() const { return m_ctrl; }  // off, for one key, or locked, as shift()
    Mod alt() const { return m_alt; }    // the same for Alt
    bool caps() const { return m_caps; } // caps lock on
    bool held(int index) const;          // key `index` is down under some pointer now
    // Changes whenever what is drawn changes (a layer, a modifier, caps): the drawing redraws labels then.
    uint32_t serial() const { return m_serial; }

private:
    // A key a pointer holds down, and its key-repeat clock.
    struct Down {
        uint64_t pointer = 0;
        int index = -1;
        double heldFor = 0.0, nextRepeat = 0.0;
    };
    // A modifier whose key a pointer still holds down: while it is down the modifier stays on for every key typed (Shift under one
    // finger, letters under another); letting go after typing turns it off, letting go with nothing typed leaves it for the next key.
    // One modifier's hold: the pointer that has it down, whether it is down, and whether a key was typed while it was.
    struct ModHold {
        uint64_t pointer = 0;
        bool down = false, used = false;
    };
    ModHold m_hold[3]; // Shift, Ctrl, Alt
    // A key tapped from code: it goes up after `frames` more ticks.
    struct Tap {
        Key key;
        int frames;
    };
    void rebuild(); // lays out the shown layer's keys and rows again
    // A modifier key pressed: off -> once, once -> locked (a quick double tap, if `doubleTapLocks`) or off, locked -> off.
    void modPress(Mod& m, Key key, bool doubleTapLocks);
    // Remembers which pointer holds Shift, Ctrl or Alt (which = 0, 1, 2) and in what state, so a held one stays on while another pointer types.
    void holdMod(int which, uint64_t pointer, Mod now);
    void setMod(Mod& m, Mod to, Key key);      // sets a modifier; `key` goes down or up when it turns on or off
    void emitKey(Key key, bool down);          // tells the sink (Unknown keys are not sent)
    std::string textOf(const KeyDef& k) const; // what a character key types now (Shift and caps applied)
    void afterKey();                           // a key was typed: one-shot modifiers not held down turn off

    Sink m_sink;
    Layer m_layer = Layer::Letters;
    std::vector<KeyDef> m_keys;
    std::vector<size_t> m_rowStarts;
    Mod m_shift = Mod::Off, m_ctrl = Mod::Off, m_alt = Mod::Off;
    bool m_caps = false;
    double m_sinceShiftTap = 99.0;
    std::vector<Down> m_down;
    std::vector<Tap> m_taps;
    uint32_t m_serial = 1;
    int m_focus = 0;
};

} // namespace khy
