// The on-screen keyboard's logic (khy/VirtualKeyboard.h): keys held while pressed, sticky modifiers, layers, repeat, hit testing.
#include "khy/VirtualKeyboard.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace khy;

namespace {
struct Rec {
    std::vector<std::string> log;
    VirtualKeyboard kb;
    Rec() {
        VirtualKeyboard::Sink s;
        s.key = [this](Key k, bool down) { log.push_back(std::string(down ? "+" : "-") + std::to_string(int(k))); };
        s.text = [this](const std::string& t) { log.push_back("t:" + t); };
        kb.setSink(s);
    }
    int find(const std::string& label) const {
        for (size_t i = 0; i < kb.keys().size(); ++i)
            if (kb.keys()[i].label == label) return int(i);
        return -1;
    }
    std::string joined() const {
        std::string out;
        for (const auto& l : log) out += l + " ";
        return out;
    }
};
std::string k(Key key) { return std::to_string(int(key)); }
} // namespace

TEST(VirtualKeyboard, KeyHeldWhileDownAndTextOnce) {
    Rec r;
    const int w = r.find("w");
    ASSERT_GE(w, 0);
    r.kb.press(1, w);
    EXPECT_EQ(r.joined(), "+" + k(Key::W) + " t:w ");
    EXPECT_TRUE(r.kb.held(w));
    r.kb.release(1);
    EXPECT_EQ(r.joined(), "+" + k(Key::W) + " t:w -" + k(Key::W) + " ");
    EXPECT_FALSE(r.kb.held(w));
}

TEST(VirtualKeyboard, ShiftIsOneShotAndDoubleTapLocks) {
    Rec r;
    const int shift = r.find("Shift"), a = r.find("a");
    r.kb.press(1, shift);
    r.kb.release(1);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Once);
    EXPECT_EQ(r.kb.labelOf(a), "A");
    r.log.clear();
    r.kb.press(2, a);
    r.kb.release(2);
    EXPECT_NE(r.joined().find("t:A"), std::string::npos);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Off); // spent
    EXPECT_EQ(r.joined().back(), ' ');
    EXPECT_NE(r.joined().find("-" + k(Key::LeftShift)), std::string::npos);
    // double tap: locked
    r.kb.press(1, shift);
    r.kb.release(1);
    r.kb.tick(0.1);
    r.kb.press(1, shift);
    r.kb.release(1);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Locked);
    r.kb.press(2, a);
    r.kb.release(2);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Locked); // stays
    r.kb.press(1, shift);
    r.kb.release(1);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Off);
}

TEST(VirtualKeyboard, CtrlSendsTheKeyButNoText) {
    Rec r;
    r.kb.setLayer(VirtualKeyboard::Layer::Game);
    const int ctrl = r.find("Ctrl");
    ASSERT_GE(ctrl, 0);
    r.kb.press(1, ctrl);
    r.kb.release(1);
    EXPECT_EQ(r.kb.ctrl(), VirtualKeyboard::Mod::Once);
    r.kb.setLayer(VirtualKeyboard::Layer::Letters); // a layer change must not drop it
    r.log.clear();
    const int s = r.find("s");
    r.kb.press(2, s);
    r.kb.release(2);
    EXPECT_EQ(r.joined().find("t:"), std::string::npos);
    EXPECT_NE(r.joined().find("+" + k(Key::S)), std::string::npos);
}

TEST(VirtualKeyboard, BackspaceRepeatsAfterAHold) {
    Rec r;
    const int bs = r.find("<-");
    r.kb.press(1, bs);
    r.log.clear();
    r.kb.tick(0.3);
    EXPECT_TRUE(r.log.empty());
    r.kb.tick(0.2); // 0.5 s held: first repeat
    ASSERT_EQ(r.log.size(), 1u);
    EXPECT_EQ(r.log[0], "+" + k(Key::Backspace));
    r.kb.tick(0.1);
    EXPECT_GE(r.log.size(), 2u);
    r.kb.release(1);
    EXPECT_EQ(r.log.back(), "-" + k(Key::Backspace));
}

TEST(VirtualKeyboard, TapHoldsOneFrameAndTypeSpellsText) {
    Rec r;
    EXPECT_TRUE(r.kb.tap(Key::Space, " "));
    EXPECT_EQ(r.log.size(), 2u);
    r.kb.tick(0.016);
    EXPECT_EQ(r.log.back(), "-" + k(Key::Space));
    r.log.clear();
    r.kb.type("hi 5");
    r.kb.tick(0.016);
    EXPECT_NE(r.joined().find("t:h"), std::string::npos);
    EXPECT_NE(r.joined().find("t:5"), std::string::npos);
    EXPECT_FALSE(r.kb.tap(Key::Unknown));
}

