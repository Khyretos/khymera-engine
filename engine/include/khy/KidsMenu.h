#pragma once

#include "khy/ProcessEdit.h"

#include <map>
#include <string>
#include <vector>

namespace khy {

// The kids' build menu (task 209g, docs/PROCESS.md "The kids' menu"): pick a goal, change a few numbers and names,
// and the game's process diagram is made. Designed for a gamepad first: six inputs (up, down, left, right, accept,
// back), no text entry (numbers by stepper, names from a list), every screen short. It only decides what to show and
// what an input does; a game, the editor or a test draws and feeds it. The diagram it makes is a normal one
// (ProcessEdit), so a kid can open it in the Game process window and change it.

// What a pad (or keys) say to the menu.
enum class MenuInput : uint8_t { Up, Down, Left, Right, Accept, Back };
bool menuInputFromName(const std::string& name, MenuInput& out); // "up", "down", "left", "right", "accept", "back"

// A goal a kid can pick: it makes a small diagram from a few choices.
struct GoalParam {
    std::string key, label;
    bool number = true;                  // a stepper; else a name from a list
    double min = 0, max = 0, step = 1, value = 0;
    std::string kind;                    // a name list's kind: "zone", "item", "set", "group"
};
// One goal a kid can pick ("Race to the end"): its words and the settings it asks for.
struct Goal {
    std::string id, title, blurb;
    std::vector<GoalParam> params;
};
// Every goal the menu offers, in the order it shows them.
const std::vector<Goal>& goals();
// Makes the preset's diagram into `into` with these values (number params by key; name params by key as text). False with why.
bool makeGoal(const std::string& id, const std::map<std::string, std::string>& names, const std::map<std::string, double>& numbers, ProcessEdit& into,
                std::string* error = nullptr);

// One line on the screen.
struct MenuRow {
    std::string text;       // "Race to the end"
    std::string value;      // "120 seconds" (a stepper or a list: left and right change it)
    bool focus = false;     // the pad is on this row
    bool changes = false;   // left and right change it
};
// What the menu shows now: a title, a hint, the rows and where the pad is.
struct MenuView {
    std::string title, hint, message; // message: a problem or good news, in plain words
    std::vector<MenuRow> rows;
    int focus = 0;
    bool finishable = false;          // the made game can be finished (only on the last screen)
    bool done = false;                // the kid chose to play it
};

// The kids' goal menu: six pad inputs walk it from a goal to a playable game (kidsmenu.* in Lua).
class KidsMenu {
public:
    KidsMenu();
    // The names a kid can pick from, for a kind ("zone", "item", "set", "group"): the game's own, in the order to show. Kinds with none
    // offer the preset's default name.
    void setNames(const std::string& kind, std::vector<std::string> names);
    // Starts again from the goals.
    void open();
    // One press. True when the screen changed.
    bool input(MenuInput in);
    MenuView view() const; // what to draw now
    bool done() const { return m_screen == Screen::Played; } // the kid chose to play the made game
    // The diagram made (empty game until the kid has made one).
    ProcessEdit& edit() { return m_edit; }

private:
    // Where the kid is: picking a goal, setting it up, the game made, playing.
    enum class Screen : uint8_t { Goals, Params, Made, Played };
    std::vector<std::string> names(const GoalParam& p) const; // setNames' list for p's kind, or the preset's default name
    std::string valueText(const GoalParam& p, size_t index) const; // param `index`'s value as the row shows it
    void make(); // makeGoal() with the values picked, into edit()

    Screen m_screen = Screen::Goals;
    size_t m_goal = 0, m_focus = 0;
    std::vector<double> m_numbers;          // the current value of each param of the goal
    std::vector<size_t> m_choices;          // the picked name's index for each name param
    std::map<std::string, std::vector<std::string>> m_names;
    ProcessEdit m_edit;
    std::string m_message;
    bool m_finishable = false;
};

} // namespace khy
