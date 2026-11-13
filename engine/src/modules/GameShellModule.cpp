#include "kke/Accessibility.h"
#include "kke/Localization.h"
#include "kke/Timers.h"
#include "kke/Concat.h"
#include "kke/modules/GameShellModule.h"

#include "kke/Application.h"
#include "kke/DevTools.h"
#include "kke/GlFrame.h"
#include "kke/Log.h"
#include "kke/SettingsCatalog.h"
#include "kke/ResourceGovernor.h"
#include "kke/RmlTextSafety.h"
#include "kke/modules/DemoPanelModule.h"
#include "kke/modules/InputModule.h"
#include "kke/modules/LobbyModule.h"
#include "kke/modules/NetModule.h"
#include "kke/modules/ScriptModule.h"
#include "kke/modules/SettingsModule.h"
#include "kke/modules/UiModule.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/ElementText.h>
#include <RmlUi/Core/ElementUtilities.h>
#include <RmlUi/Core/EventListener.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <typeindex>

// NetModule is built only with KKE_ENABLE_NET and Jolt (engine/CMakeLists.txt).
// Without it (the web export, docs/WEB.md, has no UDP) the shell is offline
// and lists no friends' games.
#define KKE_SHELL_HAS_NET (KKE_ENABLE_NET && KKE_ENABLE_JOLT)

