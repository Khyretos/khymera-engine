#include "khy/ui/PlayPalette.h"
#include "khy/modules/UiModule.h"

#include "khy/Log.h"
#include "khy/RmlTextSafety.h"


#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace khy::ui {

namespace {

// The body lets clicks through to the world; only the row takes them.
const char* kDocument = R"RML(<rml>
<head>
<title>Play</title>
<style>
body { font-family: Noto Sans; font-size: 16dp; color: #1f2430; pointer-events: none; width: 100%; height: 100%; }
div { display: block; }
/* Centred without a transform: RmlUi's element offsets (contains(),
   cellCentres()) don't include transforms. */
#row { position: absolute; left: 0; right: 0; bottom: 12dp; text-align: center; }
#bar { display: inline-block; pointer-events: auto;
       padding: 10dp 12dp 8dp 12dp; background-color: #ffffffe6; border: 2dp #d5d9e3; border-radius: 22dp;
       white-space: nowrap; text-align: center; }
/* On a phone held upright the pictures wrap onto more rows instead of
   running off the side. A set width, not max-width: RmlUi shrinks an
   inline-block that doesn't fit to its narrowest (one picture a row). */
@media (orientation: portrait) { #bar { width: 92%; white-space: normal; } }
/* Many pictures (every tool and animal on disk): smaller ones, on two
   rows if they still don't fit, rather than off the side of the screen. */
#bar.compact { width: 96%; white-space: normal; padding: 8dp 8dp 6dp 8dp; }
/* From the left, so a picture stays put when "Get up" comes and goes. */
#bar.compact #cells { text-align: left; }
#bar.compact .cell { width: 66dp; margin: 0 3dp 4dp 3dp; }
#bar.compact .pic { width: 66dp; height: 66dp; border-radius: 12dp; }
#bar.compact .pic img { width: 60dp; height: 60dp; }
#bar.compact .word { line-height: 60dp; font-size: 17dp; }
#bar.compact .label { font-size: 13dp; }
#hint { font-size: 19dp; font-weight: bold; color: #2b2f3a; margin: 0 4dp 8dp 4dp; }
.cell { display: inline-block; width: 92dp; margin: 0 4dp; vertical-align: top; }
.pic { width: 92dp; height: 92dp; border-radius: 16dp; background-color: #eef0f5; border: 3dp #e0e3ec;
       text-align: center; transition: background-color border-color 0.1s; }
.cell:hover .pic { background-color: #e2e7f5; border-color: #9ccbff; }
.cell:active .pic { background-color: #cfd9f2; }
.cell.on .pic { background-color: #fff1c7; border-color: #ffb629; }
.pic img { width: 86dp; height: 86dp; }
.word { display: block; line-height: 86dp; font-size: 22dp; font-weight: bold; color: #4a5268; }
.label { font-size: 16dp; font-weight: bold; margin-top: 3dp; color: #2b2f3a; }
/* What graphs say, and the score: big white bubbles at the top. */
#sayrow { position: absolute; left: 0; right: 0; top: 48dp; text-align: center; }
.bubble { display: inline-block; padding: 6dp 16dp; background-color: #ffffffeb; border-radius: 14dp;
          font-size: 30dp; font-weight: bold; color: #232834; }
.bubble.empty { display: none; }
#scorerow { position: absolute; right: 20dp; top: 12dp; }
</style>
</head>
<body><div id="sayrow"><div id="say" class="bubble empty"></div></div><div id="scorerow"><div id="score" class="bubble empty"></div></div><div id="row"><div id="bar"><div id="hint"></div><div id="cells"></div></div></div></body>
</rml>)RML";

std::string esc(const std::string& s) { return khy::escapeRmlText(s); }
// A cell's own colour, only as "#" and 3, 4, 6 or 8 hex digits (it goes into a style attribute).
bool hexColour(const std::string& c) {
    if (c.size() != 4 && c.size() != 5 && c.size() != 7 && c.size() != 9) return false;
    if (c[0] != '#') return false;
    return std::all_of(c.begin() + 1, c.end(), [](char ch) { return std::isxdigit(static_cast<unsigned char>(ch)) != 0; });
}

// More pictures than this and they are drawn smaller (#bar.compact).
constexpr size_t kRoomyCells = 12;

// The picture (or one of its children) that was pressed.
Element cellOf(Element e) {
    for (; e; e = e.parent())
        if (e.hasAttribute("data-cell")) return e;
    return nullptr;
}

} // namespace

PlayPalette::PlayPalette() = default;

PlayPalette::~PlayPalette() { detach(); }

void PlayPalette::attach(khy::UiModule& ui) {
    m_ui = &ui;
    if (m_doc) return;
    m_doc = ui.loadText(kDocument, "play-palette");
    if (!m_doc) {
        khy::log::get("Sandbox")->warn("the Play palette's document didn't load");
        return;
    }
    // On the press (left button), not the release: a picture can be dragged out into the world.
    m_doc.root().listen("mousedown", [this](const ElementEvent& e) {
        if (e.button != 0) return;
        if (Element cell = cellOf(e.target()); cell && onPress) onPress(cell.attribute("data-cell"));
    });
    m_shown.clear();
    if (m_visible) m_doc.show();
    else m_doc.hide();
}

void PlayPalette::detach() {
    m_doc.close(); // its listener goes with it
}

void PlayPalette::setVisible(bool visible) {
    if (visible == m_visible) return;
    m_visible = visible;
    if (!m_doc) return;
    if (visible) m_doc.show();
    else m_doc.hide();
}

void PlayPalette::set(const std::string& hint, const std::vector<Cell>& cells) { set(hint, cells, {}); }

void PlayPalette::set(const std::string& hint, const std::vector<Cell>& cells, const std::vector<std::string>& colours) {
    if (!m_doc) return;
    std::string rml;
    for (size_t i = 0; i < cells.size(); ++i) {
        const Cell& c = cells[i];
        // The tool in hand keeps the yellow "on" look; any other cell may carry its own colour.
        const std::string& colour = i < colours.size() ? colours[i] : std::string();
        const std::string style = !c.on && hexColour(colour) ? " style=\"background-color: " + colour + ";\"" : "";
        rml += "<div class=\"cell" + std::string(c.on ? " on" : "") + "\" data-cell=\"" + esc(c.id) + "\"><div class=\"pic\"" + style + ">";
        if (!c.image.empty()) rml += "<img src=\"" + esc(c.image) + "\"/>";
        else rml += "<span class=\"word\">" + esc(c.word.empty() ? c.label : c.word) + "</span>";
        rml += "</div><div class=\"label\">" + esc(c.label) + "</div></div>";
    }
    const std::string all = hint + '\n' + rml;
    if (all == m_shown) return;
    m_shown = all;
    m_doc.find("bar").setClass("compact", cells.size() > kRoomyCells);
    m_doc.find("hint").setMarkup(esc(hint));
    m_doc.find("cells").setMarkup(rml);
    m_doc.update(); // lay it out now, so cellCentres() is right this frame
}

void PlayPalette::setWords(const std::string& said, const std::string& score) {
    if (!m_doc) return;
    const std::string all = said + '\n' + score;
    if (all == m_words) return;
    m_words = all;
    for (const auto& [id, text] : { std::pair<const char*, const std::string&>("say", said), { "score", score } }) {
        Element e = m_doc.find(id);
        e.setMarkup(esc(text));
        e.setClass("empty", text.empty());
    }
}

bool PlayPalette::contains(const glm::vec2& point) const {
    if (!m_doc || !m_visible) return false;
    const Box b = m_doc.find("bar").box(Area::Border);
    const glm::vec2 px = m_ui->toContext(point);
    return px.x >= b.x && px.y >= b.y && px.x <= b.x + b.width && px.y <= b.y + b.height;
}

std::vector<glm::vec2> PlayPalette::cellCentres() const {
    std::vector<glm::vec2> out;
    if (!m_doc || !m_visible) return out;
    const Element cells = m_doc.find("cells");
    for (size_t i = 0; i < cells.childCount(); ++i) {
        const Element pic = cells.child(i).child(0);
        if (!pic) continue;
        const Box b = pic.box(Area::Border);
        out.push_back(m_ui->toPoints(glm::vec2(b.x + b.width * 0.5f, b.y + b.height * 0.5f)));
    }
    return out;
}

} // namespace khy::ui
