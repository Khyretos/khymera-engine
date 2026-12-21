// Task 231: two games switch the virtual keyboard on through their own game.json, and keys pressed on it by pointer land in a real
// text field (the in-game code editor), headless: no window, no pad, no UI page.
#include "TestEnv.h"
#include "khy/BuildCommit.h"
#include "khy/EditorGraph.h"
#include "khy/GameManifest.h"
#include "khy/InputEvent.h"
#include "khy/modules/InGameCodeModule.h"
#include "khy/modules/VirtualInputModule.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace khy;
namespace fs = std::filesystem;

namespace {
fs::path tempFolder(const std::string& name) {
    fs::path dir = khy_test::tempRoot() / ("khy_vinput_" + name);
    fs::remove_all(dir);
    fs::create_directories(dir);
    return dir;
}

std::string readFile(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

// Presses the key labelled `label` the way a mouse does: down at its centre, then up.
void clickKey(VirtualKeyboard& kb, const std::string& label) {
    constexpr float W = 1000.0f, H = 300.0f, gap = 6.0f;
    for (const auto& b : kb.boxes(W, H, gap)) {
        if (kb.keys()[size_t(b.index)].label != label) continue;
        kb.pointerDown(0, b.x + b.w * 0.5f, b.y + b.h * 0.5f, W, H, gap);
        kb.tick(0.016);
        kb.pointerUp(0);
        kb.tick(0.016);
        return;
    }
    FAIL() << "no key labelled " << label;
}
} // namespace

TEST(VirtualInput, GameSettingsAreDataInEachGamesOwnManifest) {
    // Defaults: nothing shown, a game with no block keeps them.
    {
        VirtualInputModule m;
        EXPECT_TRUE(m.applySettings({}));
        EXPECT_FALSE(m.keyboardShown());
        EXPECT_FALSE(m.padShown());
    }
    // Two real games and a starter kit each carry the block in their own game.json: one module, no copy of its settings in code.
    for (const char* folder : { "games/duel", "games/template", "kits/3d_base", "kits/2d_base", "kits/blank" }) {
        SCOPED_TRACE(folder);
        const GameManifest manifest = currentProjectManifest((fs::path(KHY_SOURCE_DIR) / folder).string());
        ASSERT_FALSE(manifest.virtualInputJson.empty()) << "game.json has no virtualInput block";
        EXPECT_TRUE(manifest.wants("VirtualInput"));
        VirtualInputModule m;
        std::string why;
        EXPECT_TRUE(m.applySettings(manifest.virtualInputJson, &why)) << why;
        EXPECT_FALSE(m.keyboardShown()) << "shipped games start with the keyboard closed";
    }
    // Switching it on in a game's game.json shows it in that game and no other.
    const fs::path a = tempFolder("a"), b = tempFolder("b");
    std::ofstream(a / "game.json") << R"({"id":"a","title":"A","virtualInput":{"keyboard":true,"pad":true,"autoShow":true,"height":0.5}})";
    std::ofstream(b / "game.json") << R"({"id":"b","title":"B"})";
    VirtualInputModule ma, mb;
    ma.useGameSettings(a.string());
    mb.useGameSettings(b.string());
    EXPECT_TRUE(ma.keyboardShown());
    EXPECT_TRUE(ma.padShown());
    EXPECT_FALSE(mb.keyboardShown());
    EXPECT_FALSE(mb.padShown());
    // A broken block is refused with a reason and changes nothing.
    VirtualInputModule bad;
    std::string why;
    EXPECT_FALSE(bad.applySettings("[1,2]", &why));
    EXPECT_FALSE(why.empty());
    EXPECT_FALSE(bad.keyboardShown());
    fs::remove_all(a);
    fs::remove_all(b);
}

TEST(VirtualInput, KeysPressedByPointerTypeIntoARealTextField) {
    const fs::path dir = tempFolder("field");
    const fs::path script = dir / "hello.lua";
    std::ofstream(script) << "-- go\n";

    InGameCodeModule editor;
    editor.show(true);
    ASSERT_TRUE(editor.openPath(script.string()));

    // The module's keys go to the editor as the window would deliver them: key events with the held modifiers, and text.
    VirtualInputModule virt;
    uint16_t mods = 0;
    VirtualKeyboard::Sink sink;
    sink.key = [&](Key key, bool down) {
        const uint16_t flag = key == Key::LeftCtrl || key == Key::RightCtrl ? uint16_t(Mod::Ctrl) : uint16_t(0);
        if (down) mods = uint16_t(mods | flag);
        else mods = uint16_t(mods & ~flag);
        InputEvent e;
        e.type = down ? EventType::KeyDown : EventType::KeyUp;
        e.key = key;
        e.mods = mods;
        editor.onInput(e);
    };
    sink.text = [&](const std::string& text) {
        InputEvent e;
        e.type = EventType::TextInput;
        e.text = text;
        editor.onInput(e);
    };
    virt.keyboard().setSink(sink);

    const std::string before = editor.buffer().text();
    clickKey(virt.keyboard(), "h");
    clickKey(virt.keyboard(), "i");
    EXPECT_NE(editor.buffer().text(), before);
    EXPECT_NE(editor.buffer().text().find("hi"), std::string::npos) << editor.buffer().text();

    // Backspace takes one letter back, Shift gives a capital, Enter a new line.
    clickKey(virt.keyboard(), "<-");
    EXPECT_EQ(editor.buffer().text().find("hi"), std::string::npos) << "backspace did not erase the i";
    clickKey(virt.keyboard(), "Shift");
    clickKey(virt.keyboard(), "a");
    clickKey(virt.keyboard(), "Enter");
    const std::string typed = editor.buffer().text();
    EXPECT_NE(typed.find("hA\n"), std::string::npos) << typed;

    // Ctrl then s saves the file, and types no s.
    virt.keyboard().setLayer(VirtualKeyboard::Layer::Game);
    clickKey(virt.keyboard(), "Ctrl");
    virt.keyboard().setLayer(VirtualKeyboard::Layer::Letters);
    clickKey(virt.keyboard(), "s");
    EXPECT_EQ(readFile(script), typed) << "the file on disk is what the field shows";
    EXPECT_EQ(typed.find('s'), std::string::npos) << "Ctrl+s typed an s";
    fs::remove_all(dir);
}

// A controller types on the on-screen keyboard (on by default, game.json padTyping turns it off). Until a text field has
// opened it for a pad, pad buttons belong to the game: the module takes none of them.
TEST(VirtualInput, PadTypingIsOnByDefaultAndTakesNoButtonsUntilAFieldOpensIt) {
    VirtualInputModule m;
    EXPECT_TRUE(m.padTyping());
    EXPECT_FALSE(m.padHasKeyboard());
    EXPECT_FALSE(m.padButton(PadButton::South, true));
    EXPECT_FALSE(m.padButton(PadButton::DpadRight, true));
    EXPECT_TRUE(m.applySettings(R"({"padTyping": false})"));
    EXPECT_FALSE(m.padTyping());
}

// G683 (Windows, 8352c710c): the build line of a proof run sat on the keyboard's Esc key, bottom right. While the keyboard
// is open and drawn the line is drawn just over it: the module says how much of the bottom the keyboard covers.
TEST(VirtualInput, TheBuildLineGoesOverTheOpenKeyboard) {
    using M = VirtualInputModule;
    EXPECT_EQ(M::bottomCoveredShare(false, false, 0.35f), 0.0f) << "closed: the bottom is free";
    EXPECT_EQ(M::bottomCoveredShare(false, true, 0.35f), 0.0f) << "closed, its page hidden: free";
    EXPECT_NEAR(M::bottomCoveredShare(true, true, 0.35f), 0.35f, 1e-6f) << "open and drawn: the line goes over it";
    EXPECT_NEAR(M::bottomCoveredShare(true, true, 0.5f), 0.5f, 1e-6f);
}

// G683 on the GL tier (4e75ff296): there the page system does not run, so KHY_VKEYBOARD=1 "opened" a keyboard that was never
// drawn, and the build line jumped up to keyboard height over nothing. A keyboard with no page covers nothing.
TEST(VirtualInput, AKeyboardThatIsNotDrawnLeavesTheBuildLineAtTheBottom) {
    VirtualInputModule m; // no Application, no UiModule: nothing can draw it, as on the GL tier
    m.setKeyboardHeight(0.35f);
    m.showKeyboard(true);
    EXPECT_TRUE(m.keyboardShown()) << "it is still open (keys can be typed from Lua)";
    EXPECT_EQ(khy::buildStampBottomCovered(), 0.0f) << "but not drawn: the build line stays at the bottom";
    m.setKeyboardHeight(0.5f);
    EXPECT_EQ(khy::buildStampBottomCovered(), 0.0f);
    m.showKeyboard(false);
    EXPECT_EQ(khy::buildStampBottomCovered(), 0.0f);
}

// G872 (same GL-tier bug as G683): the touch controls gave the bottom strip to a keyboard nobody could see. The stick and
// buttons give way only to a keyboard that is open and drawn.
TEST(VirtualInput, TheTouchControlsGiveWayOnlyToADrawnKeyboard) {
    using M = VirtualInputModule;
    EXPECT_EQ(M::touchControlsAboveFor(false, false, 0.35f), -1.0f) << "closed: the controls keep the whole screen";
    EXPECT_EQ(M::touchControlsAboveFor(false, true, 0.35f), -1.0f);
    EXPECT_EQ(M::touchControlsAboveFor(true, false, 0.35f), -1.0f) << "open but not drawn (GL tier): nothing to give way to";
    EXPECT_NEAR(M::touchControlsAboveFor(true, true, 0.35f), 0.65f, 1e-6f) << "open and drawn: fingers under the keys' top are the keyboard's";
}

// G872 round 2: the touch trace prints what the keyboard typed exactly, control characters escaped (Windows proof cbeb2c006
// had no line for typed text at all).
TEST(VirtualInput, TheTouchTracePrintsTypedTextExactly) {
    using M = VirtualInputModule;
    EXPECT_EQ(M::traceText("s"), "\"s\"");
    EXPECT_EQ(M::traceText(" "), "\" \"");
    EXPECT_EQ(M::traceText("a\nb\t"), "\"a\\nb\\t\"");
    EXPECT_EQ(M::traceText("\x1b\x7f"), "\"\\x1b\\x7f\"");
    EXPECT_EQ(M::traceText("say \"hi\" \\"), "\"say \\\"hi\\\" \\\\\"");
    EXPECT_EQ(M::traceText("\xc3\xa9"), "\"\xc3\xa9\"") << "UTF-8 (e acute) as it is";
    EXPECT_EQ(M::traceText(""), "\"\"");
}

// Task 230: the game's node graphs open in the in-game editor too; a controller's B goes back, X saves.
TEST(InGameCode, ANodeGraphOpensSavesAndGoesBackOnAPad) {
    const fs::path dir = tempFolder("graph");
    const std::vector<khy::editor::GraphSource> examples = khy::editor::exampleGraphs();
    ASSERT_FALSE(examples.empty());
    const khy::NodeGraph& example = examples.front().graph;
    const fs::path file = dir / "door.graph.json";
    std::ofstream(file, std::ios::binary) << example.toJson();

    InGameCodeModule editor;
    editor.show(true);
    ASSERT_TRUE(editor.openPath(file.string())) << editor.status(); // a .graph.json opens as a graph, not as text
    EXPECT_TRUE(editor.graphOpen());
    EXPECT_EQ(editor.graph().nodes.size(), example.nodes.size());

    auto pad = [&](PadButton b) {
        InputEvent e;
        e.type = EventType::PadButtonDown;
        e.padButton = b;
        editor.onInput(e);
        e.type = EventType::PadButtonUp;
        editor.onInput(e);
    };
    pad(PadButton::West); // X saves
    EXPECT_NE(editor.status().find("Saved door.graph.json"), std::string::npos) << editor.status();
    EXPECT_EQ(khy::NodeGraph::fromJson(readFile(file)).toJson(), example.toJson()) << "saved as it was read";
    pad(PadButton::East); // B goes back to the list
    EXPECT_FALSE(editor.graphOpen());
    EXPECT_FALSE(editor.saveGraph()) << "nothing to save once closed";

    std::ofstream(dir / "broken.graph.json") << "{ not json";
    EXPECT_FALSE(editor.openGraphPath((dir / "broken.graph.json").string()));
    EXPECT_NE(editor.status().find("Cannot read broken.graph.json"), std::string::npos) << editor.status();
    EXPECT_FALSE(editor.graphOpen());
}

// G638: the in-game editor asks for text input only where there is text to type, so a pad press over the file list
// doesn't open the on-screen keyboard by itself.
TEST(InGameCode, OnlyTheOpenFileAndAGraphAskForText) {
    const fs::path dir = tempFolder("text");
    std::ofstream(dir / "game.lua", std::ios::binary) << "local x = 1\n";
    std::ofstream(dir / "door.graph.json", std::ios::binary) << khy::editor::exampleGraphs().front().graph.toJson();
    InGameCodeModule editor;
    EXPECT_FALSE(editor.wantsTextInput()) << "hidden";
    editor.show(true);
    EXPECT_FALSE(editor.wantsTextInput()) << "the file list has nothing to type into";
    ASSERT_TRUE(editor.openPath((dir / "game.lua").string())) << editor.status();
    EXPECT_TRUE(editor.wantsTextInput()) << "the open file";
    InputEvent esc;
    esc.type = EventType::KeyDown;
    esc.key = Key::Escape;
    editor.onInput(esc); // back to the list
    EXPECT_FALSE(editor.wantsTextInput()) << "back on the list";
    ASSERT_TRUE(editor.openPath((dir / "door.graph.json").string())) << editor.status();
    EXPECT_TRUE(editor.wantsTextInput()) << "a graph's values are typed";
    editor.closeGraph();
    EXPECT_FALSE(editor.wantsTextInput());
}

// G682: while the on-screen keyboard has the pad, every pad button is the keyboard's: the code editor must not also take
// A (it toggled the keyboard shut on the press that typed the key), B or the D-pad.
TEST(InGameCode, PadButtonsAreTheKeyboardsWhileItHasThePad) {
    InputEvent a;
    a.type = EventType::PadButtonDown;
    a.padButton = PadButton::South;
    EXPECT_TRUE(InGameCodeModule::keyboardTakes(a, true));
    EXPECT_FALSE(InGameCodeModule::keyboardTakes(a, false)) << "no keyboard: A opens it";
    a.type = EventType::PadButtonUp;
    EXPECT_TRUE(InGameCodeModule::keyboardTakes(a, true));
    InputEvent key;
    key.type = EventType::KeyDown;
    key.key = Key::A;
    EXPECT_FALSE(InGameCodeModule::keyboardTakes(key, true)) << "a real keyboard still types into the file";
    InputEvent text;
    text.type = EventType::TextInput;
    text.text = "a";
    EXPECT_FALSE(InGameCodeModule::keyboardTakes(text, true)) << "the keyboard's own text reaches the file";

    // In the module: with no keyboard module (no app), a pad press still works as before (A on the list opens nothing).
    InGameCodeModule editor;
    editor.show(true);
    InputEvent south;
    south.type = EventType::PadButtonDown;
    south.padButton = PadButton::South;
    editor.onInput(south);
    EXPECT_TRUE(editor.shown());
}