namespace kke {

namespace {

// How long the game runs behind the title before it is frozen there: long
// enough for it to put its world and characters in place.
constexpr float kTitleSettle = 0.75f;
// After a key or button is caught for a binding, the menu ignores the pad
// this long, so the same press doesn't also press the row again.
constexpr float kCaptureCooldown = 0.3f;

// kke_demo's pause menu (games/showcase/ui/showcase_pause.rml), which Kees
// picked as the look for every game's menus: a column of rows on the left
// over the dimmed game. The document draws itself (no theme file) so it is
// the same in every game.
const char* kShellRml = R"(
<rml>
<head>
    <title>Menu</title>
    <style>
        body { font-family: Noto Sans; color: #e8ecf4; width: 100%; height: 100%;
               decorator: radial-gradient(circle farthest-corner at 30% 50%, #05070e55 20%, #05070ee6 100%); }
        div { display: block; }
        #menu { position: absolute; left: 8%; top: 9%; width: 440dp; max-width: 86%; max-height: 78%; overflow-y: auto; }
        #brand { font-size: 13dp; letter-spacing: 6dp; color: #ffcf5c; }
        #title { font-size: 44dp; font-weight: bold; line-height: 50dp; margin: 4dp 0 2dp 0; }
        #subtitle { font-size: 15dp; color: #aab3cc; margin-bottom: 16dp; }
        .item { display: flow-root; width: 380dp; max-width: 96%; padding: 9dp 20dp; margin: 4dp 0; font-size: 17dp; color: #d6dcef; cursor: pointer;
                border-left: 3dp #00000000; border-radius: 0 6dp 6dp 0;
                decorator: linear-gradient(90deg, #1b2440cc, #1b244000);
                transition: padding-left border-color color 0.15s cubic-out; }
        .item:hover, .item.focused { padding-left: 32dp; color: #ffffff; border-left-color: #ffcf5c;
                                     decorator: linear-gradient(90deg, #3a4a86ee, #3a4a8600); }
        .item .value { float: right; color: #ffffff; font-size: 15dp; margin-top: 1dp; white-space: nowrap; }
        #menu.wrap .item .value { white-space: normal; text-align: right; }
        .item .value img { font-size: 14dp; }
        .item .arrow { color: #ffcf5c; }
        /* A choice (DemoPanelModule::stepperRml): two real buttons around the picked option and
           where it is in the list ("2/4"); the focused row's buttons light up for Left/Right. */
        .item .stepper, .item .step, .item .pick, .item .count { display: inline-block; vertical-align: middle; }
        .item .step { width: 20dp; height: 20dp; border-radius: 4dp; cursor: pointer; background-color: #1b2440; border: 1dp #4a5888; }
        .item .step:hover { background-color: #3a4a86; border-color: #ffcf5c; }
        .item .step:active { background-color: #ffcf5c; }
        .item.focused .step, .item:hover .step { background-color: #3a4a86; border-color: #ffcf5c; }
        .item .tri { display: block; width: 0; height: 0; margin: 3dp 0 0 5dp; border-top: 6dp #00000000; border-bottom: 6dp #00000000; }
        .item .tri.prev { border-right: 8dp #ffcf5c; }
        .item .tri.next { border-left: 8dp #ffcf5c; }
        .item .step:active .tri.prev { border-right-color: #1b2440; }
        .item .step:active .tri.next { border-left-color: #1b2440; }
        .item .pick { padding: 0 8dp; }
        .item .count { margin-right: 8dp; font-size: 12dp; color: #8b93aa; }
        .item.focused .count, .item:hover .count { color: #fff1c7; }
        .item.locked, .item.locked:hover { padding-left: 20dp; color: #6b7390; cursor: arrow; border-left-color: #00000000;
                                          decorator: linear-gradient(90deg, #1b244088, #1b244000); }
        .item.locked .value { color: #6b7390; font-size: 13dp; }
        .heading { font-size: 12dp; letter-spacing: 3dp; color: #ffcf5c; margin: 14dp 0 2dp 0; }
        .text { font-size: 14dp; color: #aab3cc; margin: 4dp 0; width: 380dp; max-width: 96%; }
        .hidden { display: none; }
        .bar { height: 5dp; margin: 6dp 0 1dp 0; border-radius: 3dp; background-color: #0b0f1c; border: 1dp #3a4670; }
        .fill { height: 100%; border-radius: 3dp; background-color: #ffcf5c; }
        .box { display: inline-block; width: 12dp; height: 12dp; border-radius: 3dp; border: 2dp #4a5888; background-color: #0b0f1c; }
        .box.on { background-color: #ffcf5c; border-color: #fff1c7; }
        #tabs { margin: 0 0 8dp 0; font-size: 15dp; }
        #tabs .tab { display: inline-block; padding: 4dp 9dp; margin: 0 2dp 4dp 0; color: #aab3cc; cursor: pointer;
                     border-bottom: 2dp #00000000; }
        #tabs .tab:hover { color: #ffffff; }
        #tabs .tab.on { color: #ffffff; border-bottom-color: #ffcf5c; }
        #tabs .key { display: inline-block; margin: 0 6dp 0 2dp; }
        #tabs .key img { font-size: 14dp; }
        #about { position: absolute; left: 8%; bottom: 7%; width: 56%; font-size: 15dp; color: #e8ecf4; }
        #hint { position: absolute; left: 8%; bottom: 3%; font-size: 14dp; color: #aab3cc; }
        #hint img { font-size: 14dp; }
        #capture { position: absolute; left: 0; top: 0; width: 100%; height: 100%; display: none; background-color: #05070ecc; }
        #capture div { position: absolute; left: 8%; top: 44%; font-size: 24dp; color: #ffffff; }
        #capture span { font-size: 15dp; color: #aab3cc; }
        #confirm { position: absolute; left: 0; top: 0; width: 100%; height: 100%; display: none; background-color: #05070ecc; }
        #confirm div { position: absolute; left: 8%; top: 40%; font-size: 24dp; color: #ffffff; }
        #confirm span { font-size: 15dp; color: #aab3cc; }
        #confirm .answer { display: inline-block; font-size: 17dp; color: #ffffff; padding: 8dp 18dp; margin: 14dp 10dp 0 0; cursor: pointer;
                           border-left: 3dp #ffcf5c; decorator: linear-gradient(90deg, #3a4a86ee, #3a4a8600); }
        /* Right to left (docs/LOCALIZATION.md): the column on the right, rows and highlight mirrored. */
        .rtl #menu { left: auto; right: 8%; text-align: right; }
        .rtl .item { margin-left: auto; border-left: 0dp #00000000; border-right: 3dp #00000000; border-radius: 6dp 0 0 6dp; text-align: right;
                     decorator: linear-gradient(270deg, #1b2440cc, #1b244000); transition: padding-right border-color color 0.15s cubic-out; }
        .rtl .item:hover, .rtl .item.focused { padding-left: 20dp; padding-right: 32dp; border-right-color: #ffcf5c;
                                               decorator: linear-gradient(270deg, #3a4a86ee, #3a4a8600); }
        .rtl .item .value { float: left; }
        .rtl .item.locked, .rtl .item.locked:hover { padding-right: 20dp; border-right-color: #00000000; }
        .rtl .text { margin-left: auto; text-align: right; }
        .rtl #hint { left: auto; right: 8%; }
        .rtl #about { left: auto; right: 8%; text-align: right; }
        /* Full screen (GameShellModule::wideMenu): tabs on top, rows left, the pane on the right explains the focused row. */
        #detail { display: none; }
        body.wide { decorator: linear-gradient(90deg, #05070ef0, #05070ed0); }
        body.wide #menu { left: 5%; top: 6%; max-height: 82%; }
        body.wide #tabs { font-size: 18dp; margin-bottom: 12dp; }
        body.wide #tabs .tab { padding: 6dp 11dp; }
        /* Phones: the hint above the bottom bar, the rows clear of it. */
        .kke-phone #menu { top: 6%; max-height: 70%; }
        .kke-phone #about { bottom: 10%; width: 84%; }
        body.wide #about { display: none; }
        body.wide #hint { left: 5%; }
        body.wide #detail { display: block; position: absolute; left: 57%; top: 15%; width: 37%; max-height: 74%; overflow-y: auto;
                            padding: 22dp 26dp; border-radius: 8dp; background-color: #10162ad9; border-left: 3dp #ffcf5c; }
        body.wide.rtl #menu { left: auto; right: 5%; }
        body.wide.rtl #detail { left: 4%; text-align: right; border-left: 0dp #00000000; border-right: 3dp #ffcf5c; }
        body.wide.rtl #hint { left: auto; right: 5%; }
        #detail .dtitle { font-size: 26dp; font-weight: bold; color: #ffffff; margin-bottom: 10dp; }
        #detail .dhint { font-size: 16dp; color: #d6dcef; line-height: 24dp; margin: 0 0 16dp 0; }
        #detail .dvalue { font-size: 15dp; color: #aab3cc; margin: 2dp 0 14dp 0; }
        #detail .dvalue img { font-size: 15dp; }
        #detail .dkey { margin-right: 18dp; }
        #detail .dbig { font-size: 34dp; color: #ffcf5c; font-weight: bold; }
        #detail .opts { margin: 0 0 16dp 0; }
        #detail .opt { padding: 7dp 14dp; margin: 3dp 0; font-size: 16dp; color: #aab3cc; cursor: pointer; border-radius: 4dp; border-left: 3dp #00000000; }
        #detail .opt:hover { color: #ffffff; background-color: #3a4a8666; }
        #detail .opt.on { color: #ffffff; background-color: #3a4a86cc; border-left-color: #ffcf5c; }
        #detail .padhead { font-size: 12dp; letter-spacing: 3dp; color: #ffcf5c; margin: 8dp 0 10dp 0; }
        #detail .pad { position: relative; width: 360dp; height: 200dp; margin: 6dp 0 14dp 0; }
        #detail .padbody { position: absolute; left: 6%; top: 12%; width: 88%; height: 60%; border-radius: 60dp; background-color: #1b2440; border: 2dp #3a4670; }
        #detail .grip { position: absolute; top: 40%; width: 26%; height: 58%; border-radius: 50dp; background-color: #1b2440; border: 2dp #3a4670; }
        #detail .grip.gl { left: 8%; }
        #detail .grip.gr { left: 66%; }
        #detail .spot { position: absolute; width: 30dp; height: 30dp; margin-left: -15dp; margin-top: -15dp; text-align: center; border-radius: 15dp; }
        #detail .spot img { font-size: 15dp; }
        #detail .spot.unused { opacity: 0.35; }
        #detail .spot.hl { background-color: #ffcf5c88; }
        #detail .pcol { display: inline-block; width: 48%; vertical-align: top; }
        #detail .pline { font-size: 14dp; color: #d6dcef; margin: 3dp 0; padding: 2dp 4dp; border-radius: 4dp; }
        #detail .pline img { font-size: 13dp; }
        #detail .pline.hl { color: #ffffff; background-color: #3a4a86cc; }
        #detail .kbd { margin: 6dp 0 14dp 0; white-space: nowrap; }
        #detail .krow { height: 26dp; line-height: 23dp; }
        #detail .key { display: inline-block; vertical-align: top; height: 23dp; line-height: 23dp; margin-right: 3dp; font-size: 9dp; color: #6b7390; text-align: center;
                       border-radius: 3dp; background-color: #1b2440; border: 1dp #3a4670; }
        #detail .key.used { color: #ffffff; background-color: #34457a; border-color: #8a9cd8; }
        #detail .key.hl { color: #10162a; background-color: #ffcf5c; border-color: #fff1c7; }
        #detail .gap { display: inline-block; vertical-align: top; height: 23dp; }
        #detail .mouse { display: inline-block; position: relative; width: 62dp; height: 96dp; margin-left: 18dp; vertical-align: top;
                         border-radius: 30dp; background-color: #1b2440; border: 1dp #3a4670; }
        #detail .mb { position: absolute; font-size: 9dp; color: #6b7390; text-align: center; border-radius: 3dp; border: 1dp #3a4670; background-color: #1b2440; }
        #detail .mb.used { color: #ffffff; background-color: #34457a; border-color: #8a9cd8; }
        #detail .mb.hl { color: #10162a; background-color: #ffcf5c; border-color: #fff1c7; }
        #detail .phone { position: relative; width: 480dp; height: 216dp; margin: 6dp 0 14dp 0; border: 6dp #05070e; border-radius: 22dp;
                         decorator: linear-gradient(180deg, #4d6a8a, #2f4a38); }
        #detail .lookarea { position: absolute; left: 55%; top: 40%; font-size: 12dp; color: #ffffffaa; }
        #detail .tc { position: absolute; font-size: 9dp; color: #ffffff; text-align: center; background-color: #10162acc; border: 2dp #ffffffcc; }
        #detail .tc.stick { background-color: #10162a88; }
        #detail .tc.pause { font-weight: bold; }
        .item .cell { display: inline-block; width: 150dp; text-align: center; padding: 1dp 0; border-radius: 4dp; border: 1dp #00000000; }
        .item .cell img { font-size: 18dp; }
        /* The bindings table (Controls page, full screen): the map on top, the table under it. */
        #bhead, #mapbar { display: none; }
        body.bindings #detail { display: none; }
        body.bindings #brand, body.bindings #title, body.bindings #subtitle { display: none; }
        body.bindings #menu { left: 5%; top: 28%; max-height: 60%; }
        .item.brow { padding-top: 4dp; padding-bottom: 4dp; margin: 2dp 0; font-size: 16dp; line-height: 32dp; }
        .item.brow .value { margin-top: 0dp; }
        body.bindings #bhead { display: block; position: absolute; left: 5%; top: 5%; width: 33%; }
        body.bindings #mapbar { display: block; position: absolute; left: 41%; top: 3%; width: 55%; }
        body.bindings #about { display: block; left: 5%; bottom: 6.5%; }
        body.bindings #hint { bottom: 2.5%; }
        #bhead .btitle { font-size: 40dp; font-weight: bold; line-height: 46dp; margin: 4dp 0 12dp 0; }
        #bhead .dev { display: inline-block; font-size: 17dp; padding: 5dp 12dp; margin: 0 4dp 10dp 0; color: #aab3cc; cursor: pointer; border-bottom: 2dp #00000000; }
        #bhead .dev.on { color: #ffffff; border-bottom-color: #ffcf5c; }
        #bhead .dev img { font-size: 14dp; }
        #bhead .search { font-size: 16dp; color: #ffffff; padding: 8dp 14dp; border-radius: 6dp; background-color: #10162acc; border: 1dp #3a4670; }
        #bhead .search.empty { color: #6b7390; }
        #bhead .search .caret { color: #ffcf5c; }
        #mapbar .padhead { font-size: 12dp; letter-spacing: 3dp; color: #ffcf5c; margin: 0 0 8dp 0; }
        #mapbar .kbd { white-space: nowrap; }
        #mapbar .krow { height: 26dp; line-height: 23dp; }
        #mapbar .key { display: inline-block; vertical-align: top; height: 23dp; line-height: 23dp; margin-right: 3dp; font-size: 9dp; color: #6b7390; text-align: center;
                       border-radius: 3dp; background-color: #1b2440; border: 1dp #3a4670; }
        #mapbar .key.used { color: #ffffff; background-color: #34457a; border-color: #8a9cd8; }
        #mapbar .key.hl { color: #10162a; background-color: #ffcf5c; border-color: #fff1c7; }
        #mapbar .gap { display: inline-block; vertical-align: top; height: 23dp; }
        #mapbar .mouse { display: inline-block; position: relative; width: 62dp; height: 96dp; margin-left: 18dp; vertical-align: top;
                         border-radius: 30dp; background-color: #1b2440; border: 1dp #3a4670; }
        #mapbar .mb { position: absolute; font-size: 9dp; color: #6b7390; text-align: center; border-radius: 3dp; border: 1dp #3a4670; background-color: #1b2440; }
        #mapbar .mb.used { color: #ffffff; background-color: #34457a; border-color: #8a9cd8; }
        #mapbar .mb.hl { color: #10162a; background-color: #ffcf5c; border-color: #fff1c7; }
        #mapbar .pad { position: relative; width: 360dp; height: 200dp; }
        #mapbar .padbody { position: absolute; left: 6%; top: 12%; width: 88%; height: 60%; border-radius: 60dp; background-color: #1b2440; border: 2dp #3a4670; }
        #mapbar .grip { position: absolute; top: 40%; width: 26%; height: 58%; border-radius: 50dp; background-color: #1b2440; border: 2dp #3a4670; }
        #mapbar .grip.gl { left: 8%; }
        #mapbar .grip.gr { left: 66%; }
        #mapbar .spot { position: absolute; width: 30dp; height: 30dp; margin-left: -15dp; margin-top: -15dp; text-align: center; border-radius: 15dp; }
        #mapbar .spot img { font-size: 15dp; }
        #mapbar .spot.unused { opacity: 0.35; }
        #mapbar .spot.hl { background-color: #ffcf5c88; }
        .item.brow .cell { width: 190dp; }
        .item.brow .cell.trig { width: 160dp; }
        .item .cell .unset { color: #6b7390; }
        body.bindings .colhead span { width: 190dp; }
        body.bindings .colhead span.cact { float: left; text-align: left; width: auto; }
        .item .cell.on { border-color: #ffcf5c; background-color: #ffcf5c22; }
        .colhead { width: 100%; font-size: 12dp; letter-spacing: 2dp; color: #ffcf5c; margin: 10dp 0 2dp 0; text-align: right; }
        .colhead span { display: inline-block; width: 150dp; text-align: center; }
        scrollbarvertical { width: 8dp; }
        scrollbarvertical slidertrack { background-color: #00000000; }
        scrollbarvertical sliderbar { background-color: #3a4670; border-radius: 4dp; min-height: 24dp; }
        scrollbarvertical sliderarrowdec, scrollbarvertical sliderarrowinc { height: 0; }
    </style>
</head>
<body>
    <div id="menu">
        <div id="brand"></div>
        <div id="title"></div>
        <div id="subtitle"></div>
        <div id="tabs"></div>
        <div id="rows"></div>
    </div>
    <div id="detail"></div>
    <div id="bhead"></div>
    <div id="mapbar"></div>
    <div id="about"></div>
    <div id="hint"></div>
    <div id="capture"><div id="capturetext"></div></div>
    <div id="confirm"><div id="confirmtext"></div></div>
</body>
</rml>
)";

// The player's word for an English UI word (kke::Localization); the word itself when there is none.
std::string tr(const std::string& word) { return Localization::get().tr(word); }

bool envIs(const char* value) {
    const char* v = dev::env("KKE_MAIN_MENU");
    return v && std::strcmp(v, value) == 0;
}

// The menu's document shown or put away. Hidden is not enough on its own:
// RmlUi still finds a visibility: hidden body under the mouse, so where
// the game's own documents let clicks through (the sandbox palette's
// body), the hidden menu took the click, came to the front and from then
// on took every click meant for the game's buttons.
void showDocument(Rml::ElementDocument* doc, bool shown) {
    if (!doc) return;
    doc->SetProperty("visibility", shown ? "visible" : "hidden");
    doc->SetProperty("pointer-events", shown ? "auto" : "none");
}

} // namespace

// ---------------------------------------------------------------- Rows

GameShellModule::Rows& GameShellModule::Rows::add(Row row) {
    m_owner.m_gameRows.push_back(std::move(row));
    m_rows.push_back(m_owner.m_gameRows.size() - 1);
    m_owner.m_dirty = true;
    return *this;
}

GameShellModule::Rows& GameShellModule::Rows::heading(std::string title) {
    Row r;
    r.kind = Row::Kind::Heading;
    r.label = std::move(title);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::text(std::function<std::string()> live) {
    Row r;
    r.kind = Row::Kind::Text;
    r.live = std::move(live);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::button(std::string label, std::function<void()> onPress) {
    Row r;
    r.kind = Row::Kind::Button;
    r.label = std::move(label);
    r.onChange = std::move(onPress);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::toggle(std::string label, bool* value, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Toggle;
    r.label = std::move(label);
    r.b = [value] { return value; };
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::choice(std::string label, int* value, std::vector<std::string> options,
                                                     std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::Choice;
    r.label = std::move(label);
    r.i = [value] { return value; };
    r.options = std::move(options);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::slider(std::string label, float* value, float min, float max, std::string format,
                                                     std::function<void()> onChange, float step) {
    Row r;
    r.kind = Row::Kind::SliderF;
    r.label = std::move(label);
    r.f = [value] { return value; };
    r.min = min;
    r.max = max;
    r.step = step > 0.0f ? step : (max - min) / 50.0f;
    r.format = std::move(format);
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::slider(std::string label, int* value, int min, int max, std::function<void()> onChange) {
    Row r;
    r.kind = Row::Kind::SliderI;
    r.label = std::move(label);
    r.i = [value] { return value; };
    r.min = static_cast<float>(min);
    r.max = static_cast<float>(max);
    r.step = 1.0f;
    r.onChange = std::move(onChange);
    return add(std::move(r));
}

GameShellModule::Rows& GameShellModule::Rows::showIf(std::function<bool()> visible) {
    if (!m_rows.empty()) m_owner.m_gameRows[m_rows.back()].visible = std::move(visible);
    return *this;
}

GameShellModule::Rows& GameShellModule::Rows::hint(std::string text) {
    if (!m_rows.empty()) m_owner.m_gameRows[m_rows.back()].hint = std::move(text);
    return *this;
}

// ---------------------------------------------------------------- clicks

class GameShellModule::Listener : public Rml::EventListener {
public:
    explicit Listener(GameShellModule& s) : m_shell(s) {}
    void ProcessEvent(Rml::Event& event) override {
        if (event.GetType() == "mouseover") m_shell.onHover(event.GetTargetElement());
        else m_shell.onClick(event.GetTargetElement(), event.GetParameter<float>("mouse_x", 0.0f), event.GetType() == "mousedown");
    }

private:
    GameShellModule& m_shell;
};

// ---------------------------------------------------------------- helpers

bool GameShellModule::sourceIs(DeviceClass cls, const InputSource& s) {
    switch (s.kind) {
    case SourceKind::Key:
    case SourceKind::MouseButton:
    case SourceKind::MouseMotion:
    case SourceKind::MouseWheel:
        return cls == DeviceClass::KeyboardMouse;
    case SourceKind::GamepadButton:
    case SourceKind::GamepadAxis:
        return cls == DeviceClass::Controller;
    default:
        return false;
    }
}

bool GameShellModule::rebind(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source) {
    if (!map.action(action) || !sourceIs(cls, source)) return false;
    Trigger trigger = Trigger::Press;
    std::vector<size_t> old = map.bindingsFor(action);
    std::sort(old.rbegin(), old.rend()); // remove from the back: indices stay valid
    for (size_t index : old) {
        const Binding& b = map.bindings()[index];
        if (!sourceIs(cls, b.source)) continue;
        trigger = b.trigger; // the last one seen is the first in order
        map.removeBinding(index);
    }
    Binding b = InputModule::bind(action, source, trigger);
    if (source.kind == SourceKind::GamepadAxis) b.threshold = 0.4f; // a trigger pulled a little way
    map.addBinding(b);
    return true;
}

std::vector<size_t> GameShellModule::slotsOf(const InputMap& map, const std::string& action, DeviceClass cls) {
    std::vector<size_t> out;
    for (size_t i : map.bindingsFor(action))
        if (sourceIs(cls, map.bindings()[i].source)) out.push_back(i);
    std::sort(out.begin(), out.end());
    return out;
}

bool GameShellModule::rebindSlot(InputMap& map, const std::string& action, DeviceClass cls, const InputSource& source, int slot) {
    if (!map.action(action) || !sourceIs(cls, source) || slot < 0) return false;
    const std::vector<size_t> slots = slotsOf(map, action, cls);
    if (static_cast<size_t>(slot) < slots.size()) {
        Binding& b = map.binding(slots[static_cast<size_t>(slot)]);
        b.source = source;
        b.sourceY = InputSource{};
        b.modifiers.clear();
        b.threshold = source.kind == SourceKind::GamepadAxis ? 0.4f : 0.5f;
        return true;
    }
    Binding b = InputModule::bind(action, source, slots.empty() ? Trigger::Press : map.bindings()[slots.front()].trigger);
    if (source.kind == SourceKind::GamepadAxis) b.threshold = 0.4f; // a trigger pulled a little way
    map.addBinding(b);
    return true;
}

bool GameShellModule::clearSlot(InputMap& map, const std::string& action, DeviceClass cls, int slot) {
    const std::vector<size_t> slots = slotsOf(map, action, cls);
    if (slot < 0 || static_cast<size_t>(slot) >= slots.size()) return false;
    map.removeBinding(slots[static_cast<size_t>(slot)]);
    return true;
}

bool GameShellModule::setPressType(InputMap& map, const std::string& action, DeviceClass cls, Trigger trigger) {
    bool any = false;
    for (size_t i : slotsOf(map, action, cls)) {
        map.binding(i).trigger = trigger;
        any = true;
    }
    return any;
}

const std::vector<Trigger>& GameShellModule::pressTypes() {
    static const std::vector<Trigger> types = { Trigger::Press, Trigger::Continuous, Trigger::Release, Trigger::Hold, Trigger::Tap, Trigger::DoubleTap,
                                                Trigger::Toggle };
    return types;
}

const char* GameShellModule::pressTypeName(Trigger trigger) {
    switch (trigger) {
    case Trigger::Press: return "Press";
    case Trigger::Release: return "Release";
    case Trigger::Hold: return "Hold";
    case Trigger::Tap: return "Tap";
    case Trigger::DoubleTap: return "Double tap";
    case Trigger::Continuous: return "While held";
    case Trigger::Toggle: return "Toggle";
    }
    return "Press";
}

bool GameShellModule::searchMatches(const std::string& label, const std::string& category, const std::string& search) {
    if (search.empty()) return true;
    auto lower = [](std::string s) {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    };
    const std::string want = lower(search);
    return lower(label).find(want) != std::string::npos || lower(category).find(want) != std::string::npos;
}

std::vector<std::string> GameShellModule::remappable(const InputMap& map) {
    std::vector<std::string> out;
    for (const ActionDef& a : map.actions()) {
        if (a.type != ActionType::Button) continue;
        if (a.context == "ui" || a.context == "panel" || a.context == "shell" || a.context == "debug") continue;
        if (a.id.rfind("ui.", 0) == 0 || a.id.rfind("panel.", 0) == 0 || a.id.rfind("shell.", 0) == 0) continue;
        if (a.category == "Debug" || a.category == "Developer") continue;
        out.push_back(a.id);
    }
    return out;
}

const std::vector<int>& GameShellModule::frameCaps() { return frameCapChoices(); }

int GameShellModule::frameCapIndex(float fps) {
    const std::vector<int>& caps = frameCaps();
    int best = 0;
    for (size_t i = 0; i < caps.size(); ++i)
        if (std::abs(static_cast<float>(caps[i]) - fps) < std::abs(static_cast<float>(caps[static_cast<size_t>(best)]) - fps))
            best = static_cast<int>(i);
    return best;
}

// ---------------------------------------------------------------- module

GameShellModule::GameShellModule(std::string title, std::string subtitle) : m_title(std::move(title)), m_subtitle(std::move(subtitle)) {}
GameShellModule::~GameShellModule() = default;

std::vector<ModuleDependency> GameShellModule::dependencies() const {
    return { { std::type_index(typeid(InputModule)), true, "the menus are driven by actions and show button prompts" },
             { std::type_index(typeid(UiModule)), true, "draws the menus" },
             { std::type_index(typeid(SettingsModule)), false, "shares the settings when the game has them" },
             { std::type_index(typeid(LobbyModule)), false, "Play goes on to the lobby" },
             { std::type_index(typeid(DemoPanelModule)), false, "the pause menu opens the demo's panel" } };
}

void GameShellModule::addPauseItem(std::string label, std::function<void()> onPress, std::function<bool()> visible) {
    m_pauseRows.button(std::move(label), std::move(onPress));
    if (visible) m_pauseRows.showIf(std::move(visible));
}

GameShellModule::Rows& GameShellModule::settings(const std::string& title, SettingsTab tab) {
    for (auto& s : m_sections)
        if (s->title == title && s->tab == tab) return s->rows;
    m_sections.push_back(std::make_unique<Section>(Section{ title, tab, Rows(*this) }));
    m_dirty = true;
    return m_sections.back()->rows;
}

// ---------------------------------------------------------------- settings by key

namespace {

std::string upperText(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

bool validGameKey(const std::string& key) {
    if (key.empty() || key.size() > 64 || findSetting(key)) return false;
    for (char c : key)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-') return false;
    return true;
}

std::string shortNumber(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%g", static_cast<double>(v));
    return buf;
}

// A game setting's value as it is saved: "true"/"false", a number in range, one of the values; false when it can't be.
bool normalGameValue(const GameShellModule::GameSetting& g, const std::string& value, std::string& out) {
    switch (g.kind) {
    case SettingInfo::Kind::Toggle:
        if (value == "true" || value == "on" || value == "1") out = "true";
        else if (value == "false" || value == "off" || value == "0") out = "false";
        else return false;
        return true;
    case SettingInfo::Kind::Slider: {
        char* end = nullptr;
        const float v = std::strtof(value.c_str(), &end);
        if (value.empty() || end != value.c_str() + value.size() || !std::isfinite(v)) return false;
        out = shortNumber(std::clamp(v, g.min, g.max));
        return true;
    }
    case SettingInfo::Kind::Choice:
        for (const std::string& v : g.values)
            if (v == value) {
                out = v;
                return true;
            }
        return false;
    }
    return false;
}

} // namespace

const GameShellModule::GameSetting* GameShellModule::findGameSetting(const std::string& key) const {
    for (const GameSetting& g : m_gameSettings)
        if (g.key == key) return &g;
    return nullptr;
}

bool GameShellModule::addGameSetting(GameSetting g, std::string* why) {
    auto fail = [&](std::string message) {
        if (why) *why = std::move(message);
        return false;
    };
    if (!validGameKey(g.key)) return fail("'" + g.key + "' can't be a setting's key: letters, digits, '.', '_' and '-', and not one of the engine's");
    if (g.label.empty()) return fail(g.key + " needs a label");
    if (g.kind == SettingInfo::Kind::Slider && !(g.max > g.min)) return fail(g.key + ": max must be more than min");
    if (g.kind == SettingInfo::Kind::Choice) {
        if (g.values.empty()) g.values = g.options;
        if (g.options.empty()) g.options = g.values;
        if (g.values.empty() || g.values.size() != g.options.size()) return fail(g.key + ": a choice needs as many values as options");
    }
    std::string def;
    if (g.defaultValue.empty())
        def = g.kind == SettingInfo::Kind::Toggle ? "false" : g.kind == SettingInfo::Kind::Slider ? shortNumber(g.min) : g.values.front();
    else if (!normalGameValue(g, g.defaultValue, def))
        return fail(g.key + ": the default '" + g.defaultValue + "' isn't a value it can take");
    g.defaultValue = def;
    if (g.kind == SettingInfo::Kind::Slider && g.format.empty()) g.format = g.step >= 1.0f ? "%.0f" : "%.2f";
    for (GameSetting& old : m_gameSettings)
        if (old.key == g.key) {
            old = std::move(g);
            m_dirty = true;
            return true;
        }
    m_gameSettings.push_back(std::move(g));
    m_dirty = true;
    return true;
}

void GameShellModule::loadGameValues(const EngineSettings& s) {
    for (const GameSetting& g : m_gameSettings) {
        std::unique_ptr<CustomValue>& cv = m_customValues[g.key];
        if (!cv) cv = std::make_unique<CustomValue>();
        std::string text = g.defaultValue;
        if (auto it = s.custom.find(g.key); it != s.custom.end()) normalGameValue(g, it->second, text);
        cv->b = text == "true";
        cv->f = std::strtof(text.c_str(), nullptr);
        cv->i = 0;
        for (size_t k = 0; k < g.values.size(); ++k)
            if (g.values[k] == text) cv->i = static_cast<int>(k);
    }
}

SettingInfo GameShellModule::gameSettingInfo(const GameSetting& g) {
    SettingInfo i;
    i.key = g.key;
    i.tab = g.tab;
    i.group = g.group.empty() ? upperText(m_title) : g.group;
    i.label = g.label;
    i.hint = g.hint;
    i.kind = g.kind;
    i.min = g.min;
    i.max = g.max;
    i.step = g.step;
    i.format = g.format;
    i.options = g.options;
    i.values = g.values;
    std::unique_ptr<CustomValue>& slot = m_customValues[g.key];
    if (!slot) slot = std::make_unique<CustomValue>();
    CustomValue* cv = slot.get();
    i.toggle = [cv](EngineSettings&) { return &cv->b; };
    i.number = [cv](EngineSettings&) { return &cv->f; };
    i.getIndex = [cv](const EngineSettings&) { return cv->i; };
    i.setIndex = [cv](EngineSettings&, int k) { cv->i = k; };
    return i;
}

bool GameShellModule::settingText(const std::string& key, std::string& out) {
    EngineSettings& s = engineSettings();
    if (const SettingInfo* info = findSetting(key)) {
        out = settingValue(*info, s);
        return true;
    }
    if (const GameSetting* g = findGameSetting(key)) {
        out = g->defaultValue;
        if (auto it = s.custom.find(key); it != s.custom.end()) normalGameValue(*g, it->second, out);
        return true;
    }
    return false;
}

bool GameShellModule::setSetting(const std::string& key, const std::string& value, std::string* why) {
    EngineSettings& s = engineSettings();
    if (const SettingInfo* info = findSetting(key)) {
        if (!setSettingValue(*info, s, value, why)) return false;
    } else if (const GameSetting* g = findGameSetting(key)) {
        std::string text;
        if (!normalGameValue(*g, value, text)) {
            if (why) *why = key + " can't be '" + value + "'";
            return false;
        }
        s.custom[key] = text;
        loadGameValues(s);
    } else {
        if (why) *why = "there is no setting '" + key + "' (settings.keys() lists them)";
        return false;
    }
    m_settingsChanged = true;
    applySettings();
    if (m_page != Page::None) m_dirty = true;
    if (m_page == Page::None && m_app) saveSettings(); // no menu to close: keep it now
    if (onSettingChanged) onSettingChanged(key);
    return true;
}

void GameShellModule::settingChanged(const std::string& key, bool display) {
    m_settingsChanged = true;
    applySettings();
    // A new window mode, size or monitor can leave a screen black or unreadable: the menu asks to keep
    // it, and goes back by itself when nobody answers.
    if (display) m_confirmLeft = 15.0f;
    if (onSettingChanged) onSettingChanged(key);
    if (m_app)
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->settingChanged(key);
}

void GameShellModule::confirmDisplay(bool keep) {
    if (m_confirmLeft < 0.0f) return;
    m_confirmLeft = -1.0f;
    EngineSettings& s = engineSettings();
    if (!keep) {
        s.graphics.fullscreen = m_confirmBefore.fullscreen;
        s.graphics.exclusiveFullscreen = m_confirmBefore.exclusiveFullscreen;
        s.graphics.windowWidth = m_confirmBefore.windowWidth;
        s.graphics.windowHeight = m_confirmBefore.windowHeight;
        s.graphics.display = m_confirmBefore.display;
        applySettings();
        if (onSettingChanged) onSettingChanged("graphics.windowMode");
        m_dirty = true;
    }
    m_confirmBefore = s.graphics;
}

void GameShellModule::openSettings(SettingsTab tab) {
    m_settingsTab = tab;
    if (m_page == Page::None) openPause();
    if (m_page != Page::Settings) {
        m_stack.push_back(m_page);
        m_page = Page::Settings;
    }
    m_dirty = true;
    m_focus = 0;
}

bool GameShellModule::tabHasRows(SettingsTab tab) const {
    for (const SettingInfo& i : settingsCatalog())
        if (i.tab == tab) return true;
    for (const GameSetting& g : m_gameSettings)
        if (g.tab == tab) return true;
    for (const auto& sec : m_sections)
        if (sec->tab == tab && !sec->rows.m_rows.empty()) return true;
    return false;
}

void GameShellModule::switchTab(int direction) {
    if (bindingsView()) { // the bindings table: keyboard and mouse, or the controller
        m_controlsDevice = m_controlsDevice == 0 ? 1 : 0;
        m_dirty = true;
        return;
    }
    if (m_page != Page::Settings) return;
    int k = static_cast<int>(m_settingsTab);
    for (int n = 0; n < kSettingsTabCount; ++n) {
        k = (k + direction + kSettingsTabCount) % kSettingsTabCount;
        if (tabHasRows(static_cast<SettingsTab>(k))) break;
    }
    if (static_cast<SettingsTab>(k) == m_settingsTab) return;
    m_settingsTab = static_cast<SettingsTab>(k);
    m_dirty = true;
    m_focus = 0;
}

std::string GameShellModule::tabsRml() const {
    if (m_page != Page::Settings) return {};
    const bool pad = m_input && m_input->promptStyle() != PromptStyle::Keyboard && m_input->promptStyle() != PromptStyle::Touch;
    const bool touch = m_input && m_input->promptStyle() == PromptStyle::Touch;
    std::string rml;
    if (!touch) rml += "<span class=\"key\">" + prompts(pad ? "{ui.prev}" : "{key:Q}") + "</span>";
    for (int k = 0; k < kSettingsTabCount; ++k) {
        const SettingsTab tab = static_cast<SettingsTab>(k);
        if (!tabHasRows(tab)) continue;
        rml += std::string("<span class=\"tab") + (tab == m_settingsTab ? " on" : "") + "\" data-tab=\"" + std::to_string(k) + "\">" +
               escapeRmlText(tr(settingsTabName(tab))) + "</span>";
    }
    if (!touch) rml += "<span class=\"key\">" + prompts(pad ? "{ui.next}" : "{key:E}") + "</span>";
    return rml;
}

void GameShellModule::addSettingsTab(SettingsTab tab, EngineSettings& s) {
    // What the GL tier has none of (docs/plans/rhi.md R4): greyed out there. KKE_RENDERER=vulkan
    // (or the Renderer row) brings it back.
    const std::string vulkanOnly = m_app && m_app->glTier() ? "Vulkan only" : "";
    std::string group;
    auto heading = [&](const std::string& g) {
        if (g == group) return;
        group = g;
        Row r;
        r.kind = Row::Kind::Heading;
        r.label = g;
        addRow(std::move(r));
    };
    for (const SettingInfo& info : settingsCatalog()) {
        if (info.tab != tab) continue;
        heading(info.group);
        addSettingRow(info, s, vulkanOnly);
    }
    for (const GameSetting& g : m_gameSettings) {
        if (g.tab != tab) continue;
        const SettingInfo info = gameSettingInfo(g);
        heading(info.group);
        addSettingRow(info, s, "");
    }
    for (const auto& sec : m_sections) {
        if (sec->tab != tab || sec->rows.m_rows.empty()) continue;
        heading(upperText(sec->title));
        addGameRows(m_gameRows, sec->rows.m_rows);
    }
}

void GameShellModule::addSettingRow(const SettingInfo& info, EngineSettings& s, const std::string& vulkanOnly) {
    Row r;
    r.label = info.label;
    r.hint = tr(info.hint);
    if (info.restart) r.hint += " " + tr("Changes after a restart.");
    if (info.visible) r.visible = [&s, v = info.visible] { return v(s); };
    if (info.vulkanOnly && !vulkanOnly.empty()) r.locked = vulkanOnly;
    const std::string key = info.key;
    const bool display = info.display;
    const bool game = findGameSetting(key) != nullptr;
    // Controller rows: the full-screen pane shows what each button does.
    if (key.rfind("controls.", 0) == 0) r.detail = key == "controls.mouseSensitivity" ? Row::Detail::Keyboard : Row::Detail::Controller;
    if (key == "controls.invertY" || key == "controls.invertX") r.detail = Row::Detail::Both;
    auto changed = [this, key, display] { settingChanged(key, display); };
    switch (info.kind) {
    case SettingInfo::Kind::Toggle:
        r.kind = Row::Kind::Toggle;
        r.b = [&s, f = info.toggle] { return f(s); };
        r.onChange = changed;
        if (game) r.onChange = [&s, key, f = info.toggle, changed] {
            s.custom[key] = *f(s) ? "true" : "false";
            changed();
        };
        break;
    case SettingInfo::Kind::Slider:
        r.min = info.min;
        r.max = info.max;
        r.step = info.step;
        r.format = info.format;
        if (info.number) {
            r.kind = Row::Kind::SliderF;
            r.f = [&s, f = info.number] { return f(s); };
            r.onChange = changed;
            if (game) r.onChange = [&s, key, f = info.number, changed] {
                s.custom[key] = shortNumber(*f(s));
                changed();
            };
        } else {
            r.kind = Row::Kind::SliderI;
            r.i = [&s, f = info.whole] { return f(s); };
            r.onChange = changed;
        }
        break;
    case SettingInfo::Kind::Choice: {
        r.kind = Row::Kind::Choice;
        m_choiceIndex.push_back(std::make_unique<int>(0));
        int* index = m_choiceIndex.back().get();
        if (!info.dynamic) {
            r.options = info.options;
            r.i = [index, &s, get = info.getIndex] {
                *index = get(s);
                return index;
            };
            r.onChange = [index, &s, set = info.setIndex, changed] {
                set(s, *index);
                changed();
            };
            if (game) r.onChange = [this, index, &s, key, values = info.values, changed] {
                if (*index >= 0 && static_cast<size_t>(*index) < values.size()) s.custom[key] = values[static_cast<size_t>(*index)];
                loadGameValues(s);
                changed();
            };
            break;
        }
        // The choices this machine has: its monitors, the sizes this monitor runs, the languages.
        std::vector<std::string> values;
        if (key == "graphics.display") {
            const std::vector<Window::DisplayInfo> screens = m_app->window().displays();
            if (screens.size() < 2) return; // one screen: nothing to choose
            for (const Window::DisplayInfo& d : screens) {
                values.push_back(d.name);
                r.options.push_back(d.name + " (" + std::to_string(d.width) + "x" + std::to_string(d.height) + ")");
            }
            // The monitor the window is on now, when the saved one isn't set or isn't plugged in.
            const int on = std::max(0, m_app->window().displayIndex());
            r.i = [index, &s, values, on] {
                *index = on;
                for (size_t k = 0; k < values.size(); ++k)
                    if (values[k] == s.graphics.display) *index = static_cast<int>(k);
                return index;
            };
        } else {
            if (key == "graphics.resolution") {
                values.push_back("auto");
                r.options.push_back(s.graphics.fullscreen ? "Desktop" : "As the game opened");
                for (const Window::Resolution& res : m_app->window().resolutions()) {
                    values.push_back(resolutionText(res.width, res.height));
                    r.options.push_back(std::to_string(res.width) + " x " + std::to_string(res.height));
                }
                const std::string saved = resolutionText(s.graphics.windowWidth, s.graphics.windowHeight);
                if (std::find(values.begin(), values.end(), saved) == values.end()) {
                    values.push_back(saved);
                    r.options.push_back(std::to_string(s.graphics.windowWidth) + " x " + std::to_string(s.graphics.windowHeight));
                }
            } else if (key == "text.language") {
                values.push_back("auto");
                r.options.push_back("Automatic");
                for (const Localization::Language& l : Localization::get().languages()) {
                    values.push_back(l.code);
                    r.options.push_back(l.name);
                }
            }
            r.i = [index, &s, values, get = info.getText] {
                const std::string v = get(s);
                *index = 0;
                for (size_t k = 0; k < values.size(); ++k)
                    if (values[k] == v) *index = static_cast<int>(k);
                return index;
            };
        }
        r.onChange = [this, index, &s, values, set = info.setText, changed, key] {
            if (*index >= 0 && static_cast<size_t>(*index) < values.size()) set(s, values[static_cast<size_t>(*index)]);
            changed();
            if (key == "text.language") m_dirty = true; // the page is drawn again in the new language
        };
        break;
    }
    }
    // Variable-rate shading only where the GPU has a shading-rate image.
    if (key == "graphics.shadingRate" || key == "graphics.shadingRateStrength") {
        auto available = [this] { return !m_app->glTier() && m_app->renderer().shadingRateAvailable(); };
        r.visible = [available, v = r.visible] { return available() && (!v || v()); };
    }
    addRow(std::move(r));
    // Which GPU API (docs/plans/rhi.md R4): read when the game starts, so it applies after a restart.
    if (key == "graphics.renderer") {
        Row note;
        note.kind = Row::Kind::Note;
        const std::string running = gpuBackendName(m_app->window().backend());
        note.live = [&s, running] {
            const GpuChoice choice = gpuChoiceFromName(s.graphics.renderer);
            const bool same = (choice == GpuChoice::Vulkan && running == "Vulkan") || (choice == GpuChoice::Gl && running == "OpenGL") ||
                              (choice == GpuChoice::Gles && running == "OpenGL ES");
            if (choice == GpuChoice::Auto || same) return "Drawing with " + running + ".";
            return "Drawing with " + running + "; the change applies after a restart.";
        };
        addRow(std::move(note));
    }
}

EngineSettings& GameShellModule::engineSettings() {
    return m_settingsModule ? m_settingsModule->settings() : m_settings;
}

void GameShellModule::loadSettings() {
    if (m_settingsModule) return; // SettingsModule loaded and applied them in its own init
    std::string error;
    m_settings = loadSettingsFile(m_settingsPath, &error, m_app->targetDefaultSettings());
    if (!error.empty()) log::get(name())->info("{}", error);
    applySettings();
}

void GameShellModule::applySettings() {
    if (!m_app) return;
    if (m_settingsModule) {
        m_settingsModule->apply();
        return;
    }
    // Only what a player expects a game's settings to change: the game
    // keeps its own camera, light and physics choices.
    m_settings.sanitize();
    const auto& g = m_settings.graphics;
    m_app->window().moveToDisplay(g.display); // the saved monitor, when it's plugged in (ENG-F46)
    m_app->window().applyMode(g.fullscreen, g.exclusiveFullscreen, g.windowWidth, g.windowHeight);
    if (!m_app->glTier()) m_app->renderer().setVSync(g.vsync);
    m_app->setResourceBudget(computeBudget(m_settings, usableCpuCount())); // the frame cap too
    if (!m_app->glTier()) m_app->renderer().setShadingRatePlayer(g.shadingRate, g.shadingRateStrength); // ENG-F06
    if (auto* input = m_app->getModule<InputModule>()) {
        for (int p = 0; p < input->players(); ++p) input->haptics(p).setScale(m_settings.controls.vibration);
        input->setPlayerFeel(playerFeelFrom(m_settings));
    }
    applyTextAndAccessibility(m_settings);
    for (ISettingsListener* listener : m_app->findCapability<ISettingsListener>()) listener->onSettingsChanged(m_settings);
}

bool GameShellModule::saveSettings() {
    if (m_settingsModule) return m_settingsModule->save();
    m_settings.sanitize();
    if (!saveSettingsFile(m_settings, m_settingsPath)) {
        log::get(name())->error("could not write settings to '{}'", m_settingsPath);
        return false;
    }
    log::get(name())->info("saved settings to '{}'", m_settingsPath);
    return true;
}

bool GameShellModule::isOnline() const {
    if (online) return online();
    if (!m_app) return false;
#if KKE_SHELL_HAS_NET
    NetModule* net = m_app->getModule<NetModule>();
    return net && (net->connected() || net->role() == NetModule::Role::Host);
#else
    return false;
#endif
}

void GameShellModule::definePauseAction() {
    // Only for button prompts ("{shell.pause} menu" in a game's hints): the
    // menu itself listens to Start, Select and Esc directly.
    for (int p = 0; m_input && p < m_input->players(); ++p) {
        InputMap& m = m_input->map(p);
        if (!m.action("shell.pause")) m.defineAction({ "shell.pause", "Pause menu", "Menus", "shell" });
        if (m.bindingsFor("shell.pause").empty()) {
            m.addBinding(InputModule::bind("shell.pause", InputModule::key(SDL_SCANCODE_ESCAPE)));
            m.addBinding(InputModule::bind("shell.pause", InputModule::pad(SDL_GAMEPAD_BUTTON_START)));
        }
    }
}

void GameShellModule::init(Application& app) {
    m_app = &app;
    m_input = app.getModule<InputModule>();
    definePauseAction();
    m_lobby = app.getModule<LobbyModule>();
    m_panel = app.getModule<DemoPanelModule>();
    m_settingsModule = app.getModule<SettingsModule>();
    // Esc is the pause key here, never "quit at once".
    app.window().setQuitOnEscape(false);
    loadSettings();

    auto* ui = app.getModule<UiModule>();
    if (ui && ui->context()) {
        m_doc = ui->context()->LoadDocumentFromMemory(kShellRml, "game_shell");
        if (!m_doc) log::get(name())->error("could not build the menu document");
    }
    if (m_doc) {
        m_listener = std::make_unique<Listener>(*this);
        m_doc->AddEventListener("click", m_listener.get());
        m_doc->AddEventListener("mousedown", m_listener.get());
        m_doc->AddEventListener("mouseover", m_listener.get()); // the hint follows the mouse
        m_rowsEl = m_doc->GetElementById("rows");
        showClosed(m_doc);
        // Above the game's own documents (the HUD, the lobby).
        m_doc->PullToFront();
    }

    // A benchmark or a headless check plays the game, not the menu.
    const bool skip = !m_startOnTitle || app.benchmark() || envIs("0");
    if (envIs("pause")) {
        m_openAt = 1.5f;
        m_openPage = Page::Pause;
    } else if (envIs("controls") && dev::env("KKE_MENU_SEARCH")) {
        // KKE_MAIN_MENU=controls KKE_MENU_SEARCH=jump: the bindings table searched (screenshots).
        m_search = dev::env("KKE_MENU_SEARCH");
        m_openAt = 1.5f;
        m_openPage = Page::Controls;
    } else if (envIs("touch")) {
        // KKE_MAIN_MENU=touch: the touch layout editor (screenshots).
        m_openAt = 1.5f;
        m_openPage = Page::Controls;
        m_openTouchEdit = true;
    } else if (envIs("settings") || envIs("controls") || envIs("mods")) {
        m_openAt = 1.5f;
        m_openPage = envIs("settings") ? Page::Settings : envIs("mods") ? Page::Mods : Page::Controls;
    } else if (const char* v = dev::env("KKE_MAIN_MENU"); v && std::strncmp(v, "settings:", 9) == 0) {
        // KKE_MAIN_MENU=settings:graphics: that tab (screenshots of each tab).
        SettingsTab tab = SettingsTab::Display;
        std::string tabName = v + 9;
        if (const size_t colon = tabName.find(':'); colon != std::string::npos) { // settings:controls:3, the 4th row
            m_openFocus = std::atoi(tabName.c_str() + colon + 1);
            tabName.resize(colon);
        }
        if (!settingsTabFromName(tabName, tab)) log::get(name())->warn("KKE_MAIN_MENU={}: no such tab (display, graphics, effects, sound, controls, accessibility, game)", v);
        m_settingsTab = tab;
        m_openAt = 1.5f;
        m_openPage = Page::Settings;
    }
    if (!skip && m_openPage == Page::None) setPage(Page::Title);
}

void GameShellModule::showClosed(Rml::ElementDocument* doc) {
    if (!doc) return;
    doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    showDocument(doc, false);
}

const char* GameShellModule::menuRml() { return kShellRml; }

namespace {

// The text written directly in an element (its label), not in its children.
std::string ownText(Rml::Element* el) {
    std::string text;
    for (int i = 0; i < el->GetNumChildren(); ++i)
        if (auto* t = rmlui_dynamic_cast<Rml::ElementText*>(el->GetChild(i))) text += t->GetText();
    return text;
}

Rml::Element* childWithClass(Rml::Element* el, const char* cls) {
    for (int i = 0; i < el->GetNumChildren(); ++i)
        if (el->GetChild(i)->IsClassSet(cls)) return el->GetChild(i);
    return nullptr;
}

Rml::Element* withOptions(Rml::Element* el) {
    if (el->HasAttribute("data-options")) return el;
    for (int i = 0; i < el->GetNumChildren(); ++i)
        if (Rml::Element* e = withOptions(el->GetChild(i))) return e;
    return nullptr;
}

} // namespace

float GameShellModule::fitMenuWidth(Rml::ElementDocument* doc, const MenuWidth& w) {
    Rml::Element* menu = doc ? doc->GetElementById("menu") : nullptr;
    Rml::Element* rows = doc ? doc->GetElementById("rows") : nullptr;
    Rml::Context* ctx = doc ? doc->GetContext() : nullptr;
    if (!menu || !rows || !ctx) return w.width;
    const float dp = std::max(ctx->GetDensityIndependentPixelRatio(), 0.01f);
    // The box around the rows: their 20dp side padding and room for the scroll bar (440dp box, 380dp rows).
    constexpr float kBoxExtra = 60.0f;
    // Between a label and its value, and the focused row's extra left padding (32dp instead of 20dp).
    constexpr float kGap = 24.0f, kFocusShift = 12.0f;

    float neededDp = 0.0f;
    if (w.grow) {
        // Measure the values on one line, in rows far wider than any text: a float is never
        // wider than its row, so in the current rows a long value would measure short.
        menu->SetClass("wrap", false);
        menu->SetProperty("max-width", "none");
        menu->SetProperty("width", "100000px");
        for (int i = 0; i < rows->GetNumChildren(); ++i)
            if (rows->GetChild(i)->IsClassSet("item")) rows->GetChild(i)->SetProperty("width", "90000px");
        doc->UpdateDocument();
        for (int i = 0; i < rows->GetNumChildren(); ++i) {
            Rml::Element* row = rows->GetChild(i);
            if (!row->IsClassSet("item") || row->IsClassSet("hidden")) continue;
            float px = static_cast<float>(Rml::ElementUtilities::GetStringWidth(row, ownText(row)));
            if (Rml::Element* value = childWithClass(row, "value")) {
                float valuePx = value->GetOffsetWidth();
                if (Rml::Element* opts = withOptions(value)) {
                    // Swap the shown option's width for the widest option's.
                    const Rml::String all = opts->GetAttribute<Rml::String>("data-options", "");
                    int widest = 0;
                    size_t start = 0;
                    while (start <= all.size()) {
                        size_t end = all.find('\n', start);
                        if (end == Rml::String::npos) end = all.size();
                        widest = std::max(widest, Rml::ElementUtilities::GetStringWidth(opts, Rml::StringView(all.data() + start, all.data() + end)));
                        start = end + 1;
                    }
                    const int current = Rml::ElementUtilities::GetStringWidth(opts, ownText(opts));
                    valuePx += static_cast<float>(std::max(widest - current, 0));
                }
                px += kGap * dp + valuePx;
            }
            neededDp = std::max(neededDp, px / dp + kFocusShift + 2.0f); // +2: rounding of the measured widths
        }
    }
    // The widest the box may be on this window.
    const float capDp = static_cast<float>(ctx->GetDimensions().x) * w.maxScreen / dp - kBoxExtra;
    const float rowDp = w.grow ? std::max(w.width, std::min(neededDp, capDp)) : w.width;
    // A value that is still too wide wraps, inside its row (the rows are flow roots, so they grow taller).
    menu->SetClass("wrap", !w.grow || neededDp > capDp);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1fdp", static_cast<double>(rowDp + kBoxExtra));
    menu->SetProperty("width", buf);
    std::snprintf(buf, sizeof(buf), "%.1f%%", static_cast<double>(w.maxScreen * 100.0f));
    menu->SetProperty("max-width", buf);
    std::snprintf(buf, sizeof(buf), "%.1fdp", static_cast<double>(rowDp));
    for (int i = 0; i < rows->GetNumChildren(); ++i) {
        Rml::Element* row = rows->GetChild(i);
        if (row->IsClassSet("item") || row->IsClassSet("text")) row->SetProperty("width", buf);
    }
    return rowDp;
}

void GameShellModule::shutdown() {
    if (m_doc) {
        if (m_listener) {
            m_doc->RemoveEventListener("click", m_listener.get());
            m_doc->RemoveEventListener("mousedown", m_listener.get());
            m_doc->RemoveEventListener("mouseover", m_listener.get());
        }
        m_doc->Close();
        m_doc = nullptr;
    }
    m_listener.reset();
    if (m_bindingsChanged && m_input) m_input->save();
}

void GameShellModule::setGameInput(bool enabled) {
    if (!m_input || m_gameInputOff == !enabled) return;
    m_gameInputOff = !enabled;
    for (int p = 0; p < m_input->players(); ++p) {
        m_input->map(p).setContextEnabled("game", enabled);
        if (!enabled) m_input->map(p).resetStates(); // nothing stays held while the menu is up
    }
}

void GameShellModule::setFrozen(bool frozen) {
    if (frozen == m_frozen || !m_app) return;
    if (frozen && m_app->isPaused()) return; // someone else paused it (the developer panel): theirs to undo
    m_frozen = frozen;
    m_app->setPaused(frozen);
}

void GameShellModule::setPage(Page page) {
    const Page was = m_page;
    m_page = page;
    m_dirty = true;
    m_capture.clear();
    if (page == Page::None) m_stack.clear();
    const bool open = page != Page::None;
    setGameInput(!open);
    if (m_panel) {
        if (open && !m_panelHidden) {
            m_panelHidden = true;
            m_panel->setVisible(false);
        } else if (!open && m_panelHidden) {
            m_panelHidden = false;
            m_panel->setVisible(true);
        }
    }
    if (m_lobby && m_lobbySuspended != open) {
        m_lobbySuspended = open;
        m_lobby->setSuspended(open);
    }
    // The mouse is free in a menu (and stays free after it: every game
    // takes it back with a click, as after Esc).
    if (open && was == Page::None) {
        SDL_SetWindowRelativeMouseMode(m_app->window().handle(), false);
        if (m_doc) m_doc->PullToFront(); // over documents the game opened since
    }
    // Freezing: the pause menu offline; the title once the game behind it
    // has settled (frameStart).
    const Page root = m_stack.empty() ? page : m_stack.front();
    if (!open) {
        setFrozen(false);
        m_titleAt = -1.0f;
    } else if (root == Page::Pause) {
        setFrozen(!isOnline());
    } else if (root == Page::Title && was == Page::None) {
        m_titleAt = kTitleSettle;
    }
    m_focus = 0;
    showDocument(m_doc, open);
}

void GameShellModule::openPause() {
    if (m_page != Page::None) return;
    setPage(Page::Pause);
}

void GameShellModule::startTouchEdit() {
    if (!m_input) return;
    m_touchEditing = true;
    showDocument(m_doc, false); // the game (still frozen) shows behind the controls
    m_input->editTouch(true);
}

void GameShellModule::closeMenu() {
    if (m_settingsChanged) {
        saveSettings();
        m_settingsChanged = false;
    }
    if (m_bindingsChanged && m_input) {
        m_input->save();
        m_bindingsChanged = false;
    }
    setPage(Page::None);
}

void GameShellModule::showTitle() {
    m_stack.clear();
    if (m_page != Page::None) setPage(Page::None);
    setPage(Page::Title);
}

GameShellModule::DeviceClass GameShellModule::deviceClass() const {
    return m_controlsDevice == 0 ? DeviceClass::KeyboardMouse : DeviceClass::Controller;
}

void GameShellModule::addRow(Row row) {
    m_rows.push_back(std::move(row));
}

void GameShellModule::addGameRows(const std::vector<Row>& source, const std::vector<size_t>& indices) {
    for (size_t i : indices) addRow(source[i]);
}

void GameShellModule::buildPage() {
    m_dirty = false;
    m_rows.clear();
    m_wide = wantWide();
    if (m_doc) {
        m_doc->SetClass("wide", m_wide);
        m_doc->SetClass("bindings", m_wide && m_page == Page::Controls);
    }
    m_bheadShown = m_mapShown = "-";
    auto button = [&](std::string label, std::function<void()> fn) {
        Row r;
        r.kind = Row::Kind::Button;
        r.label = std::move(label);
        r.onChange = std::move(fn);
        addRow(std::move(r));
    };
    auto heading = [&](std::string label) {
        Row r;
        r.kind = Row::Kind::Heading;
        r.label = std::move(label);
        addRow(std::move(r));
    };
    auto push = [this](Page p) {
        m_stack.push_back(m_page);
        m_page = p;
        m_dirty = true;
        m_focus = 0;
    };
    auto play = [this](const std::string& mode) {
        closeMenu();
        if (onPlay) onPlay(mode);
    };
    std::string title = m_title, subtitle = m_subtitle;
    EngineSettings& s = engineSettings();
    switch (m_page) {
    case Page::None:
        break;
    case Page::Title:
        if (m_modes.empty()) button("Play", [play] { play(""); });
        else button("Play", [push] { push(Page::Modes); });
#if KKE_SHELL_HAS_NET
        for (const HostedGame& g : m_friends) {
            button(g.label, [this, g] {
                closeMenu(); // to the game (a lobby game: its lobby, where the host's picks show)
                NetModule* net = m_app->getModule<NetModule>();
                std::string error;
                if (net && !net->join(g.address, g.port, &error)) log::get(name())->warn("Can't join {}: {}", g.label, error);
            });
        }
#endif
        button("Settings", [push] { push(Page::Settings); });
        button("Controls", [push] { push(Page::Controls); });
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->mods().found.empty()) button("Mods", [push] { push(Page::Mods); });
        button("Quit", [this] { m_app->window().requestClose(); });
        break;
    case Page::Mods: {
        // ENG-G14: every pack found, on or off; why one that's on doesn't load.
        title = "Mods";
        subtitle = "Changes apply at once";
        auto* scripts = m_app->getModule<ScriptModule>();
        if (!scripts) {
            button("Back", [this] { back(); });
            break;
        }
        Mods& mods = scripts->mods();
        // In the player's order (mods.json's, then any pack it doesn't list): a later pack's files win.
        std::vector<const packs::PackManifest*> shown;
        for (const packs::ModList::Entry& e : mods.list.entries)
            for (const packs::PackManifest& m : mods.found)
                if (m.id == e.id && std::find(shown.begin(), shown.end(), &m) == shown.end()) shown.push_back(&m);
        for (const packs::PackManifest& m : mods.found)
            if (std::find(shown.begin(), shown.end(), &m) == shown.end()) shown.push_back(&m);
        if (shown.size() > 1) subtitle = "Changes apply at once. Lower in the list wins when two packs change the same file";
        m_modOn = std::make_unique<bool[]>(shown.size());
        for (size_t k = 0; k < shown.size(); ++k) {
            const packs::PackManifest& m = *shown[k];
            m_modOn[k] = mods.list.enabled(m.id);
            Row r;
            r.kind = Row::Kind::Toggle;
            r.label = m.title + " " + m.version + (m.kind == packs::Kind::Dlc ? " (DLC)" : "");
            r.format = m.description;
            bool* on = &m_modOn[k];
            r.b = [on] { return on; };
            const std::string id = m.id;
            r.onChange = [this, scripts, id, on] {
                scripts->mods().list.setEnabled(id, *on);
                std::string error;
                if (!scripts->applyMods(&error)) log::get(name())->warn("Mods: {}", error);
            };
            addRow(std::move(r));
            // The switch itself says on or off; a note only when a pack that is
            // on still didn't load, saying why.
            Row note;
            note.kind = Row::Kind::Note;
            note.live = [scripts, id] { return scripts->mods().whyNot(id); };
            note.visible = [scripts, id] {
                const Mods& now = scripts->mods();
                return !now.mounted(id) && !now.whyNot(id).empty();
            };
            addRow(std::move(note));
            if (k > 0) {
                // Reordering (ENG-G14): this pack loads before the one above it, so that one's files win.
                std::vector<std::string> order;
                order.reserve(shown.size());
                for (const packs::PackManifest* each : shown) order.push_back(each->id);
                button("Load before " + shown[k - 1]->title, [this, scripts, order, k] {
                    Mods& now = scripts->mods();
                    for (size_t i = 0; i < order.size(); ++i) now.list.move(order[i], i); // the list holds every pack, in this order
                    now.list.move(order[k], k - 1);
                    std::string error;
                    if (!scripts->applyMods(&error)) log::get(name())->warn("Mods: {}", error);
                    m_dirty = true; // drawn again in the new order
                });
            }
        }
        for (const packs::Problem& p : mods.problems) {
            Row note;
            note.kind = Row::Kind::Note;
            note.label = p.pack + ": " + p.message; // fixed text: no live function needed
            addRow(std::move(note));
        }
        button("Back", [this] { back(); });
        break;
    }
    case Page::Modes:
        subtitle = "Choose a game";
        for (const Mode& m : m_modes) {
            Row r;
            r.kind = Row::Kind::Button;
            r.label = m.label;
            r.format = m.description; // shown under the menu while focused
            const std::string id = m.id;
            r.onChange = [play, id] { play(id); };
            addRow(std::move(r));
        }
        button("Back", [this] { back(); });
        break;
    case Page::Pause: {
        title = "Paused";
        subtitle.clear();
        Row note;
        note.kind = Row::Kind::Text;
        note.live = [this] { return isOnline() ? std::string("Online: the game keeps running while this menu is open.") : std::string(); };
        addRow(std::move(note));
        button("Resume", [this] { closeMenu(); });
        addGameRows(m_gameRows, m_pauseRows.m_rows);
        if (m_panel && m_panel->hasContent()) {
            // The demo's own panel, live: the game runs while it's used.
            button("Demo settings", [this] {
                closeMenu();
                m_panel->setState(DemoPanelModule::State::Active);
            });
        }
        button("Settings", [push] { push(Page::Settings); });
        button("Controls", [push] { push(Page::Controls); });
        if (auto* scripts = m_app->getModule<ScriptModule>(); scripts && !scripts->mods().found.empty()) button("Mods", [push] { push(Page::Mods); });
        button("Main menu", [this] {
            closeMenu();
            if (onMainMenu) onMainMenu();
            showTitle();
        });
        button("Quit", [this] { m_app->window().requestClose(); });
        break;
    }
    case Page::Settings: {
        // Tabs of rows drawn from the settings catalog (kke/SettingsCatalog.h), then the game's own
        // (settings(), addGameSetting(), Lua's settings.add): every row has a hint under the menu.
        title = "Settings";
        subtitle.clear();
        m_choiceIndex.clear();
        loadGameValues(s);
        if (!tabHasRows(m_settingsTab)) m_settingsTab = SettingsTab::Display;
        if (m_confirmLeft < 0.0f) m_confirmBefore = s.graphics;
        addSettingsTab(m_settingsTab, s);
        heading("");
        if (m_settingsTab == SettingsTab::Controls) {
            button("Change buttons", [push] { push(Page::Controls); });
            m_rows.back().hint = "Which key or button does what, for the keyboard and mouse or a controller.";
            m_rows.back().detail = Row::Detail::Both;
            addTouchRows();
            heading("");
        }
        button("Defaults", [this, &s] {
            const std::map<std::string, std::string> custom = s.custom;
            s = m_app->targetDefaultSettings();
            s.custom = custom;
            for (const GameSetting& g : m_gameSettings) s.custom.erase(g.key); // the game's own back to its defaults too
            loadGameValues(s);
            settingChanged("", false);
        });
        m_rows.back().hint = "Every setting back to how this device starts.";
        button("Back", [this] { back(); });
        break;
    }
    case Page::Controls: {
        title = "Controls";
        subtitle.clear();
        if (m_input && m_input->promptStyle() != PromptStyle::Keyboard && m_controlsDevice == 0 && !m_bindingsChanged) m_controlsDevice = 1;
        {
            Row r;
            r.kind = Row::Kind::Choice;
            r.label = "Buttons of";
            r.options = { "Keyboard and mouse", "Controller" };
            r.i = [this] { return &m_controlsDevice; };
            r.onChange = [this] { m_dirty = true; };
            r.visible = [this] { return !m_wide; }; // full screen: both columns side by side
            addRow(std::move(r));
        }
        if (m_input) {
            const InputMap& map = m_input->map(0);
            std::string category;
            for (const std::string& id : remappable(map)) {
                const ActionDef* a = map.action(id);
                if (a->category != category) {
                    category = a->category;
                    std::string upper = category;
                    for (char& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                    heading(upper);
                    m_rows.back().visible = [this] { return m_search.empty(); };
                }
                Row r;
                r.kind = Row::Kind::Binding;
                r.label = a->label.empty() ? a->id : a->label;
                r.action = a->id;
                r.category = a->category;
                r.hint = m_wide ? "Pick a box with Left and Right or the mouse, press Enter, then the new key or button."
                                : "Press Enter, then the new key or button.";
                r.visible = [this, label = tr(r.label), rowCategory = r.category] { return searchMatches(label, rowCategory, m_search); };
                addRow(std::move(r));
            }
        }
        heading("");
        // On-screen sticks and buttons: move, resize and rebind them on the game itself.
        if (m_input) button("Touch controls", [this] { startTouchEdit(); });
        if (m_input) m_rows.back().detail = Row::Detail::Touch;
        button("Reset to defaults", [this] {
            for (int p = 0; m_input && p < m_input->players(); ++p) m_input->map(p).restoreDefaults();
            definePauseAction();
            m_bindingsChanged = true;
        });
        if (m_advanced) button("Advanced", [this] {
            closeMenu();
            m_advanced();
        });
        button("Back", [this] { back(); });
        break;
    }
    }
    if (!m_doc || !m_rowsEl) return;
    // Land on the first row that does something.
    if (m_focus >= m_rows.size() || !m_rows[m_focus].focusable())
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].focusable()) {
                m_focus = i;
                break;
            }
    std::string rml;
    bool headed = false; // the full-screen binding table's column titles
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const Row& r = m_rows[i];
        const std::string id = std::to_string(i);
        const std::string attrs = kke::concat("id=\"r", id, "\" data-row=\"", id, "\"");
        if (!r.locked.empty() && r.kind >= Row::Kind::SliderF) {
            rml += "<div class=\"item locked\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\">" + escapeRmlText(r.locked) +
                   "</span></div>";
            continue;
        }
        switch (r.kind) {
        case Row::Kind::Heading:
            if (m_wide && m_page == Page::Controls && !headed && !r.label.empty()) { // the table's titles above its first group
                const bool keys = m_controlsDevice == 0;
                rml += "<div class=\"colhead\"><span class=\"cact\">" + escapeRmlText(tr("ACTION")) + "</span><span>" +
                       escapeRmlText(tr(keys ? "KEY" : "BUTTON")) + "</span><span>" + escapeRmlText(tr(keys ? "SECOND KEY" : "SECOND BUTTON")) +
                       "</span><span>" + escapeRmlText(tr("PRESS TYPE")) + "</span></div>";
                headed = true;
            }
            rml += "<div class=\"heading\" " + attrs + ">" + escapeRmlText(r.label) + "</div>";
            break;
        case Row::Kind::Text:
        case Row::Kind::Note:
            kke::append(rml, "<div class=\"text\" ", attrs, "><span id=\"v", id, "\"></span></div>");
            break;
        case Row::Kind::Button:
            rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "</div>";
            break;
        case Row::Kind::Toggle:
            kke::append(rml, "<div class=\"item\" ", attrs, ">", escapeRmlText(r.label), "<span class=\"value\"><span class=\"box\" id=\"v", id, "\"></span></span></div>");
            break;
        case Row::Kind::Choice:
            rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\">" + DemoPanelModule::stepperRml(id) +
                   "</span></div>";
            break;
        case Row::Kind::SliderF:
        case Row::Kind::SliderI:
            kke::append(rml, "<div class=\"item\" ", attrs, ">", escapeRmlText(r.label), "<span class=\"value\" id=\"v", id, "\"></span><div class=\"bar\" id=\"b", id, "\"><div class=\"fill\" id=\"f", id, "\"></div></div></div>");
            break;
        case Row::Kind::Binding:
            if (m_wide) {
                // The table: the action, its two keys and its press type (onClick: data-col).
                if (!headed) {
                    const bool keys = m_controlsDevice == 0;
                    rml += "<div class=\"colhead\"><span class=\"cact\">" + escapeRmlText(tr("ACTION")) + "</span><span>" +
                           escapeRmlText(tr(keys ? "KEY" : "BUTTON")) + "</span><span>" + escapeRmlText(tr(keys ? "SECOND KEY" : "SECOND BUTTON")) +
                           "</span><span>" + escapeRmlText(tr("PRESS TYPE")) + "</span></div>";
                }
                headed = true;
                rml += "<div class=\"item brow\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\"><span class=\"cell\" data-col=\"0\" id=\"v" +
                       id + "\"></span><span class=\"cell\" data-col=\"1\" id=\"k" + id + "\"></span><span class=\"cell trig\" data-col=\"2\" id=\"t" + id +
                       "\"></span></span></div>";
            } else
                rml += "<div class=\"item\" " + attrs + ">" + escapeRmlText(r.label) + "<span class=\"value\" id=\"v" + id + "\"></span></div>";
            break;
        }
    }
    m_rowsEl->SetInnerRML(rml);
    for (size_t i = 0; i < m_rows.size(); ++i) {
        const std::string id = std::to_string(i);
        m_rows[i].el = m_doc->GetElementById("r" + id);
        m_rows[i].value = m_doc->GetElementById("v" + id);
        m_rows[i].value2 = m_doc->GetElementById("k" + id);
        m_rows[i].value3 = m_doc->GetElementById("t" + id);
        m_rows[i].countEl = m_doc->GetElementById("c" + id);
        m_rows[i].shownCount.clear();
        m_rows[i].shown2.clear();
        m_rows[i].shown3.clear();
        m_rows[i].fill = m_doc->GetElementById("f" + id);
        m_rows[i].shown.clear();
        m_rows[i].shownFill = -1.0f;
        // The widest choice sizes the row (fitMenuWidth), not the one shown now.
        if (m_rows[i].kind == Row::Kind::Choice && m_rows[i].value && m_rows[i].locked.empty()) {
            std::string all;
            for (const std::string& o : m_rows[i].options) all += (all.empty() ? "" : "\n") + o;
            m_rows[i].value->SetAttribute("data-options", all);
        }
    }
    m_fitDirty = true;
    if (Rml::Element* e = m_doc->GetElementById("brand")) e->SetInnerRML(escapeRmlText(m_brand));
    if (Rml::Element* e = m_doc->GetElementById("title")) e->SetInnerRML(escapeRmlText(title));
    if (Rml::Element* e = m_doc->GetElementById("subtitle")) {
        e->SetInnerRML(prompts(subtitle));
        e->SetClass("hidden", subtitle.empty());
    }
    if (Rml::Element* e = m_doc->GetElementById("tabs")) {
        const std::string tabs = tabsRml();
        e->SetInnerRML(tabs);
        e->SetClass("hidden", tabs.empty());
    }
    m_hintShown.clear();
    m_aboutShown = "-";
    m_detailShown = "-";
    // KKE_MAIN_MENU=settings:tab:n (screenshots): the n-th row that does something.
    if (m_openFocus >= 0) {
        int n = m_openFocus;
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].focusable() && rowVisible(m_rows[i]) && n-- == 0) m_focus = i;
        m_openFocus = -1;
    }
}

bool GameShellModule::rowVisible(const Row& r) const {
    if (r.visible && !r.visible()) return false;
    if (r.kind == Row::Kind::Text && r.live && r.live().empty()) return false;
    return true;
}

std::string GameShellModule::menuHintText(HintDevice device, bool bindings, bool settingsPage, bool canGoBack) {
    if (device == HintDevice::Touch) return tr("Tap a row to choose it");
    if (device == HintDevice::Keyboard && bindings)
        return "{key:PageUp}{key:PageDown} " + tr("keyboard or controller") + "  ·  " + tr("type to search") + "  ·  {key:Left}{key:Right} " +
               tr("column") + "  {key:Enter} " + tr("change") + "  {key:Delete} " + tr("clear") + "  {key:Escape} " + tr("back");
    if (bindings)
        return "{ui.prev}{ui.next} " + tr("keyboard or controller") + "  {ui.left}{ui.right} " + tr("column") + "  {ui.accept} " + tr("change") +
               "  {ui.back} " + tr("back");
    if (device == HintDevice::Keyboard)
        return (settingsPage ? "{key:Q}{key:E} " + tr("tab") + "  " : std::string()) + "{key:Up}{key:Down} " + tr("choose") + "  {key:Left}{key:Right} " +
               tr("change") + "  {key:Enter} " + tr("select") + (canGoBack ? "  {key:Escape} " + tr("back") : "");
    return (settingsPage ? "{ui.prev}{ui.next} " + tr("tab") + "  " : std::string()) + "{ui.up}{ui.down} " + tr("choose") + "  {ui.left}{ui.right} " +
           tr("change") + "  {ui.accept} " + tr("select") + (canGoBack ? "  {ui.back} " + tr("back") : "");
}

std::string GameShellModule::prompts(const std::string& text) const {
    return m_input ? m_input->promptText(text) : escapeRmlText(text);
}

std::string GameShellModule::bindingText(const std::string& action) const { return bindingText(action, deviceClass()); }

std::string GameShellModule::bindingText(const std::string& action, DeviceClass cls) const {
    if (!m_input) return {};
    PromptStyle style = PromptStyle::Keyboard;
    if (cls == DeviceClass::Controller) {
        style = m_input->promptStyle(0);
        if (!isPadStyle(style)) style = PromptStyle::Xbox;
    }
    const ButtonPrompts& p = m_input->prompts();
    const std::vector<ButtonPrompts::Glyph> glyphs = p.actionGlyphs(style, m_input->map(0), action);
    return glyphs.empty() ? std::string("not set") : p.rml(glyphs);
}

void GameShellModule::refresh() {
    if (!m_doc) return;
    // The window changed shape or the player picked another layout: the page again, laid out anew.
    if (wantWide() != m_wide) m_dirty = true;
    // Rows that come and go.
    bool focusLost = false;
    for (size_t i = 0; i < m_rows.size(); ++i) {
        Row& r = m_rows[i];
        if (!r.el) continue;
        const bool vis = rowVisible(r);
        if (r.el->IsClassSet("hidden") == vis) m_fitDirty = true; // a row came or went
        r.el->SetClass("hidden", !vis);
        r.el->SetClass("focused", i == m_focus && vis);
        if (!vis) {
            focusLost |= i == m_focus;
            continue;
        }
        if (!r.locked.empty()) continue; // its text is set once, in buildPage
        std::string shown;
        float fill = -1.0f;
        switch (r.kind) {
        case Row::Kind::Text:
        case Row::Kind::Note:
            shown = prompts(r.live ? r.live() : r.label); // a fixed note keeps its text in label
            break;
        case Row::Kind::Toggle:
            shown = (r.b && r.b() && *r.b()) ? "on" : "off";
            break;
        case Row::Kind::Choice: {
            const int v = r.i && r.i() ? *r.i() : -1;
            const int count = static_cast<int>(r.options.size());
            shown = v >= 0 && v < count ? escapeRmlText(r.options[static_cast<size_t>(v)]) : "-";
            std::string at = DemoPanelModule::positionText(v, count);
            if (r.countEl && at != r.shownCount) {
                r.countEl->SetInnerRML(escapeRmlText(at));
                r.shownCount = std::move(at);
                m_fitDirty = true;
            }
            break;
        }
        case Row::Kind::SliderF: {
            const float v = r.f && r.f() ? *r.f() : r.min;
            shown = escapeRmlText(DemoPanelModule::formatValue(r.format, v));
            fill = r.max > r.min ? (v - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::SliderI: {
            const int v = r.i && r.i() ? *r.i() : 0;
            shown = escapeRmlText(r.format.empty() ? std::to_string(v) : DemoPanelModule::formatValue(r.format, static_cast<float>(v)));
            fill = r.max > r.min ? (static_cast<float>(v) - r.min) / (r.max - r.min) : 0.0f;
            break;
        }
        case Row::Kind::Binding:
            shown = m_wide ? slotText(r.action, deviceClass(), 0) : bindingText(r.action);
            if (r.value2 && r.value3) {
                const std::string second = slotText(r.action, deviceClass(), 1);
                if (second != r.shown2) {
                    r.shown2 = second;
                    r.value2->SetInnerRML(second);
                }
                std::string type = "-";
                if (m_input) {
                    const std::vector<size_t> slots = slotsOf(m_input->map(0), r.action, deviceClass());
                    if (!slots.empty())
                        type = "<span class=\"arrow\" data-dir=\"-1\">&lt; </span>" +
                               escapeRmlText(tr(pressTypeName(m_input->map(0).bindings()[slots.front()].trigger))) +
                               "<span class=\"arrow\" data-dir=\"1\"> &gt;</span>";
                }
                if (type != r.shown3) {
                    r.shown3 = type;
                    r.value3->SetInnerRML(type);
                }
                // The box Enter acts on: the focused row's, in the picked column.
                if (r.value) r.value->SetClass("on", i == m_focus && m_bindCol == 0);
                r.value2->SetClass("on", i == m_focus && m_bindCol == 1);
                r.value3->SetClass("on", i == m_focus && m_bindCol == 2);
            }
            break;
        default:
            continue;
        }
        if (r.value && shown != r.shown) {
            r.shown = shown;
            if (r.kind == Row::Kind::Toggle) r.value->SetClass("on", shown == "on");
            else {
                r.value->SetInnerRML(shown);
                m_fitDirty = true;
            }
        }
        if (r.fill && fill >= 0.0f && std::abs(fill - r.shownFill) > 1e-4f) {
            r.shownFill = fill;
            char pct[32];
            std::snprintf(pct, sizeof(pct), "%.2f%%", static_cast<double>(std::clamp(fill, 0.0f, 1.0f) * 100.0f));
            r.fill->SetProperty("width", pct);
        }
    }
    if (focusLost) move(1);

    // Rows as wide as their text (a long monitor name), again when the window or the menu size changes.
    if (Rml::Context* ctx = m_doc->GetContext()) {
        const int widthPx = ctx->GetDimensions().x;
        const float dp = ctx->GetDensityIndependentPixelRatio();
        if (widthPx != m_fitWidthPx || dp != m_fitDp) m_fitDirty = true;
        if (m_fitDirty) {
            m_fitWidthPx = widthPx;
            m_fitDp = dp;
            m_fitDirty = false;
            MenuWidth w = m_menuWidth;
            if (bindingsView()) { // the table: the whole width under the map
                w.width = std::max(w.width, static_cast<float>(widthPx) / std::max(dp, 0.01f) * 0.88f - 60.0f);
                w.grow = false;
                w.maxScreen = 0.9f;
            } else if (m_wide) { // half the screen for the rows, the rest for the pane
                w.width = std::max(w.width, 640.0f); // the tabs on one line
                w.maxScreen = std::min(w.maxScreen, 0.5f);
            }
            fitMenuWidth(m_doc, w);
        }
    }

    // The line at the bottom: how to use the menu with what the player holds,
    // or what the focused game mode is.
    std::string hint;
    if (m_focus < m_rows.size() && !m_rows[m_focus].format.empty() && m_page == Page::Modes) hint = escapeRmlText(m_rows[m_focus].format) + "<br/>";
    const PromptStyle style = m_input ? m_input->promptStyle() : PromptStyle::Keyboard;
    const HintDevice device = style == PromptStyle::Touch ? HintDevice::Touch : style == PromptStyle::Keyboard ? HintDevice::Keyboard : HintDevice::Controller;
    const std::string line = menuHintText(device, bindingsView(), m_page == Page::Settings, m_page != Page::Title);
    hint += device == HintDevice::Touch ? escapeRmlText(line) : prompts(line);
    if (hint != m_hintShown) {
        m_hintShown = hint;
        if (Rml::Element* e = m_doc->GetElementById("hint")) e->SetInnerRML(hint);
    }
    // What the focused row does (Kees: a tooltip on everything).
    {
        std::string about;
        if (m_focus < m_rows.size() && rowVisible(m_rows[m_focus])) {
            const Row& r = m_rows[m_focus];
            about = tr(r.hint); // a catalog row's is in the player's words already; a game row's gets them here
            if (bindingsView() && r.kind == Row::Kind::Binding && m_bindCol == 2)
                about = tr("Press: the moment it goes down. While held: as long as it is down. Release: when it comes up. Hold: after holding it a "
                           "moment. Tap: a short press. Double tap: two quick presses. Toggle: one press on, the next off.");
            if (!r.locked.empty()) about = tr("Not on this renderer.") + " " + about;
        }
        if (about != m_aboutShown) {
            m_aboutShown = about;
            if (Rml::Element* e = m_doc->GetElementById("about")) e->SetInnerRML(escapeRmlText(about));
        }
        // Full screen: the pane on the right says it all again, bigger, with every choice.
        if (bindingsView()) {
            const std::string head = bindingsHeadRml();
            if (head != m_bheadShown) {
                m_bheadShown = head;
                if (Rml::Element* e = m_doc->GetElementById("bhead")) e->SetInnerRML(head);
            }
            const std::string action = m_focus < m_rows.size() ? m_rows[m_focus].action : std::string();
            const std::string map = m_controlsDevice == 0 ? keyboardMapRml(action, false) : controllerMapRml(action, false);
            if (map != m_mapShown) {
                m_mapShown = map;
                if (Rml::Element* e = m_doc->GetElementById("mapbar")) e->SetInnerRML(map);
            }
        }
        const std::string detail = m_wide && !bindingsView() ? detailRml() : std::string();
        if (detail != m_detailShown) {
            m_detailShown = detail;
            if (Rml::Element* e = m_doc->GetElementById("detail")) e->SetInnerRML(detail);
        }
    }
    if (Rml::Element* c = m_doc->GetElementById("confirm")) {
        const bool asking = m_confirmLeft >= 0.0f;
        if (asking != m_confirmShown) {
            m_confirmShown = asking;
            c->SetProperty("display", asking ? "block" : "none");
        }
        if (asking)
            if (Rml::Element* t = m_doc->GetElementById("confirmtext")) {
                const bool keys = !m_input || m_input->promptStyle() == PromptStyle::Keyboard;
                const int left = static_cast<int>(std::ceil(m_confirmLeft));
                const std::string text = escapeRmlText(tr("Keep these display settings?")) + "<br/><span>" +
                                         escapeRmlText(tr("Going back in") + " " + std::to_string(left) + " s") + "</span><br/>" +
                                         "<span class=\"answer\" data-confirm=\"1\">" + prompts(keys ? "{key:Enter}" : "{ui.accept}") + " " +
                                         escapeRmlText(tr("Keep")) + "</span><span class=\"answer\" data-confirm=\"0\">" +
                                         prompts(keys ? "{key:Escape}" : "{ui.back}") + " " + escapeRmlText(tr("Go back")) + "</span>";
                if (text != m_confirmText) {
                    m_confirmText = text;
                    t->SetInnerRML(text);
                }
            }
    }
    if (Rml::Element* c = m_doc->GetElementById("capture")) {
        const bool capturing = !m_capture.empty();
        c->SetProperty("display", capturing ? "block" : "none");
        if (capturing)
            if (Rml::Element* t = m_doc->GetElementById("capturetext")) {
                const ActionDef* a = m_input ? m_input->map(0).action(m_capture) : nullptr;
                const std::string what = a ? (a->label.empty() ? a->id : a->label) : m_capture;
                const std::string device = deviceClass() == DeviceClass::KeyboardMouse ? "a key or a mouse button" : "a button on the controller";
                const std::string cancel = deviceClass() == DeviceClass::KeyboardMouse ? "Esc" : "Start";
                t->SetInnerRML(escapeRmlText("Press " + device + " for " + what) + "<br/><span>" + escapeRmlText(cancel + " keeps it as it was") + "</span>");
            }
    }
}

void GameShellModule::move(int direction) {
    std::vector<size_t> focusable;
    for (size_t i = 0; i < m_rows.size(); ++i)
        if (m_rows[i].focusable() && rowVisible(m_rows[i])) focusable.push_back(i);
    if (focusable.empty()) return;
    auto it = std::find(focusable.begin(), focusable.end(), m_focus);
    int at = it == focusable.end() ? 0 : static_cast<int>(it - focusable.begin()) + direction;
    if (it == focusable.end() && direction < 0) at = static_cast<int>(focusable.size()) - 1;
    at = DemoPanelModule::cycle(at, static_cast<int>(focusable.size()), 0);
    m_focus = focusable[static_cast<size_t>(at)];
    if (m_focus < m_rows.size() && m_rows[m_focus].el) m_rows[m_focus].el->ScrollIntoView(false);
}

void GameShellModule::change(int direction) {
    if (m_focus >= m_rows.size()) return;
    Row& r = m_rows[m_focus];
    switch (r.kind) {
    case Row::Kind::SliderF:
        if (float* v = r.f ? r.f() : nullptr) {
            const float nv = DemoPanelModule::stepValue(*v, r.min, r.max, r.step, direction);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::SliderI:
        if (int* v = r.i ? r.i() : nullptr) {
            const int step = std::max(1, static_cast<int>(r.step));
            const int nv = std::clamp(*v + direction * step, static_cast<int>(r.min), static_cast<int>(r.max));
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
        break;
    case Row::Kind::Choice:
        if (int* v = r.i ? r.i() : nullptr) {
            *v = DemoPanelModule::cycle(*v, static_cast<int>(r.options.size()), direction);
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Toggle:
        press();
        break;
    case Row::Kind::Binding:
        if (m_wide) m_bindCol = std::clamp(m_bindCol + direction, 0, 2); // the box Enter acts on
        break;
    default:
        break;
    }
}

void GameShellModule::press() {
    if (m_focus >= m_rows.size()) return;
    Row& r = m_rows[m_focus];
    switch (r.kind) {
    case Row::Kind::Toggle:
        if (bool* v = r.b ? r.b() : nullptr) {
            *v = !*v;
            if (r.onChange) r.onChange();
        }
        break;
    case Row::Kind::Choice:
        change(1);
        break;
    case Row::Kind::Button: {
        // The callback may rebuild the rows (a new page): copy it first.
        const std::function<void()> fn = r.onChange;
        if (fn) fn();
        break;
    }
    case Row::Kind::Binding:
        if (m_wide && m_bindCol == 2) { // the press type: the next one
            if (!m_input) break;
            const std::vector<size_t> slots = slotsOf(m_input->map(0), r.action, deviceClass());
            if (slots.empty()) break;
            const std::vector<Trigger>& types = pressTypes();
            const auto at = std::find(types.begin(), types.end(), m_input->map(0).bindings()[slots.front()].trigger);
            const int k = at == types.end() ? 0 : static_cast<int>(at - types.begin());
            const Trigger next = types[static_cast<size_t>(DemoPanelModule::cycle(k, static_cast<int>(types.size()), m_pressDir))];
            for (int p = 0; p < m_input->players(); ++p) m_bindingsChanged |= setPressType(m_input->map(p), r.action, deviceClass(), next);
            m_pressDir = 1;
            break;
        }
        m_captureSlot = m_wide ? m_bindCol : -1;
        startCapture(r.action);
        break;
    default:
        break;
    }
}

void GameShellModule::back() {
    if (!m_capture.empty()) {
        finishCapture(nullptr);
        return;
    }
    if (m_page == Page::Settings && m_settingsChanged) {
        saveSettings();
        m_settingsChanged = false;
    }
    if ((m_page == Page::Controls || m_page == Page::Settings) && m_bindingsChanged && m_input) { // Settings: the touch rows
        m_input->save();
        m_bindingsChanged = false;
    }
    if (!m_stack.empty()) {
        const Page from = m_page;
        m_page = m_stack.back();
        m_stack.pop_back();
        m_dirty = true;
        m_focus = 0;
        buildPage();
        // Back on the row that led to the page we left.
        const char* label = from == Page::Settings ? "Settings" : from == Page::Controls ? "Controls" : from == Page::Modes ? "Play" : from == Page::Mods ? "Mods" : "";
        for (size_t i = 0; i < m_rows.size(); ++i)
            if (m_rows[i].label == label) m_focus = i;
        return;
    }
    if (m_page == Page::Pause) closeMenu();
}

void GameShellModule::startCapture(const std::string& action) {
    m_capture = action;
    m_captureCooldown = kCaptureCooldown;
}

void GameShellModule::finishCapture(const InputSource* source) {
    if (source && m_input) {
        bool any = false;
        for (int p = 0; p < m_input->players(); ++p)
            any |= m_captureSlot >= 0 ? rebindSlot(m_input->map(p), m_capture, deviceClass(), *source, m_captureSlot)
                                      : rebind(m_input->map(p), m_capture, deviceClass(), *source);
        m_bindingsChanged |= any;
    }
    m_capture.clear();
    m_captureCooldown = kCaptureCooldown;
    for (int p = 0; m_input && p < m_input->players(); ++p) m_input->map(p).resetStates();
}

void GameShellModule::captureEvent(const SDL_Event& e) {
    const bool keys = deviceClass() == DeviceClass::KeyboardMouse;
    if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
        if (e.key.key == SDLK_ESCAPE) {
            finishCapture(nullptr);
        } else if (keys) {
            const InputSource s = InputModule::key(e.key.scancode);
            finishCapture(&s);
        }
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && keys) {
        const InputSource s = InputModule::mouse(e.button.button);
        finishCapture(&s);
    } else if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && !keys) {
        if (e.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
            finishCapture(nullptr);
        } else {
            const InputSource s = InputModule::pad(static_cast<SDL_GamepadButton>(e.gbutton.button));
            finishCapture(&s);
        }
    } else if (e.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && !keys &&
               (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || e.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) && e.gaxis.value > 20000) {
        const InputSource s = InputModule::padAxis(static_cast<SDL_GamepadAxis>(e.gaxis.axis), 1);
        finishCapture(&s);
    }
}

void GameShellModule::setSliderFromMouse(size_t index, float mouseX) {
    if (index >= m_rows.size() || !m_doc) return;
    Row& r = m_rows[index];
    Rml::Element* bar = m_doc->GetElementById("b" + std::to_string(index));
    if (!bar) return;
    const float left = bar->GetAbsoluteLeft() + bar->GetClientLeft();
    const float width = bar->GetClientWidth();
    if (width <= 0.0f) return;
    const float t = std::clamp((mouseX - left) / width, 0.0f, 1.0f);
    if (r.kind == Row::Kind::SliderF) {
        if (float* v = r.f ? r.f() : nullptr) {
            const float nv = DemoPanelModule::stepValue(r.min + t * (r.max - r.min), r.min, r.max, r.step, 0);
            if (nv != *v) {
                *v = nv;
                if (r.onChange) r.onChange();
            }
        }
    } else if (int* v = r.i ? r.i() : nullptr) {
        const int step = std::max(1, static_cast<int>(r.step));
        const int nv = static_cast<int>(std::lround((r.min + t * (r.max - r.min)) / static_cast<float>(step))) * step;
        if (nv != *v) {
            *v = std::clamp(nv, static_cast<int>(r.min), static_cast<int>(r.max));
            if (r.onChange) r.onChange();
        }
    }
}

void GameShellModule::onHover(Rml::Element* target) {
    // Only a mouse that moved: rows drawn again under a resting pointer (a new tab) must not take the
    // controller's or the keyboard's focus.
    if (!m_mouseMoved || m_page == Page::None || !m_capture.empty() || m_confirmLeft >= 0.0f || m_dragRow >= 0) return;
    for (Rml::Element* el = target; el; el = el->GetParentNode())
        if (el->HasAttribute("data-row")) {
            const size_t index = static_cast<size_t>(el->GetAttribute<int>("data-row", -1));
            if (index < m_rows.size() && m_rows[index].focusable()) m_focus = index;
            return;
        }
}

void GameShellModule::onClick(Rml::Element* target, float mouseX, bool down) {
    if (!target || m_page == Page::None || !m_capture.empty()) return;
    for (Rml::Element* el = target; el && !down; el = el->GetParentNode()) {
        if (el->HasAttribute("data-confirm")) {
            confirmDisplay(el->GetAttribute<int>("data-confirm", 0) == 1);
            return;
        }
        if (el->HasAttribute("data-pick") && m_focus < m_rows.size() && m_confirmLeft < 0.0f) {
            // The pane's list of choices (full screen): that one, for the focused row.
            Row& r = m_rows[m_focus];
            const int k = el->GetAttribute<int>("data-pick", 0);
            if (r.kind == Row::Kind::Choice && r.i && r.i() && k >= 0 && k < static_cast<int>(r.options.size()) && *r.i() != k) {
                *r.i() = k;
                if (r.onChange) r.onChange();
            } else if (r.kind == Row::Kind::Toggle && r.b && r.b() && *r.b() != (k == 1)) {
                *r.b() = k == 1;
                if (r.onChange) r.onChange();
            }
            return;
        }
        if (el->HasAttribute("data-devtab") && bindingsView()) {
            const int d = el->GetAttribute<int>("data-devtab", 0);
            if (d != m_controlsDevice) switchTab(1);
            return;
        }
        if (el->HasAttribute("data-tab") && m_page == Page::Settings) {
            const int k = el->GetAttribute<int>("data-tab", 0);
            if (k >= 0 && k < kSettingsTabCount && static_cast<SettingsTab>(k) != m_settingsTab) {
                m_settingsTab = static_cast<SettingsTab>(k);
                m_dirty = true;
                m_focus = 0;
            }
            return;
        }
    }
    if (m_confirmLeft >= 0.0f) return;
    int dir = 0;
    Rml::Element* rowEl = target;
    int dev = -1;
    for (; rowEl && !rowEl->HasAttribute("data-row"); rowEl = rowEl->GetParentNode()) {
        if (dir == 0 && rowEl->HasAttribute("data-dir")) dir = rowEl->GetAttribute<int>("data-dir", 1);
        if (dev < 0 && rowEl->HasAttribute("data-col")) dev = rowEl->GetAttribute<int>("data-col", 0);
    }
    if (!rowEl) return;
    const size_t index = static_cast<size_t>(rowEl->GetAttribute<int>("data-row", -1));
    if (index >= m_rows.size() || !m_rows[index].focusable()) return;
    m_focus = index;
    const Row::Kind kind = m_rows[index].kind;
    if (kind == Row::Kind::SliderF || kind == Row::Kind::SliderI) {
        if (down) {
            m_dragRow = static_cast<long long>(index);
            setSliderFromMouse(index, mouseX);
        }
        return;
    }
    if (down) return;
    if (kind == Row::Kind::Binding && dev >= 0) { // the box clicked, full screen; a press type's arrows step it either way
        m_bindCol = dev;
        if (dev == 2 && dir < 0) m_pressDir = -1;
    }
    if (kind == Row::Kind::Choice) change(dir == 0 ? 1 : dir);
    else press();
}

void GameShellModule::onEvent(const SDL_Event& e) {
    if (!m_app) return;
    if (!m_capture.empty()) {
        captureEvent(e);
        return;
    }
    if (m_touchEditing) {
        // The touch layout's own bar has the screen; Esc or B is Done.
        if ((e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_ESCAPE) ||
            (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && e.gbutton.button == SDL_GAMEPAD_BUTTON_EAST))
            m_input->editTouch(false);
        return;
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION) {
        m_mouseMoved = true;
        // RmlUi may have moved its hover before this module heard the motion: the row under it now.
        if (m_doc && m_doc->GetContext()) onHover(m_doc->GetContext()->GetHoverElement());
    }
    if (e.type == SDL_EVENT_MOUSE_MOTION && m_dragRow >= 0) {
        const UiModule* ui = m_app->getModule<UiModule>();
        if (ui) setSliderFromMouse(static_cast<size_t>(m_dragRow), ui->toContext(glm::vec2(e.motion.x, e.motion.y)).x);
    } else if (e.type == SDL_EVENT_MOUSE_BUTTON_UP) {
        m_dragRow = -1;
    }

    // Opening the pause menu: Start or Select on any controller, Esc on the
    // keyboard. In the lobby Start starts the game and Esc steps back, so
    // there only Select opens it (and the lobby's own Menu row).
    if (m_page == Page::None) {
        if (blockPause && blockPause()) return;
        const bool inLobby = m_lobby && m_lobby->isOpen();
        bool open = false;
        if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
            open = (e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK && !(selectIsTheGames && selectIsTheGames())) ||
                   (e.gbutton.button == SDL_GAMEPAD_BUTTON_START && !inLobby && !(startIsTheGames && startIsTheGames()));
        else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat)
            open = e.key.key == SDLK_ESCAPE && !inLobby;
        if (open) openPause();
        return;
    }

    // In a menu: Start / Select on the pause page go back to the game.
    if (e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && m_stack.empty() && m_page == Page::Pause &&
        (e.gbutton.button == SDL_GAMEPAD_BUTTON_START || e.gbutton.button == SDL_GAMEPAD_BUTTON_BACK)) {
        closeMenu();
        return;
    }
    if (e.type != SDL_EVENT_KEY_DOWN) return;
    if (m_confirmLeft >= 0.0f) {
        if (e.key.repeat) return;
        if (e.key.key == SDLK_RETURN || e.key.key == SDLK_KP_ENTER || e.key.key == SDLK_SPACE) confirmDisplay(true);
        else if (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_BACKSPACE) confirmDisplay(false);
        return;
    }
    // The bindings table: letters and digits search, Backspace takes one back, Esc clears the search
    // first, Delete empties the picked key box.
    if (bindingsView()) {
        const SDL_Keycode k = e.key.key;
        const bool plain = (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI)) == 0;
        if (plain && ((k >= SDLK_A && k <= SDLK_Z) || (k >= SDLK_0 && k <= SDLK_9))) {
            if (m_search.size() < 32) m_search += static_cast<char>(k);
            return;
        }
        if ((k == SDLK_BACKSPACE || k == SDLK_ESCAPE) && !m_search.empty()) {
            if (k == SDLK_BACKSPACE) m_search.pop_back();
            else m_search.clear();
            return;
        }
        if (k == SDLK_DELETE && !e.key.repeat && m_focus < m_rows.size() && m_rows[m_focus].kind == Row::Kind::Binding && m_bindCol < 2 && m_input) {
            for (int p = 0; p < m_input->players(); ++p) m_bindingsChanged |= clearSlot(m_input->map(p), m_rows[m_focus].action, deviceClass(), m_bindCol);
            return;
        }
    }
    // The keyboard reaches the menu directly (ui.* are pad-only by default).
    switch (e.key.key) {
    case SDLK_Q:
    case SDLK_PAGEUP:
        if (!e.key.repeat) switchTab(-1);
        break;
    case SDLK_E:
    case SDLK_PAGEDOWN:
        if (!e.key.repeat) switchTab(1);
        break;
    case SDLK_UP: move(-1); break;
    case SDLK_DOWN: move(1); break;
    case SDLK_LEFT: change(-1); break;
    case SDLK_RIGHT: change(1); break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
    case SDLK_SPACE:
        if (!e.key.repeat) press();
        break;
    case SDLK_ESCAPE:
    case SDLK_BACKSPACE:
        if (!e.key.repeat) back();
        break;
    default: break;
    }
}

void GameShellModule::input(float dt) {
    if (!m_input || !m_capture.empty()) return;
    if (m_captureCooldown > 0.0f) {
        m_captureCooldown -= dt;
        return;
    }
    // Any local player's controller drives the menu.
    auto any = [this](const char* action, bool held) {
        for (int p = 0; p < m_input->players(); ++p)
            if (held ? m_input->map(p).held(action) : m_input->map(p).pressed(action)) return true;
        return false;
    };
    if (m_confirmLeft >= 0.0f) {
        if (any("ui.accept", false)) confirmDisplay(true);
        else if (any("ui.back", false)) confirmDisplay(false);
        return;
    }
    if (any("ui.back", false)) {
        back();
        return;
    }
    if (any("ui.accept", false)) {
        press();
        return;
    }
    if (any("ui.prev", false)) switchTab(-1);
    if (any("ui.next", false)) switchTab(1);
    auto repeat = [&](const char* action, float& held, float& at, float first, float every) {
        if (any(action, false)) {
            held = 0.0f;
            at = first;
            return true;
        }
        if (!any(action, true)) return false;
        held += dt;
        if (held < at) return false;
        at += every;
        return true;
    };
    if (repeat("ui.up", m_vHeld[0], m_vRepeatAt[0], 0.4f, 0.12f)) move(-1);
    if (repeat("ui.down", m_vHeld[1], m_vRepeatAt[1], 0.4f, 0.12f)) move(1);
    if (repeat("ui.left", m_held[0], m_repeatAt[0], 0.35f, 0.06f)) change(-1);
    if (repeat("ui.right", m_held[1], m_repeatAt[1], 0.35f, 0.06f)) change(1);
}

void GameShellModule::frameEnd() {
    // The menu covers the game: a click anywhere is the menu's, never the
    // game's (games grab the mouse on a click unless the UI has it). After
    // UiModule's renderUi, which sets the flag from what the mouse is over.
    if (m_page != Page::None && m_app) m_app->setUiCapturesMouse(true);
    m_mouseMoved = false; // RmlUi has sent this frame's hovers (onHover)
    // Scripts hear the menu open and close (hook "Menu"), also on the pause menu, where the
    // game is paused and their Think doesn't run: a script's cards can step aside.
    if (menuOpen() != m_menuWasOpen && m_app) {
        m_menuWasOpen = menuOpen();
        if (auto* scripts = m_app->getModule<ScriptModule>()) scripts->menuChanged(m_menuWasOpen);
    }
}

// The title lists friends hosting this game (LAN or VPN, NetModule's
// search), so joining one is a single press from the main menu.
void GameShellModule::findFriends(float dt) {
    std::vector<HostedGame> found;
#if KKE_SHELL_HAS_NET
    NetModule* net = m_app ? m_app->getModule<NetModule>() : nullptr;
    if (net && m_page == Page::Title && net->role() == NetModule::Role::Offline) {
        if (tickDown(m_searchIn, dt)) {
            net->searchLan();
            m_searchIn = 3.0f;
        }
        for (const NetModule::LanGame& g : net->lanGames())
            if (g.ours) found.push_back({ "Join " + g.hostName + (g.players.empty() ? "" : " (" + g.players + ")"), g.address, g.port });
    } else {
        m_searchIn = 0.0f; // search at once when the title shows again
    }
#else
    (void)dt;
#endif
    if (found == m_friends) return;
    m_friends = std::move(found);
    if (m_page == Page::Title) m_dirty = true;
}

void GameShellModule::frameStart(const UpdateContext& ctx) {
    // frameStart runs while the game is paused too, so the menus work then.
    if (m_lobby && !m_lobbyRowsAdded) {
        // The lobby is a menu of its own: a row there reaches this one.
        m_lobbyRowsAdded = true;
        m_lobby->lobby().addOption({ "shell.menu", "Settings and quit", {}, 0, true, [this] { openPause(); }, {} });
    }
    if (m_openAt > 0.0f && tickDown(m_openAt, ctx.dt)) {
        openPause();
        if (m_openPage == Page::Settings || m_openPage == Page::Controls || m_openPage == Page::Mods) {
            m_stack.push_back(Page::Pause);
            m_page = m_openPage;
            m_dirty = true;
            if (m_openTouchEdit) {
                buildPage();
                startTouchEdit();
                m_openTouchEdit = false;
            }
        }
    }
    if (m_titleAt > 0.0f && tickDown(m_titleAt, ctx.dt) && onTitle()) setFrozen(true);
    findFriends(ctx.dt);
    if (m_touchEditing) {
        if (m_input && m_input->touch().editing()) return;
        m_touchEditing = false; // Done: back to the Controls page
        showDocument(m_doc, true);
        m_dirty = true;
    }
    // The touch controls' pause button opens the menu as Start does.
    if (m_input && m_page == Page::None && !(blockPause && blockPause()) && !(m_lobby && m_lobby->isOpen()) && m_input->touch().takePause())
        openPause();
    if (m_input && m_input->players() != m_players) {
        m_players = m_input->players(); // the lobby added players: their maps get the prompt action too
        definePauseAction();
    }
    // A game's own pause buttons, for controllers that aren't gamepads (a
    // flight stick, a wheel): bound to "shell.open" (the events above only
    // see gamepads and the keyboard).
    if (m_page == Page::None && m_input && m_capture.empty())
        for (int p = 0; p < m_input->players(); ++p)
            if (m_input->map(p).action("shell.open") && m_input->map(p).pressed("shell.open")) {
                openPause();
                break;
            }
    if (m_page == Page::None) return;
    if (m_panel) m_panel->setVisible(false); // a game may show it again meanwhile (online, the game runs)
    // A pause menu opened offline that went online meanwhile (a friend
    // joined): the game runs again.
    if ((m_stack.empty() ? m_page : m_stack.front()) == Page::Pause) setFrozen(!isOnline());
    if (m_confirmLeft >= 0.0f && (m_confirmLeft -= ctx.dt) < 0.0f) {
        m_confirmLeft = 0.0f;
        confirmDisplay(false); // nobody said keep: the screen may be black
    }
    if (m_dirty) buildPage();
    input(ctx.dt);
    if (m_dirty) buildPage();
    refresh();
}

} // namespace kke