TEST(VirtualKeyboard, LayoutFillsTheAreaAndHitsKeys) {
    Rec r;
    const auto boxes = r.kb.boxes(1000.0f, 300.0f, 4.0f);
    ASSERT_EQ(boxes.size(), r.kb.keys().size());
    for (const auto& b : boxes) {
        EXPECT_GE(b.x, -0.01f);
        EXPECT_LE(b.x + b.w, 1000.01f);
        EXPECT_LE(b.y + b.h, 300.01f);
        EXPECT_GT(b.w, 10.0f);
    }
    const auto& b = boxes[size_t(r.find("q"))];
    EXPECT_EQ(r.kb.keyAt(b.x + b.w * 0.5f, b.y + b.h * 0.5f, 1000.0f, 300.0f), r.find("q"));
    EXPECT_EQ(r.kb.keyAt(b.x + b.w + 1.0f, b.y + b.h * 0.5f, 1000.0f, 300.0f) >= 0, true); // in the gap: still a key
    EXPECT_EQ(r.kb.keyAt(-50.0f, 0.0f, 1000.0f, 300.0f), -1);
    r.kb.pointerDown(1, b.x + 3, b.y + 3, 1000.0f, 300.0f);
    EXPECT_TRUE(r.kb.held(r.find("q")));
    r.kb.releaseAll();
    EXPECT_FALSE(r.kb.held(r.find("q")));
}

TEST(VirtualKeyboard, LayersSwitch) {
    Rec r;
    const int sym = r.find("123");
    r.kb.press(1, sym);
    EXPECT_EQ(r.kb.layer(), VirtualKeyboard::Layer::Symbols);
    EXPECT_GE(r.find("abc"), 0);
    VirtualKeyboard::Layer l;
    EXPECT_TRUE(VirtualKeyboard::layerFromName("game", &l));
    EXPECT_FALSE(VirtualKeyboard::layerFromName("klingon", &l));
}

// Two fingers: Shift under one, letters under the other (the phone case: a finger is a pointer of its own, not "the mouse").
TEST(VirtualKeyboard, ShiftHeldByOneFingerCapitalsEveryLetterOfTheOther) {
    Rec r;
    const int shift = r.find("Shift"), a = r.find("a"), b = r.find("b");
    r.kb.press(1, shift); // finger 1 on Shift, held
    r.log.clear();
    r.kb.press(2, a);
    r.kb.release(2);
    r.kb.press(2, b);
    r.kb.release(2);
    EXPECT_NE(r.joined().find("t:A"), std::string::npos);
    EXPECT_NE(r.joined().find("t:B"), std::string::npos) << "Shift stays on for the second letter: " << r.joined();
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Once) << "still on while the finger is down";
    EXPECT_EQ(r.joined().find("-" + k(Key::LeftShift)), std::string::npos) << "no Shift key-up yet";
    r.kb.release(1); // the Shift finger lifts after typing
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Off);
    EXPECT_NE(r.joined().find("-" + k(Key::LeftShift)), std::string::npos);
    // A letter now is lower case.
    r.log.clear();
    r.kb.press(2, a);
    r.kb.release(2);
    EXPECT_NE(r.joined().find("t:a"), std::string::npos);
}

TEST(VirtualKeyboard, ShiftTappedAndLiftedWithNothingTypedWaitsForTheNextKey) {
    Rec r;
    const int shift = r.find("Shift"), a = r.find("a");
    r.kb.press(1, shift);
    r.kb.release(1); // lifted, nothing typed while it was down: still pending (the one-handed way)
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Once);
    r.kb.press(2, a);
    r.kb.release(2);
    EXPECT_EQ(r.kb.shift(), VirtualKeyboard::Mod::Off);
}

