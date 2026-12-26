# khy/JointLibrary.h

The joint library (Kees 6 Dec 2026, Kreative Destruction design page section 10): one list of the ways two pieces of a breakable structure are tied, as data. A point joint (nail, screw, bracket, rebar) holds with a strength in newtons per joint; a surface joint (plaster, glue, mortar) holds with a strength in pascals over the face the two pieces share. RigidBreakables::addJoint puts one between two parts: it adds its strength to the bond between them, lets go when that bond is overloaded, and lets go on its undo motion (pull, twist, pry, cut) and no other. Each type also names the motion and tool that ties it (a later construction mode builds with the same list). The list is data: loadJson / saveJson read and write a joints.json a game ships, and the editor edits the same rows.

- `enum class JointKind : uint8_t`: How a joint holds: at points (N each) or over a shared face (Pa).
- `struct JointType`: One joint type. Everything but `name` has a default so a data row can leave it out.
- `bool jointMotionValid(const std::string& motion)`: The motions an undo may be.
- `class JointLibrary`: The list of joint types: the seven standard ones plus what a game loads from its joints.json.
- `const JointType* find(const std::string& name) const`: The type called `name`, nullptr when there is none.
- `bool set(const JointType& type, std::string* error = nullptr)`: Adds a type, or replaces the one with its name. False (and `error`) for an empty name, a negative strength or a motion that is not pull, twist, pry or cut.
- `bool remove(const std::string& name)`: Removes the type called `name`; false when there is none.
- `const std::vector<JointType>& types() const`: Every type, in the order they were added.
- `bool loadJson(const std::string& path, std::string* error = nullptr)`: Reads {"joints":[{"name","kind","model","pull","shear","undo","tool","tie","tieTool"}, ...]}: each row adds or replaces a type. False (and `error`) when the file is missing or a row is wrong; rows before it are kept.
- `bool parseJson(const std::string& text, std::string* error = nullptr)`: Reads the same rows from json text instead of a file.
- `std::string toJson() const`: All types as json text, as saveJson writes them.
- `bool saveJson(const std::string& path, std::string* error = nullptr) const`: Writes every type to `path` as {"joints":[...]}; false (and `error`) when the file cannot be written.
- `uint64_t version() const`: Bumps on every change, so a panel or a structure knows to look again.
