// The node-editor lessons (docs/manual/lesson-n1-3d-base-nodes.md): the graph they build, made with the real node library by node
// title and pin, so every name on the page is one the editor has. With KHY_WRITE_LESSON_DIR set the test also writes what the page
// quotes (tools/lessons/make_node_lesson_page.py reads it): the graph, the Lua it becomes, the nodes used with their pins, and the
// checker's messages for the deliberate mistakes. tools/lessons/check_node_lessons.py then runs the graph in a real Blank project
// (check_game), so a lesson can not pass on paper and fail in the game.

#include "khy/EditorGraph.h"
#include "khy/GameNodes.h"
#include "khy/LuaCheck.h"
#include "khy/NodeGraph.h"
#if KHY_ENABLE_LUA
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <vector>

using namespace khy;

namespace {

// The library the editor's Node Graph tab uses.
NodeLibrary lib() { return editor::graphLibrary({}, {}); }

std::string quote(const std::string& s) {
    std::string o = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c == '\n') { o += "\\n"; continue; }
        o += c;
    }
    return o + "\"";
}

struct Lesson {
    NodeGraph g;
    std::map<int, std::string> group; // node id -> the part of the lesson it belongs to
    std::map<int, std::string> role;  // node id -> what this one is for (said on the page when a title is used more than once)
    std::string part = "The world";
    int node(const NodeLibrary& l, const std::string& title, std::map<std::string, std::string> values = {}, const std::string& why = "") {
        for (const NodeDef& d : l.nodes())
            if (d.title == title) {
                const int id = g.add(d.type, { 0, 0 });
                g.find(id)->values = std::move(values);
                group[id] = part;
                role[id] = why;
                return id;
            }
        ADD_FAILURE() << "the editor has no node called '" << title << "'";
        return 0;
    }
    void wire(const NodeLibrary& l, int a, const char* ap, int b, const char* bp) {
        EXPECT_TRUE(g.connect(l, { a, ap, b, bp })) << g.find(a)->type << "." << ap << " -> " << g.find(b)->type << "." << bp;
    }
};

// Lesson n1: from a Blank project, a floor, five steps, the mannequin, walking, the walk and idle animations, a following camera.
// The model is remembered under the name "man" (Remember / Remembered, which the Node Graph tab can make) between the start chain and
// the every-frame chain.
struct Walk : Lesson {
    int start = 0, floor = 0, again = 0, step = 0, load = 0, show = 0, remember = 0;
    int think = 0, man = 0, walk = 0, move = 0;
    int len = 0, moving = 0, branch = 0, playWalk = 0, playIdle = 0, follow = 0;
};

Walk build(const NodeLibrary& l) {
    Walk w;
    NodeGraph& g = w.g;
    g.name = "Walk";
    w.part = "The world";
    w.start = w.node(l, "When the game starts");
    w.floor = w.node(l, "Make a box", { { "pos", "0 -0.2 0" }, { "size", "40 0.4 40" }, { "color", "0.35 0.45 0.35" } }, "the floor");
    w.again = w.node(l, "Do it again", { { "times", "5" } });
    // Each step: up = count * 0.1, along = -3 - count * 0.8, height = count * 0.2.
    const int up = w.node(l, "Times", { { "b", "0.1" } }, "step: up");
    const int tall = w.node(l, "Times", { { "b", "0.2" } }, "step: height");
    const int back = w.node(l, "Times", { { "b", "0.8" } }, "step: forward");
    const int along = w.node(l, "Take away", { { "a", "-3" } }, "step: along");
    const int pos = w.node(l, "Place", { { "x", "0" } }, "step: where");
    const int size = w.node(l, "Place", { { "x", "3" }, { "z", "0.8" } }, "step: size");
    w.step = w.node(l, "Make a box", { { "color", "0.8 0.5 0.2" } }, "a step");
    w.load = w.node(l, "Load a model");
    w.show = w.node(l, "Show a model", { { "pos", "0 0 3" } });
    w.remember = w.node(l, "Remember", { { "name", "man" } });
    w.wire(l, w.start, ">", w.floor, ">");
    w.wire(l, w.floor, ">", w.again, ">");
    w.wire(l, w.again, "count", up, "a");
    w.wire(l, w.again, "count", tall, "a");
    w.wire(l, w.again, "count", back, "a");
    w.wire(l, back, "result", along, "b");
    w.wire(l, up, "result", pos, "y");
    w.wire(l, along, "result", pos, "z");
    w.wire(l, tall, "result", size, "y");
    w.wire(l, w.again, "each", w.step, ">");
    w.wire(l, pos, "pos", w.step, "pos");
    w.wire(l, size, "pos", w.step, "size");
    w.wire(l, w.again, "done", w.load, ">");
    w.wire(l, w.load, ">", w.show, ">");
    w.wire(l, w.load, "model", w.show, "model");
    w.wire(l, w.show, ">", w.remember, ">");
    w.wire(l, w.show, "instance", w.remember, "value");

    w.part = "Walking";
    w.think = w.node(l, "Every frame");
    w.man = w.node(l, "Remembered", { { "name", "man" } }, "the model");
    w.walk = w.node(l, "Walk direction (W A S D)");
    w.move = w.node(l, "Walk a model on the ground", { { "speed", "3" } }, "the mannequin");
    w.wire(l, w.think, ">", w.move, ">");
    w.wire(l, w.man, "value", w.move, "instance");
    w.wire(l, w.walk, "direction", w.move, "dir");
    w.wire(l, w.think, "dt", w.move, "dt");

    w.part = "Animation and camera";
    w.len = w.node(l, "Length of a place");
    w.moving = w.node(l, "Is more than", { { "b", "0.1" } });
    w.branch = w.node(l, "If");
    w.playWalk = w.node(l, "Play animation", { { "clip", "Walk_Loop" } }, "walking");
    w.playIdle = w.node(l, "Play animation", { { "clip", "Idle_Loop" } }, "standing");
    w.follow = w.node(l, "Camera follows");
    w.wire(l, w.walk, "direction", w.len, "v");
    w.wire(l, w.len, "length", w.moving, "a");
    w.wire(l, w.move, ">", w.branch, ">");
    w.wire(l, w.moving, "yes", w.branch, "yes");
    w.wire(l, w.branch, "then", w.playWalk, ">");
    w.wire(l, w.branch, "else", w.playIdle, ">");
    w.wire(l, w.man, "value", w.playWalk, "instance");
    w.wire(l, w.man, "value", w.playIdle, "instance");
    w.wire(l, w.playWalk, ">", w.follow, ">");
    w.wire(l, w.playIdle, ">", w.follow, ">");
    w.wire(l, w.man, "value", w.follow, "instance");
    return w;
}

// Lesson n2: a dungeon room seen from above with the nodes that exist today: a hero that walks (W A S D), five coins that count when
// touched, a door that needs all five and the key E. What the nodes can not do yet is said on the page (no 2D, no text on screen,
// no way to remove a coin or stop at a wall).
struct TopDown : Lesson {
    int start = 0, think = 0, cam = 0, hud = 0, again = 0, both1 = 0, won = 0;
};

TopDown buildTopDown(const NodeLibrary& l) {
    TopDown t;
    NodeGraph& g = t.g;
    g.name = "Dungeon";
    t.part = "The room";
    t.start = t.node(l, "When the game starts");
    int prev = t.start;
    auto chain = [&](int next) {
        t.wire(l, prev, ">", next, ">");
        prev = next;
    };
    chain(t.node(l, "Make a box", { { "pos", "0 -0.2 0" }, { "size", "10 0.4 10" }, { "color", "0.8 0.74 0.6" } }, "the floor"));
    chain(t.node(l, "Make a box", { { "pos", "0 0.5 -5" }, { "size", "10 1 0.4" }, { "color", "0.55 0.42 0.35" } }, "the far wall"));
    chain(t.node(l, "Make a box", { { "pos", "0 0.5 5" }, { "size", "10 1 0.4" }, { "color", "0.55 0.42 0.35" } }, "the near wall"));
    chain(t.node(l, "Make a box", { { "pos", "-5 0.5 0" }, { "size", "0.4 1 10" }, { "color", "0.55 0.42 0.35" } }, "the left wall"));
    chain(t.node(l, "Make a box", { { "pos", "5 0.5 0" }, { "size", "0.4 1 10" }, { "color", "0.55 0.42 0.35" } }, "the right wall"));
    chain(t.node(l, "Make a box", { { "pos", "0 0.9 -2.6" }, { "size", "2 1.8 0.4" }, { "color", "0.3 0.2 0.15" } }, "the door"));
    // The five coins: a list of places.
    int list = t.node(l, "A new empty list");
    int last = 0;
    const char* z[] = { "1.8", "1.2", "0.6", "0", "-0.6" };
    for (int i = 0; i < 5; ++i) {
        const int where = t.node(l, "Place", { { "x", "0" }, { "y", "0.4" }, { "z", z[i] } }, std::string("coin ") + std::to_string(i + 1));
        const int add = t.node(l, "Add to a list", {}, std::string("coin ") + std::to_string(i + 1));
        t.wire(l, last ? last : list, "list", add, "list");
        t.wire(l, where, "pos", add, "item");
        chain(add);
        last = add;
    }
    const int keepCoins = t.node(l, "Remember", { { "name", "coins" } }, "the coin list");
    chain(keepCoins);
    t.wire(l, last, "list", keepCoins, "value");
    const int coinList = t.node(l, "Remembered", { { "name", "coins" } }, "the coin list");
    const int ballList = t.node(l, "A new empty list", {}, "the coin balls");
    const int keepBalls = t.node(l, "Remember", { { "name", "balls" } }, "the coin balls");
    chain(keepBalls);
    t.wire(l, ballList, "list", keepBalls, "value");
    const int ballsHere = t.node(l, "Remembered", { { "name", "balls" } }, "the coin balls");
    const int each = t.node(l, "For each", {}, "every coin");
    t.wire(l, coinList, "value", each, "list");
    chain(each);
    const int ball = t.node(l, "Make a ball", { { "radius", "0.25" }, { "color", "1 0.8 0.1" }, { "fixed", "yes" } }, "a coin");
    t.wire(l, each, "each", ball, ">");
    t.wire(l, each, "item", ball, "pos");
    const int keepBall = t.node(l, "Add to a list", {}, "keep the ball");
    t.wire(l, ballsHere, "value", keepBall, "list");
    t.wire(l, ball, "body", keepBall, "item");
    t.wire(l, ball, ">", keepBall, ">");
    // The hero.
    const int load = t.node(l, "Load a model");
    t.wire(l, each, "done", load, ">");
    const int show = t.node(l, "Show a model", { { "pos", "0 0 2.5" } });
    t.wire(l, load, ">", show, ">");
    t.wire(l, load, "model", show, "model");
    const int keepMan = t.node(l, "Remember", { { "name", "man" } }, "the hero");
    t.wire(l, show, ">", keepMan, ">");
    t.wire(l, show, "instance", keepMan, "value");

    t.part = "Walking";
    t.think = t.node(l, "Every frame");
    const int man = t.node(l, "Remembered", { { "name", "man" } }, "the hero");
    const int walk = t.node(l, "Walk direction (W A S D)");
    const int move = t.node(l, "Walk a model on the ground", { { "speed", "3" } }, "the hero");
    t.wire(l, t.think, ">", move, ">");
    t.wire(l, man, "value", move, "instance");
    t.wire(l, walk, "direction", move, "dir");
    t.wire(l, t.think, "dt", move, "dt");
    const int where = t.node(l, "Where is the model", {}, "the hero");
    t.wire(l, man, "value", where, "instance");

    t.part = "Animation and the camera from above";
    const int len = t.node(l, "Length of a place");
    t.wire(l, walk, "direction", len, "v");
    const int moving = t.node(l, "Is more than", { { "b", "0.1" } });
    t.wire(l, len, "length", moving, "a");
    const int branch = t.node(l, "If", {}, "walking?");
    t.wire(l, move, ">", branch, ">");
    t.wire(l, moving, "yes", branch, "yes");
    const int playWalk = t.node(l, "Play animation", { { "clip", "Walk_Loop" } }, "walking");
    const int playIdle = t.node(l, "Play animation", { { "clip", "Idle_Loop" } }, "standing");
    t.wire(l, branch, "then", playWalk, ">");
    t.wire(l, branch, "else", playIdle, ">");
    t.wire(l, man, "value", playWalk, "instance");
    t.wire(l, man, "value", playIdle, "instance");
    const int high = t.node(l, "Place", { { "x", "0" }, { "y", "8" }, { "z", "0.5" } }, "8 metres up");
    const int from = t.node(l, "Add", {}, "the camera place");
    t.wire(l, where, "pos", from, "a");
    t.wire(l, high, "pos", from, "b");
    const int cam = t.node(l, "Camera looks from");
    t.cam = cam;
    t.wire(l, from, "sum", cam, "pos");
    t.wire(l, where, "pos", cam, "look");
    t.wire(l, playWalk, ">", cam, ">");
    t.wire(l, playIdle, ">", cam, ">");
    const int got = t.node(l, "Remembered", { { "name", "got" }, { "otherwise", "0" } }, "coins so far");
    const int coinsWords = t.node(l, "Join words", { { "a", "Coins: " } }, "the coin line");
    t.wire(l, got, "value", coinsWords, "b");
    const int coinsText = t.node(l, "Show text on screen", { { "name", "coins" } }, "coins so far");
    t.hud = coinsText;
    t.wire(l, cam, ">", coinsText, ">");
    t.wire(l, coinsWords, "text", coinsText, "text");

    t.part = "Coins";
    const int again = t.node(l, "Do it again", { { "times", "5" } }, "once per coin");
    t.again = again;
    t.wire(l, coinsText, ">", again, ">");
    const int coins = t.node(l, "Remembered", { { "name", "coins" } }, "the coin list");
    const int item = t.node(l, "Item of a list", {}, "this coin");
    t.wire(l, coins, "value", item, "list");
    t.wire(l, again, "count", item, "index");
    const int far = t.node(l, "How far", {}, "hero to this coin");
    t.wire(l, where, "pos", far, "a");
    t.wire(l, item, "item", far, "b");
    const int closeBy = t.node(l, "Is less than", { { "b", "0.8" } }, "close to the coin");
    t.wire(l, far, "metres", closeBy, "a");
    const int key = t.node(l, "Join words", { { "a", "c" } }, "this coin's name");
    t.wire(l, again, "count", key, "b");
    const int taken = t.node(l, "Remembered", { { "otherwise", "0" } }, "is it taken?");
    t.wire(l, key, "text", taken, "name");
    const int free = t.node(l, "Is the same", { { "b", "0" } }, "not taken yet");
    t.wire(l, taken, "value", free, "a");
    const int pick = t.node(l, "Both", {}, "close and not taken");
    t.wire(l, closeBy, "yes", pick, "a");
    t.wire(l, free, "yes", pick, "b");
    const int ifPick = t.node(l, "If", {}, "pick it up?");
    t.wire(l, again, "each", ifPick, ">");
    t.wire(l, pick, "yes", ifPick, "yes");
    const int markTaken = t.node(l, "Remember", { { "value", "1" } }, "mark it taken");
    t.wire(l, key, "text", markTaken, "name");
    t.wire(l, ifPick, "then", markTaken, ">");
    const int ballsNow = t.node(l, "Remembered", { { "name", "balls" } }, "the coin balls");
    const int thisBall = t.node(l, "Item of a list", {}, "this coin's ball");
    t.wire(l, ballsNow, "value", thisBall, "list");
    t.wire(l, again, "count", thisBall, "index");
    const int takeBall = t.node(l, "Remove a box or ball", {}, "take the coin away");
    t.wire(l, thisBall, "item", takeBall, "body");
    t.wire(l, markTaken, ">", takeBall, ">");
    const int plusOne = t.node(l, "Add", { { "b", "1" } }, "one more");
    t.wire(l, got, "value", plusOne, "a");
    const int count = t.node(l, "Remember", { { "name", "got" } }, "count it");
    t.wire(l, takeBall, ">", count, ">");
    t.wire(l, plusOne, "sum", count, "value");

    t.part = "The door";
    const int pressed = t.node(l, "Key was just pressed", { { "key", "E" } });
    const int doorAt = t.node(l, "Place", { { "x", "0" }, { "y", "0" }, { "z", "-2.6" } }, "the door");
    const int farDoor = t.node(l, "How far", {}, "hero to the door");
    t.wire(l, where, "pos", farDoor, "a");
    t.wire(l, doorAt, "pos", farDoor, "b");
    const int atDoor = t.node(l, "Is less than", { { "b", "2" } }, "at the door");
    t.wire(l, farDoor, "metres", atDoor, "a");
    const int enough = t.node(l, "Is more than", { { "b", "4.5" } }, "all five coins");
    t.wire(l, got, "value", enough, "a");
    const int both1 = t.node(l, "Both", {}, "E at the door");
    t.both1 = both1;
    t.wire(l, pressed, "pressed", both1, "a");
    t.wire(l, atDoor, "yes", both1, "b");
    const int knock = t.node(l, "If", {}, "knock on the door?");
    t.wire(l, again, "done", knock, ">");
    t.wire(l, both1, "yes", knock, "yes");
    const int allFive = t.node(l, "If", {}, "all five coins?");
    t.wire(l, knock, "then", allFive, ">");
    t.wire(l, enough, "yes", allFive, "yes");
    const int wonText = t.node(l, "Show text on screen", { { "name", "status" }, { "text", "Level won!" }, { "y", "60" } }, "won");
    t.won = wonText;
    t.wire(l, allFive, "then", wonText, ">");
    const int lockedText = t.node(l, "Show text on screen", { { "name", "status" }, { "text", "The door is locked: collect all 5 coins first!" }, { "y", "60" } }, "locked");
    t.wire(l, allFive, "else", lockedText, ">");
    return t;
}

