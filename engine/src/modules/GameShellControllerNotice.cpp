// GameShellModule's "controller connected" card (Kees 2026-12-21): a lower third in the bottom right corner that names a
// controller when it comes in or goes. The logic is khy::ControllerNotice (pure, tested); this file only draws it.
#include "khy/modules/GameShellModule.h"

#include "khy/DevTools.h"
#include "khy/Log.h"
#include "khy/Parse.h"
#include "khy/RmlTextSafety.h"
#include "khy/modules/InputModule.h"
#include "khy/modules/UiModule.h"

#include <algorithm>
#include <chrono>
#include <string>

namespace khy {

namespace {

// The card's own page. Every part has an id (and the family a class) so a game's RCSS (setControllerNoticeStyle) can
// restyle any of it. A controller with no picture (a plain pad, a wheel) gets a plain drawn shape instead.
const char* const kControllerNoticeRml = R"(<rml>
<head>
    <title>Controller connected</title>
    <style>
        body { font-family: Noto Sans; width: 100%; height: 100%; pointer-events: none; }
        div { display: block; }
        #ctl-card { position: absolute; right: 24dp; bottom: 48dp; width: 340dp; max-width: 80%; padding: 10dp 14dp;
                    border-radius: 10dp; background-color: #05070ee6; border-right: 4dp #ffcf5c; color: #e8ecf4; }
        #ctl-card.ctl-gone { border-right-color: #8a93ad; }
        #ctl-pic { float: right; width: 64dp; height: 56dp; margin-left: 12dp; text-align: center; }
        #ctl-icon { width: 56dp; height: 56dp; } /* Kenney's pictures are square, white on clear */
        #ctl-title { font-size: 18dp; font-weight: bold; color: #ffffff; }
        #ctl-name { font-size: 14dp; color: #d6dcef; margin-top: 2dp; }
        #ctl-id { font-size: 11dp; color: #8a93ad; margin-top: 3dp; }
        /* The plain shapes: a pad (a body and two sticks), a wheel (a ring and its spoke), anything else (a stick on a base). */
        .ctl-shape { position: relative; width: 64dp; height: 48dp; }
        .ctl-shape div { position: absolute; border: 3dp #e8ecf4; }
        .ctl-padbody { left: 2dp; top: 10dp; width: 54dp; height: 26dp; border-radius: 13dp; }
        .ctl-stickl { left: 14dp; top: 18dp; width: 6dp; height: 6dp; border-radius: 6dp; }
        .ctl-stickr { left: 38dp; top: 18dp; width: 6dp; height: 6dp; border-radius: 6dp; }
        .ctl-ring { left: 10dp; top: 2dp; width: 38dp; height: 38dp; border-radius: 22dp; }
        .ctl-spoke { left: 13dp; top: 21dp; width: 38dp; height: 0dp; border-width: 3dp 0 0 0; }
        .ctl-base { left: 8dp; top: 34dp; width: 42dp; height: 6dp; border-radius: 4dp; }
        .ctl-pole { left: 27dp; top: 8dp; width: 0dp; height: 26dp; border-width: 0 0 0 3dp; }
        .ctl-knob { left: 20dp; top: 0dp; width: 12dp; height: 12dp; border-radius: 8dp; }
    </style>
</head>
<body class="over-menu"><div id="ctl-card"><div id="ctl-pic"></div><div id="ctl-title"></div><div id="ctl-name"></div><div id="ctl-id"></div></div></body>
</rml>)";

double secondsNow() {
    using namespace std::chrono;
    static const steady_clock::time_point start = steady_clock::now();
    return duration<double>(steady_clock::now() - start).count();
}

// The drawn shape for a family that has no picture.
std::string controllerShapeRml(const std::string& family) {
    if (family == "wheel") return "<div class=\"ctl-shape\"><div class=\"ctl-ring\"></div><div class=\"ctl-spoke\"></div></div>";
    if (family == "pad" || family == "guitar" || family == "drumkit" || family == "dancepad")
        return "<div class=\"ctl-shape\"><div class=\"ctl-padbody\"></div><div class=\"ctl-stickl\"></div><div class=\"ctl-stickr\"></div></div>";
    return "<div class=\"ctl-shape\"><div class=\"ctl-base\"></div><div class=\"ctl-pole\"></div><div class=\"ctl-knob\"></div></div>";
}

} // namespace

void GameShellModule::setControllerNoticeStyle(std::string rcss) {
    m_ctlStyle = std::move(rcss);
    if (m_ctlDoc && !m_ctlStyle.empty() && !m_ctlDoc.addStyle(m_ctlStyle)) log::get(name())->warn("the game's controller card style did not parse");
}

void GameShellModule::initControllerNotice(UiModule* ui) {
    if (!ui || !ui->running() || !m_input) return;
    m_ctlDoc = ui->loadText(kControllerNoticeRml, "controller_notice");
    if (!m_ctlDoc) {
        log::get(name())->warn("could not build the controller card");
        return;
    }
    if (!m_ctlStyle.empty() && !m_ctlDoc.addStyle(m_ctlStyle)) log::get(name())->warn("the game's controller card style did not parse");
    m_ctlDoc.hide();
    // KHY_CONTROLLER_NOTICE=start,virtual: cards for the controllers already in at the start, and for virtual test pads
    // (KHY_VIRTUAL_INPUT_LATE=2:pad shows one being plugged in). KHY_CONTROLLER_NOTICE_SECONDS: how long a card stays.
    if (const char* v = dev::env("KHY_CONTROLLER_NOTICE"); v && *v) {
        const std::string spec = v;
        if (spec.find("start") != std::string::npos) m_ctlNotice.options.atStart = true;
        if (spec.find("virtual") != std::string::npos) m_ctlNotice.options.virtualToo = true;
    }
    if (const char* v = dev::env("KHY_CONTROLLER_NOTICE_SECONDS"); v && *v) m_ctlNotice.options.seconds = static_cast<float>(khy::toDouble(v, 4.0));
}

void GameShellModule::stepControllerNotice() {
    if (!m_ctlDoc || !m_input) return;
    const bool on = engineSettings().controls.controllerNotice;
    if (on != m_ctlNotice.options.enabled) {
        m_ctlNotice.options.enabled = on;
        m_ctlNotice.reset(); // turned back on: no card for every controller already in
    }
    const double now = secondsNow();
    m_ctlNotice.update(m_input->devices().devices(), now);
    float shown = 0.0f;
    const ControllerCard* card = m_ctlNotice.current(now, &shown);
    if (!card) {
        if (m_ctlDoc.visible()) m_ctlDoc.hide();
        m_ctlShownRef = 0;
        return;
    }
    if (card->ref != m_ctlShownRef || card->connected != m_ctlShownConnected || !m_ctlDoc.visible()) {
        m_ctlShownRef = card->ref;
        m_ctlShownConnected = card->connected;
        if (ui::Element el = m_ctlDoc.find("ctl-card")) {
            for (const char* f : { "playstation", "xbox", "switch", "gamecube", "steamdeck", "steamcontroller", "pad", "wheel", "flightstick", "throttle",
                                   "arcadestick", "guitar", "drumkit", "dancepad", "joystick" })
                el.setClass(std::string("ctl-") + f, card->family == f);
            el.setClass("ctl-gone", !card->connected);
        }
        if (ui::Element el = m_ctlDoc.find("ctl-title")) el.setText(card->title);
        if (ui::Element el = m_ctlDoc.find("ctl-name")) el.setText(card->name);
        if (ui::Element el = m_ctlDoc.find("ctl-id")) el.setText(card->id);
        if (ui::Element el = m_ctlDoc.find("ctl-pic")) {
            const auto own = m_ctlNotice.icons.find(card->connected ? card->family : std::string("gone"));
            const std::string icon = own != m_ctlNotice.icons.end() ? own->second : card->icon;
            const std::string& root = m_input->prompts().root();
            if (icon.empty() && own != m_ctlNotice.icons.end()) el.setMarkup(""); // the game hid this family's picture
            else if (icon.empty()) el.setMarkup(controllerShapeRml(card->family));
            else el.setMarkup("<img id=\"ctl-icon\" src=\"" + escapeRmlText(icon.find('/') == 0 ? icon : root + "/" + icon) + "\"/>");
        }
        m_ctlDoc.show();
        m_ctlDoc.toFront();
        if (m_doc && m_page != Page::None) m_doc.toFront(); // the menu stays on top
    }
    // Slides in from the right edge and back out.
    if (ui::Element el = m_ctlDoc.find("ctl-card")) {
        const float s = std::clamp(shown, 0.0f, 1.0f);
        el.setProperty("right", std::to_string(static_cast<int>(24.0f - (1.0f - s) * 380.0f)) + "dp");
        el.setProperty("opacity", std::to_string(s));
    }
}

} // namespace khy
