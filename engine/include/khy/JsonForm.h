#pragma once

#include <cstddef>
#include <string>
#include <vector>

// A JSON file as a form (CB TASKS 1.32, rule R1: every number a game reads is
// editable in the editor). The Code view shows it beside the text: numbers,
// switches and words as fields, objects and lists as groups. A change writes
// only that value's characters back into the text, so the file keeps its own
// layout, comments and order (a hand-aligned table stays aligned).
//
// Notes: a key "// name" next to "name" is that field's explanation (its
// tooltip); "// what" explains the whole object (shown above its fields).
// This is how the games' data files already document themselves.
namespace khy::jsonform {

// One JSON value as read: its kind, where it sits in the text, and its members.
struct Node {
    // What the value is.
    enum class Kind {
        Object, // { ... }
        Array,  // [ ... ]
        Number, // 12, 0.5
        String, // "text"
        Bool,   // true / false
        Null    // null
    };
    Kind kind = Kind::Null;
    std::string key;       // in an object: the member's name; in an array: empty
    size_t start = 0;      // where the value starts in the text
    size_t end = 0;        // one past its last character
    double number = 0.0;   // Number
    bool integer = false;  // Number written without '.', 'e' or 'E'
    std::string text;      // String (unescaped)
    bool boolean = false;  // Bool
    std::vector<Node> kids; // Object members or Array elements, in file order
};

// Reads `text` (JSON). False and a message (with the line) when it is not JSON.
bool parse(const std::string& text, Node& root, std::string* error = nullptr);

// The explanation of `key` in `object`: the string under "// key", else "".
std::string note(const Node& object, const std::string& key);

// A key that only explains another ("// name"): not shown as a field.
bool isNote(const std::string& key);

// How a number is written back: integers without a point; others as short
// as they read back the same (0.7, not 0.69999999999999996).
std::string numberLiteral(double value, bool integer);
// A string as JSON (quotes and escapes).
std::string stringLiteral(const std::string& value);

// Puts `literal` in place of `node`'s value in `text`. Only those characters
// change. The caller parses again before the next edit (spans move).
void replace(std::string& text, const Node& node, const std::string& literal);

} // namespace khy::jsonform