// Lesson n3: a small 2D side game from the 2D nodes: run, jump, five coins that vanish and count, one red bean that sends you back to
// the start, the camera following, Kenney's art and credit on the screen. The ground is the dungeon the editor's 2D panel made
// (Side-scroller view): its tiles are solid, and the hero body slides on them.
struct Side : Lesson {
    int start = 0, think = 0, runNode = 0, jumpNode = 0, again = 0, hud = 0, creditText = 0, spriteHero = 0, coinTouch = 0;
};

Side buildSide(const NodeLibrary& l) {
    Side t;
    NodeGraph& g = t.g;
    g.name = "Side";
    t.part = "The look";
    t.start = t.node(l, "When the game starts");
    int prev = t.start;
    auto chain = [&](int next) {
        t.wire(l, prev, ">", next, ">");
        prev = next;
    };
    chain(t.node(l, "2D background colour", { { "color", "0.3 0.36 0.46" } }));
    const int heroSheet = t.node(l, "Load a sprite sheet", { { "name", "hero" }, { "image", "character_roundGreen.png" } }, "the bean");
    chain(heroSheet);
    const int coinSheet = t.node(l, "Load a sprite sheet", { { "name", "coin" }, { "image", "tile_coin.png" } }, "the coin");
    chain(coinSheet);
    const int beanSheet = t.node(l, "Load a sprite sheet", { { "name", "bean" }, { "image", "character_roundRed.png" } }, "the red bean");
    chain(beanSheet);
    t.creditText = t.node(l, "Show text on screen", { { "name", "credit" }, { "text", "Art: Kenney (kenney.nl), CC0" }, { "y", "680" } }, "the credit");
    chain(t.creditText);

    t.part = "The hero and the red bean";
    const int heroBody = t.node(l, "Make a 2D body", { { "pos", "3.5 2.5 0" }, { "size", "0.7 1 0" } }, "the hero");
    chain(heroBody);
    const int keepHero = t.node(l, "Remember", { { "name", "hero" } }, "the hero body");
    chain(keepHero);
    t.wire(l, heroBody, "body", keepHero, "value");
    const int heroWhere = t.node(l, "Place", { { "x", "3.5" }, { "y", "2.5" }, { "z", "0" } }, "where the hero starts");
    const int heroSprite = t.node(l, "Show a sprite", { { "size", "1.1 1.1 0" } }, "the hero's picture");
    t.spriteHero = heroSprite;
    chain(heroSprite);
    t.wire(l, heroSheet, "atlas", heroSprite, "atlas");
    t.wire(l, heroWhere, "pos", heroSprite, "pos");
    const int keepHeroSprite = t.node(l, "Remember", { { "name", "heroSprite" } }, "the hero's picture");
    chain(keepHeroSprite);
    t.wire(l, heroSprite, "sprite", keepHeroSprite, "value");
    const int beanBody = t.node(l, "Make a 2D body", { { "pos", "13 2.5 0" }, { "size", "0.7 1 0" }, { "solid", "no" } }, "the red bean");
    chain(beanBody);
    const int keepBean = t.node(l, "Remember", { { "name", "bean" } }, "the red bean body");
    chain(keepBean);
    t.wire(l, beanBody, "body", keepBean, "value");
    const int beanWhere = t.node(l, "Place", { { "x", "13" }, { "y", "2.5" }, { "z", "0" } }, "where the red bean stands");
    const int beanSprite = t.node(l, "Show a sprite", { { "size", "1.1 1.1 0" } }, "the red bean's picture");
    chain(beanSprite);
    t.wire(l, beanSheet, "atlas", beanSprite, "atlas");
    t.wire(l, beanWhere, "pos", beanSprite, "pos");

    t.part = "The coins";
    int list = t.node(l, "A new empty list", {}, "the coin places");
    int last = 0;
    const char* x[] = { "5.5", "7", "8.5", "10", "11.5" };
    for (int i = 0; i < 5; ++i) {
        const int where = t.node(l, "Place", { { "x", x[i] }, { "y", "2.5" }, { "z", "0" } }, std::string("coin ") + std::to_string(i + 1));
        const int add = t.node(l, "Add to a list", {}, std::string("coin ") + std::to_string(i + 1));
        t.wire(l, last ? last : list, "list", add, "list");
        t.wire(l, where, "pos", add, "item");
        chain(add);
        last = add;
    }
    const int keepPlaces = t.node(l, "Remember", { { "name", "places" } }, "the coin places");
    chain(keepPlaces);
    t.wire(l, last, "list", keepPlaces, "value");
    const int bodies = t.node(l, "A new empty list", {}, "the coin bodies");
    const int keepBodies = t.node(l, "Remember", { { "name", "coinBodies" } }, "the coin bodies");
    chain(keepBodies);
    t.wire(l, bodies, "list", keepBodies, "value");
    const int pictures = t.node(l, "A new empty list", {}, "the coin pictures");
    const int keepPictures = t.node(l, "Remember", { { "name", "coinPictures" } }, "the coin pictures");
    chain(keepPictures);
    t.wire(l, pictures, "list", keepPictures, "value");
    const int placesHere = t.node(l, "Remembered", { { "name", "places" } }, "the coin places");
    const int each = t.node(l, "For each", {}, "every coin place");
    t.wire(l, placesHere, "value", each, "list");
    chain(each);
    const int coinBody = t.node(l, "Make a 2D body", { { "size", "0.5 0.5 0" }, { "solid", "no" } }, "a coin body");
    t.wire(l, each, "each", coinBody, ">");
    t.wire(l, each, "item", coinBody, "pos");
    const int bodiesHere = t.node(l, "Remembered", { { "name", "coinBodies" } }, "the coin bodies");
    const int keepCoinBody = t.node(l, "Add to a list", {}, "keep the body");
    t.wire(l, bodiesHere, "value", keepCoinBody, "list");
    t.wire(l, coinBody, "body", keepCoinBody, "item");
    t.wire(l, coinBody, ">", keepCoinBody, ">");
    const int coinSprite = t.node(l, "Show a sprite", { { "size", "0.6 0.6 0" } }, "a coin picture");
    t.wire(l, coinSheet, "atlas", coinSprite, "atlas");
    t.wire(l, each, "item", coinSprite, "pos");
    t.wire(l, keepCoinBody, ">", coinSprite, ">");
    const int picturesHere = t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures");
    const int keepCoinPicture = t.node(l, "Add to a list", {}, "keep the picture");
    t.wire(l, picturesHere, "value", keepCoinPicture, "list");
    t.wire(l, coinSprite, "sprite", keepCoinPicture, "item");
    t.wire(l, coinSprite, ">", keepCoinPicture, ">");

    t.part = "Running and jumping";
    t.think = t.node(l, "Every frame");
    const int hero = t.node(l, "Remembered", { { "name", "hero" } }, "the hero body");
    const int stick = t.node(l, "Stick or arrows of an action", { { "name", "move" } });
    const int across = t.node(l, "Across of a place");
    t.wire(l, stick, "direction", across, "v");
    const int speed = t.node(l, "Times", { { "b", "5" } }, "metres a second");
    t.wire(l, across, "x", speed, "a");
    const int run = t.node(l, "Run with a body");
    t.runNode = run;
    t.wire(l, t.think, ">", run, ">");
    t.wire(l, hero, "value", run, "body");
    t.wire(l, speed, "result", run, "vx");
    const int jumpKey = t.node(l, "Action was just pressed", { { "name", "jump" } });
    const int jumpIf = t.node(l, "If", {}, "jump pressed?");
    t.wire(l, run, ">", jumpIf, ">");
    t.wire(l, jumpKey, "pressed", jumpIf, "yes");
    const int jump = t.node(l, "Jump with a body", { { "speed", "9" } });
    t.jumpNode = jump;
    t.wire(l, jumpIf, "then", jump, ">");
    t.wire(l, hero, "value", jump, "body");

    t.part = "The picture, the camera and the coin line";
    const int where = t.node(l, "Where is the body", {}, "the hero");
    t.wire(l, hero, "value", where, "body");
    const int heroPicture = t.node(l, "Remembered", { { "name", "heroSprite" } }, "the hero's picture");
    const int moveSprite = t.node(l, "Move a sprite", {}, "the hero's picture");
    t.wire(l, jumpIf, "else", moveSprite, ">");
    t.wire(l, jump, ">", moveSprite, ">");
    t.wire(l, heroPicture, "value", moveSprite, "sprite");
    t.wire(l, where, "pos", moveSprite, "pos");
    const int camera = t.node(l, "2D camera looks at", { { "height", "10" } });
    t.wire(l, moveSprite, ">", camera, ">");
    t.wire(l, where, "pos", camera, "pos");
    const int got = t.node(l, "Remembered", { { "name", "got" }, { "otherwise", "0" } }, "coins so far");
    const int words = t.node(l, "Join words", { { "a", "Coins: " } }, "the coin line");
    t.wire(l, got, "value", words, "b");
    const int coinsText = t.node(l, "Show text on screen", { { "name", "coins" } }, "coins so far");
    t.hud = coinsText;
    t.wire(l, camera, ">", coinsText, ">");
    t.wire(l, words, "text", coinsText, "text");

    t.part = "Touching";
    const int again = t.node(l, "Do it again", { { "times", "5" } }, "once per coin");
    t.again = again;
    t.wire(l, coinsText, ">", again, ">");
    const int bodiesNow = t.node(l, "Remembered", { { "name", "coinBodies" } }, "the coin bodies");
    const int thisBody = t.node(l, "Item of a list", {}, "this coin's body");
    t.wire(l, bodiesNow, "value", thisBody, "list");
    t.wire(l, again, "count", thisBody, "index");
    const int touching = t.node(l, "Two bodies touch", {}, "hero and this coin");
    t.coinTouch = touching;
    t.wire(l, hero, "value", touching, "a");
    t.wire(l, thisBody, "item", touching, "b");
    const int key = t.node(l, "Join words", { { "a", "c" } }, "this coin's name");
    t.wire(l, again, "count", key, "b");
    const int taken = t.node(l, "Remembered", { { "otherwise", "0" } }, "is it taken?");
    t.wire(l, key, "text", taken, "name");
    const int free = t.node(l, "Is the same", { { "b", "0" } }, "not taken yet");
    t.wire(l, taken, "value", free, "a");
    const int pick = t.node(l, "Both", {}, "touching and not taken");
    t.wire(l, touching, "touching", pick, "a");
    t.wire(l, free, "yes", pick, "b");
    const int ifPick = t.node(l, "If", {}, "pick it up?");
    t.wire(l, again, "each", ifPick, ">");
    t.wire(l, pick, "yes", ifPick, "yes");
    const int markTaken = t.node(l, "Remember", { { "value", "1" } }, "mark it taken");
    t.wire(l, key, "text", markTaken, "name");
    t.wire(l, ifPick, "then", markTaken, ">");
    const int picturesNow = t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures");
    const int thisPicture = t.node(l, "Item of a list", {}, "this coin's picture");
    t.wire(l, picturesNow, "value", thisPicture, "list");
    t.wire(l, again, "count", thisPicture, "index");
    // A coin's body is parked far away rather than removed: twod.remove can not take a body away (gap G19).
    const int farAway = t.node(l, "Place", { { "x", "-100" }, { "y", "-100" }, { "z", "0" } }, "far away");
    const int takeBody = t.node(l, "Put a body at", {}, "park the coin body");
    t.wire(l, thisBody, "item", takeBody, "body");
    t.wire(l, farAway, "pos", takeBody, "pos");
    t.wire(l, markTaken, ">", takeBody, ">");
    const int takePicture = t.node(l, "Remove a 2D thing", {}, "the coin picture");
    t.wire(l, thisPicture, "item", takePicture, "id");
    t.wire(l, takeBody, ">", takePicture, ">");
    const int plusOne = t.node(l, "Add", { { "b", "1" } }, "one more");
    t.wire(l, got, "value", plusOne, "a");
    const int count = t.node(l, "Remember", { { "name", "got" } }, "count it");
    t.wire(l, takePicture, ">", count, ">");
    t.wire(l, plusOne, "sum", count, "value");

    t.part = "The red bean";
    const int bean = t.node(l, "Remembered", { { "name", "bean" } }, "the red bean body");
    const int beanTouch = t.node(l, "Two bodies touch", {}, "hero and red bean");
    t.wire(l, hero, "value", beanTouch, "a");
    t.wire(l, bean, "value", beanTouch, "b");
    const int ouch = t.node(l, "If", {}, "touching the red bean?");
    t.wire(l, again, "done", ouch, ">");
    t.wire(l, beanTouch, "touching", ouch, "yes");
    const int home = t.node(l, "Place", { { "x", "3.5" }, { "y", "2.5" }, { "z", "0" } }, "back to the start");
    const int sendHome = t.node(l, "Put a body at", {}, "the hero");
    t.wire(l, ouch, "then", sendHome, ">");
    t.wire(l, hero, "value", sendHome, "body");
    t.wire(l, home, "pos", sendHome, "pos");
    return t;
}

