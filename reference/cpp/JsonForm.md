# khy/JsonForm.h

A JSON file as a form (CB TASKS 1.32, rule R1: every number a game reads is editable in the editor). The Code view shows it beside the text: numbers, switches and words as fields, objects and lists as groups. A change writes only that value's characters back into the text, so the file keeps its own layout, comments and order (a hand-aligned table stays aligned).

- `struct Node`: One JSON value as read: its kind, where it sits in the text, and its members.
- `enum class Kind`: What the value is.
- `bool parse(const std::string& text, Node& root, std::string* error = nullptr)`: Reads `text` (JSON). False and a message (with the line) when it is not JSON.
- `std::string note(const Node& object, const std::string& key)`: The explanation of `key` in `object`: the string under "// key", else "".
- `bool isNote(const std::string& key)`: A key that only explains another ("// name"): not shown as a field.
- `std::string numberLiteral(double value, bool integer)`: How a number is written back: integers without a point; others as short as they read back the same (0.7, not 0.69999999999999996).
- `std::string stringLiteral(const std::string& value)`: A string as JSON (quotes and escapes).
- `void replace(std::string& text, const Node& node, const std::string& literal)`: Puts `literal` in place of `node`'s value in `text`. Only those characters change. The caller parses again before the next edit (spans move).