TEST(VirtualKeyboard, TwoFingersHoldTwoKeysAtOnceAndLetGoSeparately) {
    Rec r;
    const int w = r.find("w"), d = r.find("d");
    r.kb.press(1, w);
    r.kb.press(2, d); // a second finger must not let go of the first finger's key
    EXPECT_TRUE(r.kb.held(w));
    EXPECT_TRUE(r.kb.held(d));
    EXPECT_EQ(r.kb.keyHeldBy(1), w);
    EXPECT_EQ(r.kb.keyHeldBy(2), d);
    r.kb.release(1);
    EXPECT_FALSE(r.kb.held(w));
    EXPECT_TRUE(r.kb.held(d));
    r.kb.release(2);
    EXPECT_FALSE(r.kb.held(d));
    EXPECT_EQ(r.kb.keyHeldBy(2), -1);
}

TEST(VirtualKeyboard, CtrlHeldByOneFingerMakesTheOtherFingersKeysShortcuts) {
    Rec r;
    r.kb.setLayer(VirtualKeyboard::Layer::Game);
    const int ctrl = r.find("Ctrl");
    ASSERT_GE(ctrl, 0);
    r.kb.setLayer(VirtualKeyboard::Layer::Letters);
    r.kb.setLayer(VirtualKeyboard::Layer::Game);
    r.kb.press(1, ctrl); // held on the Game layer; the layer switch keeps modifiers on
    r.kb.setLayer(VirtualKeyboard::Layer::Letters);
    const int s = r.find("s");
    r.log.clear();
    r.kb.press(2, s);
    r.kb.release(2);
    EXPECT_EQ(r.joined().find("t:s"), std::string::npos) << "Ctrl on: the key goes out, no text";
    EXPECT_NE(r.joined().find("+" + k(Key::S)), std::string::npos);
    EXPECT_EQ(r.kb.ctrl(), VirtualKeyboard::Mod::Once) << "still held by the finger";
    r.kb.release(1);
    EXPECT_EQ(r.kb.ctrl(), VirtualKeyboard::Mod::Off);
}

TEST(VirtualKeyboard, ASlidingFingerMovesToTheNextKeyButAModifierFingerStays) {
    Rec r;
    const int a = r.find("a"), s = r.find("s");
    r.kb.press(1, a);
    EXPECT_EQ(r.kb.keyHeldBy(1), a);
    r.kb.press(1, s); // the module does this when the finger slides onto s
    EXPECT_FALSE(r.kb.held(a));
    EXPECT_TRUE(r.kb.held(s));
    r.kb.release(1);
    const int shift = r.find("Shift");
    r.kb.press(3, shift);
    EXPECT_EQ(r.kb.keyHeldBy(3), -1) << "a modifier is not a held key: sliding must not re-press it";
}

// A controller types a name (KD: a pad player signed as "New guy"): the cursor moves round a row, up and down to the key
// nearest above or below, and the button under it types that key's letter.
TEST(VirtualKeyboard, APadCursorMovesOverTheKeysAndTypesTheOneUnderIt) {
    Rec r;
    const int q = r.find("q"), w = r.find("w"), a = r.find("a");
    ASSERT_GE(q, 0);
    ASSERT_GE(a, 0);
    r.kb.setFocus(q);
    EXPECT_TRUE(r.kb.moveFocus(1, 0));
    EXPECT_EQ(r.kb.focus(), w);
    EXPECT_TRUE(r.kb.moveFocus(-1, 0));
    EXPECT_TRUE(r.kb.moveFocus(-1, 0)); // wraps from q to the row's last key
    EXPECT_EQ(r.kb.focus(), r.find("p"));
    r.kb.setFocus(q);
    EXPECT_TRUE(r.kb.moveFocus(0, 1)); // q down is a (nearest in x)
    EXPECT_EQ(r.kb.focus(), a);
    r.kb.setFocus(0);
    EXPECT_FALSE(r.kb.moveFocus(0, -1)); // nothing above the top row
    EXPECT_FALSE(r.kb.moveFocus(0, 0));

    r.kb.setFocus(a);
    r.log.clear();
    r.kb.pressFocus(true);
    EXPECT_TRUE(r.kb.held(a));
    r.kb.pressFocus(false);
    EXPECT_FALSE(r.kb.held(a));
    EXPECT_NE(r.joined().find("t:a"), std::string::npos) << r.joined();
}

TEST(VirtualKeyboard, ThePadCursorStaysOnAKeyWhenTheLayerChanges) {
    Rec r;
    r.kb.setFocus(int(r.kb.keys().size()) - 1);
    r.kb.setLayer(VirtualKeyboard::Layer::Game);
    EXPECT_GE(r.kb.focus(), 0);
    EXPECT_LT(r.kb.focus(), int(r.kb.keys().size()));
}