// Lesson n4: the isometric game with the nodes of nodes-14: the dungeon's own start, coins, enemies and exit; the bean is a 2D body with Gravity 0 on the
// dungeon's flat grid (so the walls stop it), moved with **Move a body** and drawn on the diamond by **Isometric screen place**; five coins vanish and
// count; E at the door; the camera follows. No red bean fights (the red beans are only drawn).
struct Iso : Lesson {
    int start = 0, think = 0, move = 0, hud = 0, again = 0, knock = 0, wonText = 0, coinTouch = 0, speed = 0, body = 0;
};

Iso buildIso(const NodeLibrary& l) {
    Iso t;
    NodeGraph& g = t.g;
    g.name = "Iso";
    t.part = "The look";
    t.start = t.node(l, "When the game starts");
    int prev = t.start;
    auto chain = [&](int next) {
        t.wire(l, prev, ">", next, ">");
        prev = next;
    };
    chain(t.node(l, "2D background colour", { { "color", "0.3 0.36 0.46" } }));
    const int heroSheet = t.node(l, "Load a sprite sheet", { { "name", "hero" }, { "image", "green_character.png" }, { "smooth", "yes" } }, "the bean");
    chain(heroSheet);
    const int coinSheet = t.node(l, "Load a sprite sheet", { { "name", "coin" }, { "image", "tile_coin.png" }, { "smooth", "yes" } }, "the coin");
    chain(coinSheet);
    const int doorSheet = t.node(l, "Load a sprite sheet", { { "name", "door" }, { "image", "tile_door.png" }, { "smooth", "yes" } }, "the door");
    chain(doorSheet);
    const int beanSheet = t.node(l, "Load a sprite sheet", { { "name", "bean" }, { "image", "red_character.png" }, { "smooth", "yes" } }, "the red bean");
    chain(beanSheet);
    const int swordSheet = t.node(l, "Load a sprite sheet", { { "name", "sword" }, { "image", "weapon_sword.png" }, { "smooth", "yes" } }, "the sword");
    chain(swordSheet);
    const int arrowSheet = t.node(l, "Load a sprite sheet", { { "name", "arrow" }, { "image", "weapon_arrow.png" }, { "smooth", "yes" } }, "the arrow");
    chain(arrowSheet);
    chain(t.node(l, "Show text on screen", { { "name", "credit" }, { "text", "Art: Kenney (kenney.nl), CC0" }, { "y", "680" } }, "the credit"));

    t.part = "The hero, the door and the red beans";
    const int startAt = t.node(l, "Where the dungeon starts", {}, "the bean's start");
    const int heroBody = t.node(l, "Make a 2D body", { { "size", "0.7 0.7 0" }, { "gravity", "0" } }, "the bean");
    t.body = heroBody;
    chain(heroBody);
    t.wire(l, startAt, "pos", heroBody, "pos");
    const int keepBody = t.node(l, "Remember", { { "name", "hero" } }, "the bean's body");
    chain(keepBody);
    t.wire(l, heroBody, "body", keepBody, "value");
    const int startDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where the bean starts, drawn");
    t.wire(l, startAt, "pos", startDrawn, "ground");
    const int heroSprite = t.node(l, "Show a sprite", { { "size", "1.5 1.5 0" } }, "the bean's picture");
    chain(heroSprite);
    t.wire(l, heroSheet, "atlas", heroSprite, "atlas");
    t.wire(l, startDrawn, "pos", heroSprite, "pos");
    const int keepSprite = t.node(l, "Remember", { { "name", "heroSprite" } }, "the bean's picture");
    chain(keepSprite);
    t.wire(l, heroSprite, "sprite", keepSprite, "value");
    const int swordSprite = t.node(l, "Show a sprite", { { "size", "1.1 1.1 0" } }, "the sword's picture");
    chain(swordSprite);
    t.wire(l, swordSheet, "atlas", swordSprite, "atlas");
    t.wire(l, startDrawn, "pos", swordSprite, "pos");
    const int keepSword = t.node(l, "Remember", { { "name", "sword" } }, "the sword's picture");
    chain(keepSword);
    t.wire(l, swordSprite, "sprite", keepSword, "value");
    const int rightPlace = t.node(l, "Place", { { "x", "1" }, { "y", "0" }, { "z", "0" } }, "facing right at the start");
    const int keepFacing = t.node(l, "Remember", { { "name", "facing" } }, "which way the bean faces");
    chain(keepFacing);
    t.wire(l, rightPlace, "pos", keepFacing, "value");
    const int keepLife = t.node(l, "Remember", { { "name", "life" }, { "value", "0" } }, "no arrow in the air");
    chain(keepLife);
    const int exitAt = t.node(l, "Where the dungeon ends", {}, "the door's place");
    const int exitDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where the door is drawn");
    t.wire(l, exitAt, "pos", exitDrawn, "ground");
    const int doorSprite = t.node(l, "Show a sprite", { { "size", "1.6 1.6 0" } }, "the door's picture");
    chain(doorSprite);
    t.wire(l, doorSheet, "atlas", doorSprite, "atlas");
    t.wire(l, exitDrawn, "pos", doorSprite, "pos");
    const int enemyPlaces = t.node(l, "Enemy places of a dungeon", {}, "the red beans' places");
    const int eachEnemy = t.node(l, "For each", {}, "every red bean");
    t.wire(l, enemyPlaces, "places", eachEnemy, "list");
    chain(eachEnemy);
    const int enemyDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where a red bean is drawn");
    t.wire(l, eachEnemy, "item", enemyDrawn, "ground");
    const int enemySprite = t.node(l, "Show a sprite", { { "size", "1.5 1.5 0" } }, "a red bean's picture");
    t.wire(l, eachEnemy, "each", enemySprite, ">");
    t.wire(l, beanSheet, "atlas", enemySprite, "atlas");
    t.wire(l, enemyDrawn, "pos", enemySprite, "pos");

    t.part = "The coins";
    const int coinPlaces = t.node(l, "Coin places of a dungeon", {}, "the coins' places");
    const int keepPlaces = t.node(l, "Remember", { { "name", "places" } }, "the coin places");
    t.wire(l, eachEnemy, "done", keepPlaces, ">");
    t.wire(l, coinPlaces, "places", keepPlaces, "value");
    prev = keepPlaces;
    const int pictures = t.node(l, "A new empty list", {}, "the coin pictures");
    const int keepPictures = t.node(l, "Remember", { { "name", "coinPictures" } }, "the coin pictures");
    chain(keepPictures);
    t.wire(l, pictures, "list", keepPictures, "value");
    const int placesHere = t.node(l, "Remembered", { { "name", "places" } }, "the coin places");
    const int each = t.node(l, "For each", {}, "every coin place");
    t.wire(l, placesHere, "value", each, "list");
    chain(each);
    const int coinDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where a coin is drawn");
    t.wire(l, each, "item", coinDrawn, "ground");
    const int coinSprite = t.node(l, "Show a sprite", { { "size", "0.9 0.9 0" } }, "a coin picture");
    t.wire(l, each, "each", coinSprite, ">");
    t.wire(l, coinSheet, "atlas", coinSprite, "atlas");
    t.wire(l, coinDrawn, "pos", coinSprite, "pos");
    const int picturesHere = t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures");
    const int keepCoinPicture = t.node(l, "Add to a list", {}, "keep the picture");
    t.wire(l, picturesHere, "value", keepCoinPicture, "list");
    t.wire(l, coinSprite, "sprite", keepCoinPicture, "item");
    t.wire(l, coinSprite, ">", keepCoinPicture, ">");

    t.part = "Walking on the grid, walls stop the bean";
    t.think = t.node(l, "Every frame");
    const int heroNow = t.node(l, "Remembered", { { "name", "hero" } }, "the bean's body");
    const int stick = t.node(l, "Stick or arrows of an action", { { "name", "move" } });
    const int stickX = t.node(l, "Across of a place", {}, "the arrows: across");
    const int stickY = t.node(l, "Up of a place", {}, "the arrows: up");
    t.wire(l, stick, "direction", stickX, "v");
    t.wire(l, stick, "direction", stickY, "v");
    const int speedX = t.node(l, "Times", { { "b", "4" } }, "metres a second across");
    t.speed = speedX;
    t.wire(l, stickX, "x", speedX, "a");
    const int speedY = t.node(l, "Times", { { "b", "4" } }, "metres a second up");
    t.wire(l, stickY, "y", speedY, "a");
    const int move = t.node(l, "Move a body", {}, "the bean");
    t.move = move;
    t.wire(l, t.think, ">", move, ">");
    t.wire(l, heroNow, "value", move, "body");
    t.wire(l, speedX, "result", move, "vx");
    t.wire(l, speedY, "result", move, "vy");

    t.part = "The picture, the camera and the coin line";
    const int herePlace = t.node(l, "Where is the body", {}, "the bean's place on the grid");
    t.wire(l, heroNow, "value", herePlace, "body");
    const int hereDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where the bean is drawn");
    t.wire(l, herePlace, "pos", hereDrawn, "ground");
    const int heroPicture = t.node(l, "Remembered", { { "name", "heroSprite" } }, "the bean's picture");
    const int moveSprite = t.node(l, "Move a sprite", {}, "the bean's picture");
    t.wire(l, move, ">", moveSprite, ">");
    t.wire(l, heroPicture, "value", moveSprite, "sprite");
    t.wire(l, hereDrawn, "pos", moveSprite, "pos");
    const int lean = t.node(l, "Times", { { "b", "-12" } }, "lean with the walk");
    t.wire(l, stickX, "x", lean, "a");
    const int turnSprite = t.node(l, "Turn a sprite", {}, "the bean's picture");
    t.wire(l, moveSprite, ">", turnSprite, ">");
    t.wire(l, heroPicture, "value", turnSprite, "sprite");
    t.wire(l, lean, "result", turnSprite, "degrees");
    // ---- which way the bean faces: the arrows' direction when they point anywhere
    t.part = "The sword and the arrow";
    std::vector<std::pair<int, const char*>> tails = { { turnSprite, ">" } };
    auto join = [&](int next) {
        for (auto& tail : tails) t.wire(l, tail.first, tail.second, next, ">");
    };
    const int stickLen = t.node(l, "Length of a place", {}, "how far the arrows point");
    t.wire(l, stick, "direction", stickLen, "v");
    const int pointing = t.node(l, "Is more than", { { "b", "0.1" } }, "pointing anywhere");
    t.wire(l, stickLen, "length", pointing, "a");
    const int ifPointing = t.node(l, "If", {}, "pointing?");
    t.wire(l, pointing, "yes", ifPointing, "yes");
    join(ifPointing);
    const int setFacing = t.node(l, "Remember", { { "name", "facing" } }, "face the way it walks");
    t.wire(l, ifPointing, "then", setFacing, ">");
    t.wire(l, stick, "direction", setFacing, "value");
    tails = { { setFacing, ">" }, { ifPointing, "else" } };
    // ---- the sword: held 0.6 in front of the bean, pointing the way it faces (the picture points up, so 90 less than the angle)
    const int facingNow = t.node(l, "Remembered", { { "name", "facing" } }, "which way the bean faces");
    const int ahead = t.node(l, "Times", { { "b", "0.6" } }, "0.6 ahead");
    t.wire(l, facingNow, "value", ahead, "a");
    const int swordPlace = t.node(l, "Add", {}, "the sword's place on the grid");
    t.wire(l, herePlace, "pos", swordPlace, "a");
    t.wire(l, ahead, "result", swordPlace, "b");
    const int swordDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where the sword is drawn");
    t.wire(l, swordPlace, "sum", swordDrawn, "ground");
    const int swordPicture = t.node(l, "Remembered", { { "name", "sword" } }, "the sword's picture");
    const int moveSword = t.node(l, "Move a sprite", {}, "the sword's picture");
    t.wire(l, swordPicture, "value", moveSword, "sprite");
    t.wire(l, swordDrawn, "pos", moveSword, "pos");
    join(moveSword);
    const int swordAngle = t.node(l, "Isometric angle of a direction", {}, "the way the sword points");
    t.wire(l, facingNow, "value", swordAngle, "direction");
    const int swordTurn = t.node(l, "Take away", { { "b", "90" } }, "the picture points up");
    t.wire(l, swordAngle, "degrees", swordTurn, "a");
    const int turnSword = t.node(l, "Turn a sprite", {}, "the sword's picture");
    t.wire(l, moveSword, ">", turnSword, ">");
    t.wire(l, swordPicture, "value", turnSword, "sprite");
    t.wire(l, swordTurn, "result", turnSword, "degrees");
    tails = { { turnSword, ">" } };
    // ---- J: shoot an arrow when none is in the air (its place, direction and life are remembered)
    const int jPressed = t.node(l, "Key was just pressed", { { "key", "J" } });
    const int lifeNow = t.node(l, "Remembered", { { "name", "life" }, { "otherwise", "0" } }, "the arrow's life");
    const int noArrow = t.node(l, "Is less than", { { "b", "0.01" } }, "no arrow in the air");
    t.wire(l, lifeNow, "value", noArrow, "a");
    const int canShoot = t.node(l, "Both", {}, "J and no arrow");
    t.wire(l, jPressed, "pressed", canShoot, "a");
    t.wire(l, noArrow, "yes", canShoot, "b");
    const int ifShoot = t.node(l, "If", {}, "shoot?");
    t.wire(l, canShoot, "yes", ifShoot, "yes");
    join(ifShoot);
    const int shotPlace = t.node(l, "Remember", { { "name", "arrowPlace" } }, "the arrow starts at the bean");
    t.wire(l, ifShoot, "then", shotPlace, ">");
    t.wire(l, herePlace, "pos", shotPlace, "value");
    const int shotDir = t.node(l, "Remember", { { "name", "arrowDir" } }, "the arrow goes the way the bean faces");
    t.wire(l, shotPlace, ">", shotDir, ">");
    t.wire(l, facingNow, "value", shotDir, "value");
    const int shotLife = t.node(l, "Remember", { { "name", "life" }, { "value", "1" } }, "the arrow lives for a second");
    t.wire(l, shotDir, ">", shotLife, ">");
    const int arrowSprite = t.node(l, "Show a sprite", { { "atlas", "arrow" }, { "size", "1.1 1.1 0" } }, "the arrow's picture");  // the sheet's name typed: it was loaded when the game started
    t.wire(l, shotLife, ">", arrowSprite, ">");
    t.wire(l, hereDrawn, "pos", arrowSprite, "pos");
    const int keepArrow = t.node(l, "Remember", { { "name", "arrowSprite" } }, "the arrow's picture");
    t.wire(l, arrowSprite, ">", keepArrow, ">");
    t.wire(l, arrowSprite, "sprite", keepArrow, "value");
    tails = { { keepArrow, ">" }, { ifShoot, "else" } };
    // ---- an arrow in the air: fly 12 metres a second along its direction; a wall or a second ends it
    const int lifeFly = t.node(l, "Remembered", { { "name", "life" }, { "otherwise", "0" } }, "the arrow's life (flying)");
    const int flying = t.node(l, "Is more than", { { "b", "0" } }, "an arrow in the air");
    t.wire(l, lifeFly, "value", flying, "a");
    const int ifFly = t.node(l, "If", {}, "flying?");
    t.wire(l, flying, "yes", ifFly, "yes");
    join(ifFly);
    const int arrowDirNow = t.node(l, "Remembered", { { "name", "arrowDir" } }, "the arrow's direction");
    const int arrowPlaceNow = t.node(l, "Remembered", { { "name", "arrowPlace" } }, "the arrow's place");
    const int perStep = t.node(l, "Times", { { "b", "12" } }, "12 metres a second");
    t.wire(l, t.think, "dt", perStep, "a");
    const int stepVec = t.node(l, "Times", {}, "the arrow's step");
    t.wire(l, arrowDirNow, "value", stepVec, "a");
    t.wire(l, perStep, "result", stepVec, "b");
    const int arrowNext = t.node(l, "Add", {}, "the arrow's next place");
    t.wire(l, arrowPlaceNow, "value", arrowNext, "a");
    t.wire(l, stepVec, "result", arrowNext, "b");
    const int keepNext = t.node(l, "Remember", { { "name", "arrowPlace" } }, "the arrow's next place");
    t.wire(l, ifFly, "then", keepNext, ">");
    t.wire(l, arrowNext, "sum", keepNext, "value");
    const int lessLife = t.node(l, "Take away", {}, "the arrow's life, less this frame");
    t.wire(l, lifeFly, "value", lessLife, "a");
    t.wire(l, t.think, "dt", lessLife, "b");
    const int keepLess = t.node(l, "Remember", { { "name", "life" } }, "age the arrow");
    t.wire(l, keepNext, ">", keepLess, ">");
    t.wire(l, lessLife, "result", keepLess, "value");
    // a wall: the dungeon's own map and wall tile say whether the cell the arrow is in is a wall
    const int cellAcross = t.node(l, "Across of a place", {}, "the arrow's column");
    const int cellUp = t.node(l, "Up of a place", {}, "the arrow's row");
    t.wire(l, arrowNext, "sum", cellAcross, "v");
    t.wire(l, arrowNext, "sum", cellUp, "v");
    // The dungeon says which map is its own and which tile is a wall (nothing typed).
    const int dungeonMap = t.node(l, "Map of a dungeon", {}, "the dungeon's map");
    const int dungeonWall = t.node(l, "Wall tile of a dungeon", {}, "the dungeon's wall tile");
    const int tileThere = t.node(l, "Tile of a map", {}, "the tile the arrow is in");
    t.wire(l, dungeonMap, "map", tileThere, "map");
    t.wire(l, cellAcross, "x", tileThere, "x");
    t.wire(l, cellUp, "y", tileThere, "y");
    const int hitWall = t.node(l, "Is the same", {}, "a wall?");
    t.wire(l, tileThere, "tile", hitWall, "a");
    t.wire(l, dungeonWall, "tile", hitWall, "b");
    const int ifWall = t.node(l, "If", {}, "hit a wall?");
    t.wire(l, hitWall, "yes", ifWall, "yes");
    t.wire(l, keepLess, ">", ifWall, ">");
    const int endLife = t.node(l, "Remember", { { "name", "life" }, { "value", "0" } }, "a wall ends the arrow");
    t.wire(l, ifWall, "then", endLife, ">");
    // the arrow's picture follows its place, turned the way it goes
    const int arrowDrawn = t.node(l, "Isometric screen place", { { "lift", "18" } }, "where the arrow is drawn");
    t.wire(l, arrowNext, "sum", arrowDrawn, "ground");
    const int arrowPicture = t.node(l, "Remembered", { { "name", "arrowSprite" } }, "the arrow's picture");
    const int moveArrow = t.node(l, "Move a sprite", {}, "the arrow's picture");
    t.wire(l, endLife, ">", moveArrow, ">");
    t.wire(l, ifWall, "else", moveArrow, ">");
    t.wire(l, arrowPicture, "value", moveArrow, "sprite");
    t.wire(l, arrowDrawn, "pos", moveArrow, "pos");
    const int arrowAngle = t.node(l, "Isometric angle of a direction", {}, "the way the arrow points");
    t.wire(l, arrowDirNow, "value", arrowAngle, "direction");
    const int arrowTurn = t.node(l, "Take away", { { "b", "90" } }, "the arrow's picture points up");
    t.wire(l, arrowAngle, "degrees", arrowTurn, "a");
    const int turnArrow = t.node(l, "Turn a sprite", {}, "the arrow's picture");
    t.wire(l, moveArrow, ">", turnArrow, ">");
    t.wire(l, arrowPicture, "value", turnArrow, "sprite");
    t.wire(l, arrowTurn, "result", turnArrow, "degrees");
    // when its life is up, take its picture away
    const int lifeAfter = t.node(l, "Remembered", { { "name", "life" }, { "otherwise", "0" } }, "the arrow's life after the step");
    const int expired = t.node(l, "Is less than", { { "b", "0.01" } }, "the arrow's time is up");
    t.wire(l, lifeAfter, "value", expired, "a");
    const int ifExpired = t.node(l, "If", {}, "time up?");
    t.wire(l, expired, "yes", ifExpired, "yes");
    t.wire(l, turnArrow, ">", ifExpired, ">");
    const int takeArrow = t.node(l, "Remove a 2D thing", {}, "the arrow's picture");
    t.wire(l, ifExpired, "then", takeArrow, ">");
    t.wire(l, arrowPicture, "value", takeArrow, "id");
    tails = { { takeArrow, ">" }, { ifExpired, "else" }, { ifFly, "else" } };
    t.part = "The picture, the camera and the coin line";
    const int camera = t.node(l, "2D camera looks at", { { "height", "10" } });
    join(camera);
    t.wire(l, hereDrawn, "pos", camera, "pos");
    const int got = t.node(l, "Remembered", { { "name", "got" }, { "otherwise", "0" } }, "coins so far");
    const int words = t.node(l, "Join words", { { "a", "Coins: " } }, "the coin line");
    t.wire(l, got, "value", words, "b");
    const int coinsText = t.node(l, "Show text on screen", { { "name", "coins" } }, "coins so far");
    t.hud = coinsText;
    t.wire(l, camera, ">", coinsText, ">");
    t.wire(l, words, "text", coinsText, "text");

    t.part = "Touching";
    const int count5 = t.node(l, "How many in a list", {}, "how many coins");
    const int placesCount = t.node(l, "Remembered", { { "name", "places" } }, "the coin places");
    t.wire(l, placesCount, "value", count5, "list");
    const int again = t.node(l, "Do it again", {}, "once per coin");
    t.again = again;
    t.wire(l, count5, "count", again, "times");
    t.wire(l, coinsText, ">", again, ">");
    const int placesNow = t.node(l, "Remembered", { { "name", "places" } }, "the coin places");
    const int thisPlace = t.node(l, "Item of a list", {}, "this coin's place");
    t.wire(l, placesNow, "value", thisPlace, "list");
    t.wire(l, again, "count", thisPlace, "index");
    const int far = t.node(l, "How far", {}, "bean to this coin");
    t.wire(l, herePlace, "pos", far, "a");
    t.wire(l, thisPlace, "item", far, "b");
    const int closeBy = t.node(l, "Is less than", { { "b", "0.8" } }, "close to the coin");
    t.coinTouch = closeBy;
    t.wire(l, far, "metres", closeBy, "a");
    const int key = t.node(l, "Join words", { { "a", "c" } }, "this coin's name");
    t.wire(l, again, "count", key, "b");
    const int taken = t.node(l, "Remembered", { { "otherwise", "0" } }, "is it taken?");
    t.wire(l, key, "text", taken, "name");
    const int free = t.node(l, "Is the same", { { "b", "0" } }, "not taken yet");
    t.wire(l, taken, "value", free, "a");
    const int pick = t.node(l, "Both", {}, "close and not taken");
    t.wire(l, closeBy, "yes", pick, "a");
    t.wire(l, free, "yes", pick, "b");
    const int ifPick = t.node(l, "If", {}, "pick it up?");
    t.wire(l, again, "each", ifPick, ">");
    t.wire(l, pick, "yes", ifPick, "yes");
    const int markTaken = t.node(l, "Remember", { { "value", "1" } }, "mark it taken");
    t.wire(l, key, "text", markTaken, "name");
    t.wire(l, ifPick, "then", markTaken, ">");
    const int picturesNow = t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures");
    const int thisPicture = t.node(l, "Item of a list", {}, "this coin's picture");
    t.wire(l, picturesNow, "value", thisPicture, "list");
    t.wire(l, again, "count", thisPicture, "index");
    const int takePicture = t.node(l, "Remove a 2D thing", {}, "the coin picture");
    t.wire(l, thisPicture, "item", takePicture, "id");
    t.wire(l, markTaken, ">", takePicture, ">");
    const int plusOne = t.node(l, "Add", { { "b", "1" } }, "one more");
    t.wire(l, got, "value", plusOne, "a");
    const int count = t.node(l, "Remember", { { "name", "got" } }, "count it");
    t.wire(l, takePicture, ">", count, ">");
    t.wire(l, plusOne, "sum", count, "value");

    t.part = "The door";
    const int pressed = t.node(l, "Key was just pressed", { { "key", "E" } });
    const int doorHere = t.node(l, "Where the dungeon ends", {}, "the door on the grid");
    const int farDoor = t.node(l, "How far", {}, "bean to the door");
    t.wire(l, herePlace, "pos", farDoor, "a");
    t.wire(l, doorHere, "pos", farDoor, "b");
    const int atDoor = t.node(l, "Is less than", { { "b", "2" } }, "at the door");
    t.wire(l, farDoor, "metres", atDoor, "a");
    const int enough = t.node(l, "Is more than", { { "b", "4.5" } }, "all five coins");
    t.wire(l, got, "value", enough, "a");
    const int both1 = t.node(l, "Both", {}, "E at the door");
    t.wire(l, pressed, "pressed", both1, "a");
    t.wire(l, atDoor, "yes", both1, "b");
    const int knock = t.node(l, "If", {}, "knock on the door?");
    t.knock = knock;
    t.wire(l, again, "done", knock, ">");
    t.wire(l, both1, "yes", knock, "yes");
    const int allFive = t.node(l, "If", {}, "all five coins?");
    t.wire(l, knock, "then", allFive, ">");
    t.wire(l, enough, "yes", allFive, "yes");
    const int wonText = t.node(l, "Show text on screen", { { "name", "status" }, { "text", "Level won!" }, { "y", "60" } }, "won");
    t.wonText = wonText;
    t.wire(l, allFive, "then", wonText, ">");
    const int lockedText = t.node(l, "Show text on screen", { { "name", "status" }, { "text", "The door is locked: collect all 5 coins first!" }, { "y", "60" } }, "locked");
    t.wire(l, allFive, "else", lockedText, ">");
    return t;
}

// Lesson n5 (U4b, "the node library can build a game"): a small 3D game made only of the nodes added for it. A flat floor, a row of
// crates and a gate (a box with a name); you are a walker with the mannequin shown on it (Space jumps); a guard on your side and an
// enemy with an enemy mind that walks up and fights it; both healths on the screen; E finds the gate by its name, lifts it and turns it
// green. tools/lessons/check_node_lessons.py runs it in a Blank project ("arena").
struct Arena : Lesson {
    int start = 0, floor = 0, again = 0, crate = 0, gate = 0, gateName = 0, walker = 0, man = 0, guard = 0, foe = 0, mind = 0;
    int think = 0, walk = 0, move = 0, thinks = 0, fight = 0, guardText = 0, foeText = 0, open = 0, named = 0, lift = 0, green = 0;
};

Arena buildArena(const NodeLibrary& l) {
    Arena t;
    t.g.name = "Arena";
    t.part = "The arena";
    t.start = t.node(l, "When the game starts");
    t.floor = t.node(l, "Make a flat floor", { { "size", "24 0 24" }, { "color", "0.35 0.45 0.35" } }, "the floor");
    t.again = t.node(l, "Do it again", { { "times", "4" } }, "four crates");
    // Crate number n stands at across n * 3 - 7.5, half a metre up, 6 m along.
    const int apart = t.node(l, "Times", { { "b", "3" } }, "crate: across");
    const int middle = t.node(l, "Take away", { { "b", "7.5" } }, "crate: from the middle");
    const int where = t.node(l, "Place", { { "y", "0.5" }, { "z", "-6" } }, "crate: where");
    t.crate = t.node(l, "Make a box", { { "size", "1 1 1" }, { "color", "0.6 0.45 0.3" } }, "a crate");
    t.gate = t.node(l, "Make a box", { { "pos", "0 1.5 -9" }, { "size", "4 3 0.4" }, { "color", "0.5 0.5 0.55" } }, "the gate");
    t.gateName = t.node(l, "Give a box or ball a name", { { "name", "gate" } });
    t.wire(l, t.start, ">", t.floor, ">");
    t.wire(l, t.floor, ">", t.again, ">");
    t.wire(l, t.again, "count", apart, "a");
    t.wire(l, apart, "result", middle, "a");
    t.wire(l, middle, "result", where, "x");
    t.wire(l, t.again, "each", t.crate, ">");
    t.wire(l, where, "pos", t.crate, "pos");
    t.wire(l, t.again, "done", t.gate, ">");
    t.wire(l, t.gate, ">", t.gateName, ">");
    t.wire(l, t.gate, "body", t.gateName, "body");

    t.part = "You";
    t.walker = t.node(l, "Make a walker", { { "pos", "0 0.1 4" } });
    const int keepWalker = t.node(l, "Remember", { { "name", "me" } }, "the walker");
    const int load = t.node(l, "Load a model");
    t.man = t.node(l, "Show a model", { { "pos", "0 0 4" } });
    const int keepMan = t.node(l, "Remember", { { "name", "man" } }, "the mannequin");
    t.wire(l, t.gateName, ">", t.walker, ">");
    t.wire(l, t.walker, ">", keepWalker, ">");
    t.wire(l, t.walker, "walker", keepWalker, "value");
    t.wire(l, keepWalker, ">", load, ">");
    t.wire(l, load, ">", t.man, ">");
    t.wire(l, load, "model", t.man, "model");
    t.wire(l, t.man, ">", keepMan, ">");
    t.wire(l, t.man, "instance", keepMan, "value");

    t.part = "The fight";
    t.guard = t.node(l, "Make a fighter", { { "pos", "-3 0 -3" }, { "side", "0" } }, "the guard (your side)");
    const int keepGuard = t.node(l, "Remember", { { "name", "guard" } }, "the guard");
    t.foe = t.node(l, "Make a fighter", { { "pos", "5 0 1" }, { "side", "1" } }, "the enemy");
    const int keepFoe = t.node(l, "Remember", { { "name", "foe" } }, "the enemy");
    t.mind = t.node(l, "Give a fighter an enemy mind", { { "aggression", "0.6" } });
    t.wire(l, keepMan, ">", t.guard, ">");
    t.wire(l, t.guard, ">", keepGuard, ">");
    t.wire(l, t.guard, "fighter", keepGuard, "value");
    t.wire(l, keepGuard, ">", t.foe, ">");
    t.wire(l, t.foe, ">", keepFoe, ">");
    t.wire(l, t.foe, "fighter", keepFoe, "value");
    t.wire(l, keepFoe, ">", t.mind, ">");
    t.wire(l, t.foe, "fighter", t.mind, "fighter");

    t.part = "Every frame";
    t.think = t.node(l, "Every frame");
    const int me = t.node(l, "Remembered", { { "name", "me" } }, "the walker");
    const int man = t.node(l, "Remembered", { { "name", "man" } }, "the mannequin");
    const int dir = t.node(l, "Walk direction (W A S D)");
    const int jump = t.node(l, "Key is held down", { { "key", "Space" } }, "jump");
    t.walk = t.node(l, "Walk a walker", { { "speed", "3" } });
    const int feet = t.node(l, "Where is the walker");
    t.move = t.node(l, "Move a model", {}, "the mannequin on the walker");
    t.wire(l, t.think, ">", t.walk, ">");
    t.wire(l, me, "value", t.walk, "walker");
    t.wire(l, dir, "direction", t.walk, "direction");
    t.wire(l, jump, "held", t.walk, "jump");
    t.wire(l, me, "value", feet, "walker");
    t.wire(l, t.walk, ">", t.move, ">");
    t.wire(l, man, "value", t.move, "instance");
    t.wire(l, feet, "pos", t.move, "pos");
    t.wire(l, dir, "direction", t.move, "facing");
    const int len = t.node(l, "Length of a place");
    const int moving = t.node(l, "Is more than", { { "b", "0.1" } });
    const int branch = t.node(l, "If", {}, "walking or standing");
    const int playWalk = t.node(l, "Play animation", { { "clip", "Walk_Loop" } }, "walking");
    const int playIdle = t.node(l, "Play animation", { { "clip", "Idle_Loop" } }, "standing");
    const int follow = t.node(l, "Camera follows", { { "distance", "6" }, { "height", "3" } });
    t.wire(l, dir, "direction", len, "v");
    t.wire(l, len, "length", moving, "a");
    t.wire(l, t.move, ">", branch, ">");
    t.wire(l, moving, "yes", branch, "yes");
    t.wire(l, branch, "then", playWalk, ">");
    t.wire(l, branch, "else", playIdle, ">");
    t.wire(l, man, "value", playWalk, "instance");
    t.wire(l, man, "value", playIdle, "instance");
    t.wire(l, playWalk, ">", follow, ">");
    t.wire(l, playIdle, ">", follow, ">");
    t.wire(l, man, "value", follow, "instance");

    const int foe = t.node(l, "Remembered", { { "name", "foe" } }, "the enemy");
    const int guard = t.node(l, "Remembered", { { "name", "guard" } }, "the guard");
    t.thinks = t.node(l, "Enemy thinks");
    t.fight = t.node(l, "Run the fight");
    t.wire(l, follow, ">", t.thinks, ">");
    t.wire(l, foe, "value", t.thinks, "fighter");
    t.wire(l, t.think, "dt", t.thinks, "seconds");
    t.wire(l, t.thinks, ">", t.fight, ">");
    t.wire(l, t.think, "dt", t.fight, "seconds");
    const int guardHealth = t.node(l, "Fighter's health", {}, "the guard");
    const int foeHealth = t.node(l, "Fighter's health", {}, "the enemy");
    const int guardWords = t.node(l, "Join words", { { "a", "Guard " } }, "the guard's line");
    const int foeWords = t.node(l, "Join words", { { "a", "Enemy " } }, "the enemy's line");
    t.guardText = t.node(l, "Show text on screen", { { "name", "guard" } }, "the guard's health");
    t.foeText = t.node(l, "Show text on screen", { { "name", "foe" }, { "y", "56" }, { "color", "1 0.6 0.5" } }, "the enemy's health");
    t.wire(l, guard, "value", guardHealth, "fighter");
    t.wire(l, foe, "value", foeHealth, "fighter");
    t.wire(l, guardHealth, "health", guardWords, "b");
    t.wire(l, foeHealth, "health", foeWords, "b");
    t.wire(l, guardWords, "text", t.guardText, "text");
    t.wire(l, foeWords, "text", t.foeText, "text");
    t.wire(l, t.fight, ">", t.guardText, ">");
    t.wire(l, t.guardText, ">", t.foeText, ">");

    t.part = "The gate";
    const int pressed = t.node(l, "Key was just pressed", { { "key", "E" } });
    t.open = t.node(l, "If", {}, "E opens the gate");
    t.named = t.node(l, "Box or ball named", { { "name", "gate" } });
    t.lift = t.node(l, "Put a box or ball at", { { "pos", "0 4.5 -9" } }, "the gate, lifted");
    t.green = t.node(l, "Colour a box or ball", { { "color", "0.2 0.8 0.3" } }, "the gate, open");
    t.wire(l, t.foeText, ">", t.open, ">");
    t.wire(l, pressed, "pressed", t.open, "yes");
    t.wire(l, t.open, "then", t.lift, ">");
    t.wire(l, t.named, "body", t.lift, "body");
    t.wire(l, t.lift, ">", t.green, ">");
    t.wire(l, t.named, "body", t.green, "body");
    return t;
}

// Lesson n6 (U4b round 2): the 2D base kit's game (kits/2d_base, twod_base.lua) from a Blank project with nodes only. Its stone
// and brick level is painted from rows of text (no 2D panel file), the green bean walks and jumps on it with a camera that
// follows, a sword goes with it and E swings it at the red bean, four coins vanish and count, and the door stands at the end.
// Kenney's pictures are the kit's own (CC0), imported into assets/textures/.
struct Base : Lesson {
    int start = 0, think = 0, runNode = 0, jumpNode = 0, tiles = 0, attack = 0, beaten = 0;
};

Base buildBase(const NodeLibrary& l) {
    Base t;
    NodeGraph& g = t.g;
    g.name = "Base";
    t.part = "The look";
    t.start = t.node(l, "When the game starts");
    int prev = t.start;
    auto chain = [&](int next) {
        t.wire(l, prev, ">", next, ">");
        prev = next;
    };
    chain(t.node(l, "2D background colour", { { "color", "0.94 0.93 0.9" } }, "the paper the scribbles are drawn on"));
    auto sheet = [&](const char* name, const char* image, const char* columns, const std::string& why) {
        const int n = t.node(l, "Load a sprite sheet", { { "name", name }, { "image", image }, { "columns", columns }, { "smooth", "yes" } }, why);
        chain(n);
        return n;
    };
    const int tileSheet = sheet("tiles", "kenney_tiles.png", "2", "the brick and the stone");
    const int heroSheet = sheet("hero", "character_roundGreen.png", "1", "the green bean");
    const int swordSheet = sheet("sword", "item_sword.png", "1", "the sword");
    const int beanSheet = sheet("bean", "character_roundRed.png", "1", "the red bean");
    const int coinSheet = sheet("coin", "tile_coin.png", "1", "a coin");
    const int doorSheet = sheet("door", "tile_door.png", "1", "the door");
    chain(t.node(l, "Show text on screen", { { "name", "credit" }, { "text", "Art: Kenney (kenney.nl), CC0" }, { "y", "680" }, { "color", "0.17 0.15 0.13" } }, "the credit"));

    t.part = "The level";
    // The kit's rows, top first: # brick, = a stone ledge, . empty; its bottom left corner at 0, 0, one unit a tile.
    t.tiles = t.node(l, "Paint a tile map",
                     { { "rows", "#..............................#|#..............................#|#.............====.............#|"
                                 "#..............................#|#.......===..........===.......#|#..............................#|"
                                 "#..............................#|#..............................#|################################" },
                       { "legend", "#=" } },
                     "the level");
    chain(t.tiles);
    t.wire(l, tileSheet, "atlas", t.tiles, "atlas");
    const int doorWhere = t.node(l, "Place", { { "x", "29" }, { "y", "1.75" }, { "z", "0" } }, "where the door stands");
    const int door = t.node(l, "Show a sprite", { { "size", "1.5 1.5 0" } }, "the door");
    chain(door);
    t.wire(l, doorSheet, "atlas", door, "atlas");
    t.wire(l, doorWhere, "pos", door, "pos");

    t.part = "The green bean and its sword";
    const int heroBody = t.node(l, "Make a 2D body", { { "pos", "3 2 0" }, { "size", "0.7 1 0" } }, "the green bean");
    chain(heroBody);
    const int keepHero = t.node(l, "Remember", { { "name", "hero" } }, "the green bean's body");
    chain(keepHero);
    t.wire(l, heroBody, "body", keepHero, "value");
    const int heroSprite = t.node(l, "Show a sprite", { { "size", "1.1 1.1 0" } }, "the green bean's picture: it follows its body");
    chain(heroSprite);
    t.wire(l, heroSheet, "atlas", heroSprite, "atlas");
    t.wire(l, heroBody, "body", heroSprite, "body");
    const int swordBody = t.node(l, "Make a 2D body", { { "pos", "3.8 2 0" }, { "size", "0.9 0.5 0" }, { "solid", "no" }, { "gravity", "0" } },
                                 "the sword's reach (a body that only senses)");
    chain(swordBody);
    const int keepSwordBody = t.node(l, "Remember", { { "name", "swordBody" } }, "the sword's reach");
    chain(keepSwordBody);
    t.wire(l, swordBody, "body", keepSwordBody, "value");
    const int swordSprite = t.node(l, "Show a sprite", { { "size", "0.45 0.7 0" } }, "the sword's picture");
    chain(swordSprite);
    t.wire(l, swordSheet, "atlas", swordSprite, "atlas");
    const int keepSword = t.node(l, "Remember", { { "name", "sword" } }, "the sword's picture");
    chain(keepSword);
    t.wire(l, swordSprite, "sprite", keepSword, "value");

    t.part = "The red bean";
    const int beanBody = t.node(l, "Make a 2D body", { { "pos", "14 2 0" }, { "size", "0.7 1 0" } }, "the red bean");
    chain(beanBody);
    const int keepBean = t.node(l, "Remember", { { "name", "bean" } }, "the red bean's body");
    chain(keepBean);
    t.wire(l, beanBody, "body", keepBean, "value");
    const int beanSprite = t.node(l, "Show a sprite", { { "size", "1.1 1.1 0" } }, "the red bean's picture: it follows its body");
    chain(beanSprite);
    t.wire(l, beanSheet, "atlas", beanSprite, "atlas");
    t.wire(l, beanBody, "body", beanSprite, "body");
    const int keepBeanSprite = t.node(l, "Remember", { { "name", "beanSprite" } }, "the red bean's picture");
    chain(keepBeanSprite);
    t.wire(l, beanSprite, "sprite", keepBeanSprite, "value");

    t.part = "The coins";
    int last = t.node(l, "A new empty list", {}, "the coin places");
    const char* cx[] = { "9", "13", "18", "26" };
    const char* cy[] = { "1.8", "4", "1.8", "4" };
    for (int i = 0; i < 4; ++i) {
        const int where = t.node(l, "Place", { { "x", cx[i] }, { "y", cy[i] }, { "z", "0" } }, std::string("coin ") + std::to_string(i + 1));
        const int add = t.node(l, "Add to a list", {}, std::string("coin ") + std::to_string(i + 1));
        t.wire(l, last, "list", add, "list");
        t.wire(l, where, "pos", add, "item");
        chain(add);
        last = add;
    }
    const int keepPlaces = t.node(l, "Remember", { { "name", "places" } }, "the coin places");
    chain(keepPlaces);
    t.wire(l, last, "list", keepPlaces, "value");
    const int keepBodies = t.node(l, "Remember", { { "name", "coinBodies" } }, "the coin bodies");
    chain(keepBodies);
    t.wire(l, t.node(l, "A new empty list", {}, "the coin bodies"), "list", keepBodies, "value");
    const int keepPictures = t.node(l, "Remember", { { "name", "coinPictures" } }, "the coin pictures");
    chain(keepPictures);
    t.wire(l, t.node(l, "A new empty list", {}, "the coin pictures"), "list", keepPictures, "value");
    const int each = t.node(l, "For each", {}, "every coin place");
    t.wire(l, t.node(l, "Remembered", { { "name", "places" } }, "the coin places"), "value", each, "list");
    chain(each);
    const int coinBody = t.node(l, "Make a 2D body", { { "size", "0.5 0.5 0" }, { "solid", "no" }, { "gravity", "0" } }, "a coin body");
    t.wire(l, each, "each", coinBody, ">");
    t.wire(l, each, "item", coinBody, "pos");
    const int keepCoinBody = t.node(l, "Add to a list", {}, "keep the body");
    t.wire(l, t.node(l, "Remembered", { { "name", "coinBodies" } }, "the coin bodies"), "value", keepCoinBody, "list");
    t.wire(l, coinBody, "body", keepCoinBody, "item");
    t.wire(l, coinBody, ">", keepCoinBody, ">");
    const int coinSprite = t.node(l, "Show a sprite", { { "size", "0.6 0.6 0" } }, "a coin picture");
    t.wire(l, coinSheet, "atlas", coinSprite, "atlas");
    t.wire(l, each, "item", coinSprite, "pos");
    t.wire(l, keepCoinBody, ">", coinSprite, ">");
    const int keepCoinPicture = t.node(l, "Add to a list", {}, "keep the picture");
    t.wire(l, t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures"), "value", keepCoinPicture, "list");
    t.wire(l, coinSprite, "sprite", keepCoinPicture, "item");
    t.wire(l, coinSprite, ">", keepCoinPicture, ">");

    t.part = "Every frame: walk, jump, the sword, the camera";
    t.think = t.node(l, "Every frame");
    const int hero = t.node(l, "Remembered", { { "name", "hero" } }, "the green bean's body");
    const int stick = t.node(l, "Stick or arrows of an action", { { "name", "move" } }, "A and D");
    const int across = t.node(l, "Across of a place");
    t.wire(l, stick, "direction", across, "v");
    const int speed = t.node(l, "Times", { { "b", "5" } }, "5 tiles a second");
    t.wire(l, across, "x", speed, "a");
    t.runNode = t.node(l, "Run with a body");
    t.wire(l, t.think, ">", t.runNode, ">");
    t.wire(l, hero, "value", t.runNode, "body");
    t.wire(l, speed, "result", t.runNode, "vx");
    const int jumpIf = t.node(l, "If", {}, "Space pressed?");
    t.wire(l, t.runNode, ">", jumpIf, ">");
    t.wire(l, t.node(l, "Action was just pressed", { { "name", "jump" } }, "Space"), "pressed", jumpIf, "yes");
    t.jumpNode = t.node(l, "Jump with a body", { { "speed", "11" } });
    t.wire(l, jumpIf, "then", t.jumpNode, ">");
    t.wire(l, hero, "value", t.jumpNode, "body");
    const int where = t.node(l, "Where is the body", {}, "the green bean");
    t.wire(l, hero, "value", where, "body");
    const int inFront = t.node(l, "Add", {}, "a little in front of it");
    t.wire(l, where, "pos", inFront, "a");
    t.wire(l, t.node(l, "Place", { { "x", "0.8" }, { "y", "0" }, { "z", "0" } }, "how far in front"), "pos", inFront, "b");
    const int putSword = t.node(l, "Put a body at", {}, "the sword's reach goes with the bean");
    t.wire(l, jumpIf, "else", putSword, ">");
    t.wire(l, t.jumpNode, ">", putSword, ">");
    t.wire(l, t.node(l, "Remembered", { { "name", "swordBody" } }, "the sword's reach"), "value", putSword, "body");
    t.wire(l, inFront, "sum", putSword, "pos");
    const int moveSword = t.node(l, "Move a sprite", {}, "the sword's picture with it");
    t.wire(l, putSword, ">", moveSword, ">");
    t.wire(l, t.node(l, "Remembered", { { "name", "sword" } }, "the sword's picture"), "value", moveSword, "sprite");
    t.wire(l, inFront, "sum", moveSword, "pos");
    const int camera = t.node(l, "2D camera looks at", { { "height", "10" } });
    t.wire(l, moveSword, ">", camera, ">");
    t.wire(l, where, "pos", camera, "pos");
    const int got = t.node(l, "Remembered", { { "name", "got" }, { "otherwise", "0" } }, "coins so far");
    const int words = t.node(l, "Join words", { { "a", "Coins: " } }, "the coin line");
    t.wire(l, got, "value", words, "b");
    const int coinsText = t.node(l, "Show text on screen", { { "name", "coins" }, { "color", "0.17 0.15 0.13" } }, "coins so far");
    t.wire(l, camera, ">", coinsText, ">");
    t.wire(l, words, "text", coinsText, "text");

    t.part = "Every frame: the coins";
    const int again = t.node(l, "Do it again", { { "times", "4" } }, "once per coin");
    t.wire(l, coinsText, ">", again, ">");
    const int thisBody = t.node(l, "Item of a list", {}, "this coin's body");
    t.wire(l, t.node(l, "Remembered", { { "name", "coinBodies" } }, "the coin bodies"), "value", thisBody, "list");
    t.wire(l, again, "count", thisBody, "index");
    const int touching = t.node(l, "Two bodies touch", {}, "the bean and this coin");
    t.wire(l, thisBody, "item", touching, "a");
    t.wire(l, hero, "value", touching, "b");
    const int key = t.node(l, "Join words", { { "a", "c" } }, "this coin's name");
    t.wire(l, again, "count", key, "b");
    const int taken = t.node(l, "Remembered", { { "otherwise", "0" } }, "is it taken?");
    t.wire(l, key, "text", taken, "name");
    const int free = t.node(l, "Is the same", { { "b", "0" } }, "not taken yet");
    t.wire(l, taken, "value", free, "a");
    const int pick = t.node(l, "Both", {}, "touching and not taken");
    t.wire(l, touching, "touching", pick, "a");
    t.wire(l, free, "yes", pick, "b");
    const int ifPick = t.node(l, "If", {}, "pick it up?");
    t.wire(l, again, "each", ifPick, ">");
    t.wire(l, pick, "yes", ifPick, "yes");
    const int markTaken = t.node(l, "Remember", { { "value", "1" } }, "mark it taken");
    t.wire(l, key, "text", markTaken, "name");
    t.wire(l, ifPick, "then", markTaken, ">");
    const int thisPicture = t.node(l, "Item of a list", {}, "this coin's picture");
    t.wire(l, t.node(l, "Remembered", { { "name", "coinPictures" } }, "the coin pictures"), "value", thisPicture, "list");
    t.wire(l, again, "count", thisPicture, "index");
    const int parkCoin = t.node(l, "Put a body at", {}, "park the coin body far away");
    t.wire(l, thisBody, "item", parkCoin, "body");
    t.wire(l, t.node(l, "Place", { { "x", "-100" }, { "y", "-100" }, { "z", "0" } }, "far away"), "pos", parkCoin, "pos");
    t.wire(l, markTaken, ">", parkCoin, ">");
    const int takePicture = t.node(l, "Remove a 2D thing", {}, "the coin picture");
    t.wire(l, thisPicture, "item", takePicture, "id");
    t.wire(l, parkCoin, ">", takePicture, ">");
    const int plusOne = t.node(l, "Add", { { "b", "1" } }, "one more");
    t.wire(l, got, "value", plusOne, "a");
    const int count = t.node(l, "Remember", { { "name", "got" } }, "count it");
    t.wire(l, takePicture, ">", count, ">");
    t.wire(l, plusOne, "sum", count, "value");

    t.part = "Every frame: E swings the sword at the red bean";
    const int swordNow = t.node(l, "Remembered", { { "name", "swordBody" } }, "the sword's reach");
    const int bean = t.node(l, "Remembered", { { "name", "bean" } }, "the red bean's body");
    const int hits = t.node(l, "Two bodies touch", {}, "the sword's reach on the red bean");
    t.wire(l, swordNow, "value", hits, "a");
    t.wire(l, bean, "value", hits, "b");
    const int beatenNow = t.node(l, "Remembered", { { "name", "beaten" }, { "otherwise", "0" } }, "beaten already?");
    const int standing = t.node(l, "Is the same", { { "b", "0" } }, "still standing");
    t.wire(l, beatenNow, "value", standing, "a");
    const int swingHits = t.node(l, "Both", {}, "E and the sword on it");
    t.wire(l, t.node(l, "Action was just pressed", { { "name", "interact" } }, "E"), "pressed", swingHits, "a");
    t.wire(l, hits, "touching", swingHits, "b");
    const int swing = t.node(l, "Both", {}, "and it still stands");
    t.wire(l, swingHits, "yes", swing, "a");
    t.wire(l, standing, "yes", swing, "b");
    t.attack = t.node(l, "If", {}, "a hit?");
    t.wire(l, again, "done", t.attack, ">");
    t.wire(l, swing, "yes", t.attack, "yes");
    t.beaten = t.node(l, "Remember", { { "name", "beaten" }, { "value", "1" } }, "it is beaten");
    t.wire(l, t.attack, "then", t.beaten, ">");
    const int gone = t.node(l, "Remove a 2D thing", {}, "the red bean's picture");
    t.wire(l, t.beaten, ">", gone, ">");
    t.wire(l, t.node(l, "Remembered", { { "name", "beanSprite" } }, "the red bean's picture"), "value", gone, "id");
    const int park = t.node(l, "Put a body at", {}, "park the red bean far away");
    t.wire(l, gone, ">", park, ">");
    t.wire(l, bean, "value", park, "body");
    t.wire(l, t.node(l, "Place", { { "x", "-50" }, { "y", "-50" }, { "z", "0" } }, "far away"), "pos", park, "pos");
    const int say = t.node(l, "Show text on screen", { { "name", "won" }, { "text", "The red bean is beaten" }, { "y", "50" }, { "color", "0.17 0.15 0.13" } },
                           "say so");
    t.wire(l, park, ">", say, ">");
    return t;
}

CompileOptions level() {
    CompileOptions o;
    o.source = "graph:Walk";
    return o;
}

std::string issues(const CompiledGraph& c) {
    std::string o;
    for (const GraphIssue& i : c.issues) o += std::string(i.error ? "error " : "hint ") + i.code + ": " + i.message + "\n";
    return o;
}

const char* kind(NodeDef::Kind k) {
    switch (k) {
    case NodeDef::Kind::Event: return "event";
    case NodeDef::Kind::Action: return "step";
    case NodeDef::Kind::Flow: return "flow";
    default: return "value";
    }
}

void write(const std::string& dir, const std::string& name, const std::string& text) { std::ofstream(dir + "/" + name) << text; }

} // namespace


namespace {

// The nodes a lesson uses, in the order they are made, as the editor lists them (what the page quotes).
std::string nodesJson(Lesson& w, const NodeLibrary& l) {
    std::ostringstream nodes;
    nodes << "[";
    bool first = true;
    for (const GraphNode& n : w.g.nodes) {
        const NodeDef* d = w.g.nodeDef(l, n);
        if (!d) continue;
        nodes << (first ? "" : ",") << "\n {\"id\":" << n.id << ",\"group\":" << quote(w.group[n.id]) << ",\"role\":" << quote(w.role[n.id]) << ",\"title\":" << quote(d->title)
              << ",\"category\":" << quote(d->category) << ",\"kind\":" << quote(kind(d->kind)) << ",\"doc\":" << quote(d->doc) << ",\"inputs\":[";
        first = false;
        bool f = true;
        for (const PinDef& p : d->inputs) {
            nodes << (f ? "" : ",") << "{\"name\":" << quote(p.name) << ",\"label\":" << quote(p.label) << ",\"type\":" << quote(p.type)
                  << ",\"default\":" << quote(p.fallback) << ",\"typed\":" << quote(n.values.count(p.name) ? n.values.at(p.name) : "") << "}";
            f = false;
        }
        nodes << "],\"outputs\":[";
        f = true;
        for (const PinDef& p : d->outputs) {
            nodes << (f ? "" : ",") << "{\"name\":" << quote(p.name) << ",\"label\":" << quote(p.label) << ",\"type\":" << quote(p.type) << "}";
            f = false;
        }
        nodes << "]}";
    }
    nodes << "\n]\n";
    return nodes.str();
}

} // namespace

TEST(NodeLesson, TheWalkGraphCompilesCleanAndSaysWhatTheLessonQuotes) {
    const NodeLibrary l = lib();
    Walk w = build(l);
    const CompiledGraph c = compileGraph(w.g, l, level());
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.makeBox("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.walkModel("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("hook.Add(\"Think\""), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.cameraBehind("), std::string::npos) << c.lua;
    // G76: a correct graph is not told that 'node' is undefined.
    for (const Diagnostic& d : checkCompiledGraph(c, "walk"))
        EXPECT_EQ(d.message.find("undefined variable 'node'"), std::string::npos) << d.message;

    // The mistakes the lesson makes on purpose.
    NodeGraph unwired = w.g; // 1: the wire from "Every frame" to "Walk a model on the ground" is missing
    unwired.disconnect({ w.think, ">", w.move, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, level());
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = w.g; // 2: words typed into a number box
    typed.find(w.move)->values["speed"] = "fast";
    const CompiledGraph ct = compileGraph(typed, l, level());
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = w.g; // 3: a yes/no dragged into a place pin
    const bool wired = refused.connect(l, { w.moving, "yes", w.move, "dir" });
    EXPECT_FALSE(wired);

    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "walk.graph.json", w.g.toJson());
    write(dir, "walk.lua", c.lua);
    write(dir, "unwired.txt", issues(cu));
    write(dir, "typed.txt", issues(ct));
    write(dir, "refused.txt", wired ? "connected\n" : "refused\n");
    write(dir, "nodes.json", nodesJson(w, l));
}

TEST(NodeLesson, ShowTextOnScreenHasAColourPinAndADarkOutline) {
    // G79: plain white text could not be read on a pale floor.
    const NodeLibrary l = lib();
    const NodeDef* d = l.find("call:node.hudText");
    ASSERT_NE(d, nullptr);
    const PinDef* colour = d->input("color");
    ASSERT_NE(colour, nullptr);
    EXPECT_EQ(colour->label, "Colour");
    EXPECT_EQ(colour->fallback, "Vec(1, 1, 1)");
    EXPECT_NE(std::string(gameNodePrelude()).find("font-effect: outline("), std::string::npos);
}

TEST(NodeLesson, AButtonOnTheScreenStartsTheEventThatNamesIt) {
    // U4b: the graph shows a button, and "When a button is pressed" (with the button's Name) runs the chain after it.
    const NodeLibrary l = lib();
    Lesson t;
    t.g.name = "Button";
    const int start = t.node(l, "When the game starts");
    const int show = t.node(l, "Show a button", { { "name", "go" }, { "text", "Go" } });
    t.wire(l, start, ">", show, ">");
    const int pressed = t.node(l, "When a button is pressed");
    const int same = t.node(l, "Is the same", { { "b", "go" } });
    t.wire(l, pressed, "name", same, "a");
    const int branch = t.node(l, "If");
    t.wire(l, pressed, ">", branch, ">");
    t.wire(l, same, "yes", branch, "yes");
    const int say = t.node(l, "Show text on screen", { { "name", "msg" }, { "text", "Pressed" } });
    t.wire(l, branch, "then", say, ">");
    CompileOptions o;
    o.source = "graph:Button";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.screenButton("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("hook.Add(\"ButtonPressed\""), std::string::npos) << c.lua;
    // The helper fires the event with the button's name.
    EXPECT_NE(std::string(gameNodePrelude()).find("hook.Run(\"ButtonPressed\", { name = name })"), std::string::npos);
}

TEST(NodeLesson, TheSideGraphCompilesClean) {
    const NodeLibrary l = lib();
    Side t = buildSide(l);
    CompileOptions o;
    o.source = "graph:Side";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.twodRun("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.twodJump("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.twodTouching("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.twodCamera("), std::string::npos) << c.lua;
    NodeGraph unwired = t.g; // 1: the wire from "Every frame" to "Run with a body" is missing
    unwired.disconnect({ t.think, ">", t.runNode, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, o);
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = t.g; // 2: words typed into the jump speed
    typed.find(t.jumpNode)->values["speed"] = "high";
    const CompiledGraph ct = compileGraph(typed, l, o);
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = t.g; // 3: a yes/no dragged into the Across pin of Run with a body
    const bool wired = refused.connect(l, { t.coinTouch, "touching", t.runNode, "vx" });
    EXPECT_FALSE(wired);
    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "side.unwired.txt", issues(cu));
    write(dir, "side.typed.txt", issues(ct));
    write(dir, "side.refused.txt", wired ? "connected\n" : "refused\n");
    write(dir, "side.graph.json", t.g.toJson());
    write(dir, "side.lua", c.lua);
    write(dir, "side.nodes.json", nodesJson(t, l));
}

// U4b round 2: the 2D base kit's game, nodes only, compiles clean into the 2D calls the kit's Lua makes.
TEST(NodeLesson, TheBaseGraphMakesThe2dBaseKitsGameWithNodesOnly) {
    const NodeLibrary l = lib();
    Base t = buildBase(l);
    CompileOptions o;
    o.source = "graph:Base";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    for (const char* call : { "node.twodTileMap(", "node.twodBody(", "node.twodSprite(", "node.twodRun(", "node.twodJump(", "node.twodTouching(", "node.twodCamera(",
                              "node.twodRemove(", "node.twodMoveBody(", "node.hudText(" })
        EXPECT_NE(c.lua.find(call), std::string::npos) << call << " missing:\n" << c.lua;
    EXPECT_NE(c.lua.find("################################"), std::string::npos) << "the kit's level, painted from its rows";
    // A wire left out is said: the walking with nothing to start it.
    NodeGraph unwired = t.g;
    unwired.disconnect({ t.think, ">", t.runNode, ">" });
    EXPECT_FALSE(compileGraph(unwired, l, o).issues.empty());
    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "base.graph.json", t.g.toJson());
    write(dir, "base.lua", c.lua);
    write(dir, "base.nodes.json", nodesJson(t, l));
}

TEST(NodeLesson, TheIsoGraphCompilesClean) {
    const NodeLibrary l = lib();
    Iso t = buildIso(l);
    CompileOptions o;
    o.source = "graph:Iso";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.stick(\"move\")"), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.twodCamera("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.isoScreen("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.twodMove("), std::string::npos) << c.lua;
    NodeGraph unwired = t.g; // 1: the wire from "Every frame" to "Move a body" is missing
    unwired.disconnect({ t.think, ">", t.move, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, o);
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = t.g; // 2: words typed into the walking speed
    typed.find(t.speed)->values["b"] = "fast";
    const CompiledGraph ct = compileGraph(typed, l, o);
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = t.g; // 3: a yes/no dragged into the Left (pixels) pin of the won text
    const bool wired = refused.connect(l, { t.coinTouch, "yes", t.wonText, "x" });
    EXPECT_FALSE(wired);
    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "iso.unwired.txt", issues(cu));
    write(dir, "iso.typed.txt", issues(ct));
    write(dir, "iso.refused.txt", wired ? "connected\n" : "refused\n");
    write(dir, "iso.graph.json", t.g.toJson());
    write(dir, "iso.lua", c.lua);
    write(dir, "iso.nodes.json", nodesJson(t, l));
}

TEST(NodeLesson, TheDungeonGraphCompilesClean) {
    const NodeLibrary l = lib();
    TopDown t = buildTopDown(l);
    CompileOptions o;
    o.source = "graph:Dungeon";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    EXPECT_NE(c.lua.find("node.keyPressed(\"E\")"), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.removeBody("), std::string::npos) << c.lua;
    EXPECT_NE(c.lua.find("node.hudText("), std::string::npos) << c.lua;
    // The mistakes the lesson makes on purpose.
    NodeGraph unwired = t.g; // 1: the wire from "Show text on screen" (the coin line) to "Do it again" is missing
    unwired.disconnect({ t.hud, ">", t.again, ">" });
    const CompiledGraph cu = compileGraph(unwired, l, o);
    EXPECT_FALSE(cu.issues.empty());
    NodeGraph typed = t.g; // 2: words typed into a number box
    typed.find(t.again)->values["times"] = "many";
    const CompiledGraph ct = compileGraph(typed, l, o);
    EXPECT_FALSE(ct.ok());
    NodeGraph refused = t.g; // 3: a yes/no dragged into the Left (pixels) pin of a text
    const bool wired = refused.connect(l, { t.both1, "yes", t.won, "x" });
    EXPECT_FALSE(wired);
    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "dungeon.unwired.txt", issues(cu));
    write(dir, "dungeon.typed.txt", issues(ct));
    write(dir, "dungeon.refused.txt", wired ? "connected\n" : "refused\n");
    write(dir, "dungeon.graph.json", t.g.toJson());
    write(dir, "dungeon.lua", c.lua);
    write(dir, "dungeon.nodes.json", nodesJson(t, l));
}

TEST(NodeLesson, TheArenaGraphCompilesCleanWithTheGameNodesOnly) {
    // U4b: the floor, named box, walker and fighter nodes make a whole small game together.
    const NodeLibrary l = lib();
    Arena t = buildArena(l);
    CompileOptions o;
    o.source = "graph:Arena";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << issues(c) << c.lua;
    EXPECT_TRUE(c.issues.empty()) << issues(c);
    for (const char* call : { "node.makePlane(", "node.nameBody(", "node.bodyNamed(", "node.putBody(", "node.colourBody(", "node.makeWalker(",
                              "node.walkWalker(", "node.walkerPosition(", "node.makeFighter(", "node.giveEnemyMind(", "node.enemyThinks(",
                              "node.runFight(", "node.fighterHealth(", "node.cameraBehind(", "node.keyPressed(\"E\")" })
        EXPECT_NE(c.lua.find(call), std::string::npos) << call << "\n" << c.lua;
    EXPECT_NE(c.lua.find("hook.Add(\"Think\""), std::string::npos) << c.lua;
    for (const Diagnostic& d : checkCompiledGraph(c, "arena"))
        EXPECT_EQ(d.message.find("undefined variable 'node'"), std::string::npos) << d.message;
    const char* dir = std::getenv("KHY_WRITE_LESSON_DIR");
    if (!dir) return;
    write(dir, "arena.graph.json", t.g.toJson());
    write(dir, "arena.lua", c.lua);
    write(dir, "arena.nodes.json", nodesJson(t, l));
}

#if KHY_ENABLE_LUA
namespace {

// Stand-ins for the bindings the nodes call (input, physics, models, camera), recording what they were asked, so the lesson's rules
// can be played frame by frame with no window.
struct Stage {
    double x = 0, z = 0, axisX = 0, axisY = 0;
    bool pressE = false;
    int removed = 0;                // balls taken away
    std::vector<std::string> texts; // every line of text put on the screen
};

void bind(ScriptVM& vm, Stage& st) {
    vm.registerFunction("input", "define", [](lua_State*) { return 0; });
    vm.registerFunction("input", "held", [](lua_State* L) { lua_pushboolean(L, 0); return 1; });
    vm.registerFunction("input", "pressed", [&st](lua_State* L) { lua_pushboolean(L, st.pressE ? 1 : 0); return 1; });
    vm.registerFunction("input", "axis", [&st](lua_State* L) { lua_pushnumber(L, st.axisX); lua_pushnumber(L, st.axisY); return 2; });
    vm.registerFunction("physics", "box", [](lua_State* L) { lua_pushinteger(L, 1); return 1; });
    vm.registerFunction("physics", "sphere", [](lua_State* L) { lua_pushinteger(L, 2); return 1; });
    vm.registerFunction("physics", "remove", [&st](lua_State*) { ++st.removed; return 0; });
    // A flat floor at height 0 and no walls: what "Walk a model on the ground" needs to stand and walk.
    vm.registerFunction("physics", "raycast", [](lua_State* L) {
        lua_getfield(L, 1, "x");
        lua_getfield(L, 1, "y");
        lua_getfield(L, 1, "z");
        const double ox = lua_tonumber(L, -3), oy = lua_tonumber(L, -2), oz = lua_tonumber(L, -1);
        lua_pop(L, 3);
        lua_getfield(L, 2, "y");
        const double dy = lua_tonumber(L, -1);
        lua_pop(L, 1);
        const double reach = lua_tonumber(L, 3);
        if (dy > -0.5 || oy > reach || oy < 0) {
            lua_pushnil(L);
            return 1;
        }
        lua_newtable(L);
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, ox);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, oz);
        lua_call(L, 3, 1);
        lua_setfield(L, -2, "pos");
        lua_pushnumber(L, oy);
        lua_setfield(L, -2, "distance");
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 1);
        lua_pushnumber(L, 0);
        lua_call(L, 3, 1);
        lua_setfield(L, -2, "normal");
        return 1;
    });
    vm.registerFunction("ui", "open", [](lua_State* L) { lua_pushinteger(L, 1); return 1; });
    vm.registerFunction("ui", "text", [&st](lua_State* L) {
        const char* t = lua_tostring(L, 3);
        st.texts.push_back(t ? t : "");
        return 0;
    });
    vm.registerFunction("ui", "show", [](lua_State*) { return 0; });
    vm.registerFunction("ui", "property", [](lua_State*) { return 0; });
    vm.registerFunction("ui", "onClick", [](lua_State*) { return 0; });
    vm.registerFunction("models", "load", [](lua_State* L) { lua_pushinteger(L, 1); return 1; });
    vm.registerFunction("models", "clips", [](lua_State* L) { lua_newtable(L); return 1; });
    vm.registerFunction("models", "front", [](lua_State* L) { lua_pushnumber(L, 0); return 1; });
    vm.registerFunction("models", "spawn", [&st](lua_State* L) {
        lua_getfield(L, 2, "pos");
        lua_getfield(L, -1, "x");
        lua_getfield(L, -2, "z");
        st.x = lua_tonumber(L, -2);
        st.z = lua_tonumber(L, -1);
        lua_pop(L, 3);
        lua_pushinteger(L, 42);
        return 1;
    });
    vm.registerFunction("models", "play", [](lua_State*) { return 0; });
    vm.registerFunction("models", "position", [&st](lua_State* L) {
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, st.x);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, st.z);
        lua_call(L, 3, 1);
        lua_pushnumber(L, 0);
        return 2;
    });
    vm.registerFunction("models", "move", [&st](lua_State* L) {
        lua_getfield(L, 2, "x");
        lua_getfield(L, 2, "z");
        st.x = lua_tonumber(L, -2);
        st.z = lua_tonumber(L, -1);
        lua_pop(L, 2);
        return 0;
    });
    vm.registerFunction("camera", "hold", [](lua_State*) { return 0; });
    vm.registerFunction("camera", "release", [](lua_State*) { return 0; });
}

bool said(const Stage& st, const std::string& part) {
    for (const std::string& t : st.texts)
        if (t.find(part) != std::string::npos) return true;
    return false;
}

} // namespace

// The rules of lesson n2, played frame by frame on the Lua the graph becomes: five coins, a door that needs all of them and E.
TEST(NodeLesson, TheDungeonRulesWorkInTheLuaItBecomes) {
    const NodeLibrary l = lib();
    TopDown t = buildTopDown(l);
    CompileOptions o;
    o.source = "graph:Dungeon";
    const CompiledGraph c = compileGraph(t.g, l, o);
    ASSERT_TRUE(c.ok()) << c.lua;

    auto run = [&](double sideways, double forwardSeconds, bool pressE) {
        ScriptVM vm;
        Stage st;
        bind(vm, st);
        EXPECT_TRUE(vm.reloadString(c.lua, "graph:Dungeon")) << (vm.errors().empty() ? "" : vm.errors().back().message);
        EXPECT_NEAR(st.z, 2.5, 1e-9) << "the hero starts at the near end";
        st.x = sideways; // stand to one side of the line of coins, or on it
        st.axisY = 1.0;  // W held: forward is along minus, 3 metres a second
        for (int sStep = 0; double(sStep) * 0.05 < forwardSeconds; ++sStep) vm.callHook("Think", 0.05);
        st.axisY = 0.0;
        st.pressE = pressE;
        vm.callHook("Think", 0.05);
        return st;
    };
    {
        const Stage st = run(0.0, 1.3, true);
        EXPECT_EQ(st.removed, 5) << "on the line of coins, every coin touched is taken away";
        EXPECT_TRUE(said(st, "Coins: 5")) << "the coin line counts up to 5";
        EXPECT_TRUE(said(st, "Level won!")) << "all five coins, near the door, E: the door opens";
        EXPECT_FALSE(said(st, "locked"));
    }
    {
        const Stage st = run(0.0, 1.3, false);
        EXPECT_EQ(st.removed, 5);
        EXPECT_FALSE(said(st, "Level won!")) << "all five coins but no E: nothing";
        EXPECT_FALSE(said(st, "locked"));
    }
    {
        const Stage st = run(0.0, 0.5, true);
        EXPECT_FALSE(said(st, "Level won!")) << "E too early, far from the door";
        EXPECT_FALSE(said(st, "locked"));
    }
    {
        const Stage st = run(1.5, 1.3, true);
        EXPECT_EQ(st.removed, 0) << "beside the line of coins: none touched";
        EXPECT_TRUE(said(st, "Coins: 0"));
        EXPECT_TRUE(said(st, "locked")) << "next to the door with no coin: E says the door is locked";
        EXPECT_FALSE(said(st, "Level won!"));
    }
}
#endif
