#pragma once
// The joint library (Kees 6 Dec 2026, Kreative Destruction design page section 10): one list of the ways two pieces
// of a breakable structure are tied, as data. A point joint (nail, screw, bracket, rebar) holds with a strength in
// newtons per joint; a surface joint (plaster, glue, mortar) holds with a strength in pascals over the face the two
// pieces share. RigidBreakables::addJoint puts one between two parts: it adds its strength to the bond between them,
// lets go when that bond is overloaded, and lets go on its undo motion (pull, twist, pry, cut) and no other. Each type
// also names the motion and tool that ties it (a later construction mode builds with the same list). The list is
// data: loadJson / saveJson read and write a joints.json a game ships, and the editor edits the same rows.
//
//   khy::JointLibrary lib;                      // starts with nail, screw, bracket, rebar, plaster, glue, mortar
//   lib.loadJson(path);                          // replaces / adds the types in the file
//   const khy::JointType* nail = lib.find("nail");
#include <cstdint>
#include <string>
#include <vector>

namespace khy {

// How a joint holds: at points (N each) or over a shared face (Pa).
enum class JointKind : uint8_t {
    Point,   // strength in N per joint (a nail, a screw, a bracket, a rebar tie)
    Surface, // strength in Pa over the shared face (plaster, glue, mortar)
};

// One joint type. Everything but `name` has a default so a data row can leave it out.
struct JointType {
    std::string name;
    std::string model;          // the picture a game shows for it (a model path or id; free text)
    JointKind kind = JointKind::Point;
    float pull = 600.0f;        // holds against being pulled apart: N per joint (Point), Pa (Surface)
    float shear = 900.0f;       // holds against sliding: the same units
    std::string undo = "pull";  // the motion that lets it go: "pull", "twist", "pry" or "cut"
    std::string tool;           // the tool that does the undo best ("claw hammer"); free text, a game maps it to its tools
    std::string tie = "hammer"; // the motion that makes it, for a construction mode ("hammer", "drive", "spread", "pour", "bolt")
    std::string tieTool;        // the tool that makes it
};

// The motions an undo may be.
bool jointMotionValid(const std::string& motion);

// The list of joint types: the seven standard ones plus what a game loads from its joints.json.
class JointLibrary {
public:
    JointLibrary(); // the seven standard types
    // The type called `name`, nullptr when there is none.
    const JointType* find(const std::string& name) const;
    // Adds a type, or replaces the one with its name. False (and `error`) for an empty name, a negative strength or a
    // motion that is not pull, twist, pry or cut.
    bool set(const JointType& type, std::string* error = nullptr);
    // Removes the type called `name`; false when there is none.
    bool remove(const std::string& name);
    // Every type, in the order they were added.
    const std::vector<JointType>& types() const { return m_types; }
    // Reads {"joints":[{"name","kind","model","pull","shear","undo","tool","tie","tieTool"}, ...]}: each row adds or
    // replaces a type. False (and `error`) when the file is missing or a row is wrong; rows before it are kept.
    bool loadJson(const std::string& path, std::string* error = nullptr);
    // Reads the same rows from json text instead of a file.
    bool parseJson(const std::string& text, std::string* error = nullptr);
    // All types as json text, as saveJson writes them.
    std::string toJson() const;
    // Writes every type to `path` as {"joints":[...]}; false (and `error`) when the file cannot be written.
    bool saveJson(const std::string& path, std::string* error = nullptr) const;
    // Bumps on every change, so a panel or a structure knows to look again.
    uint64_t version() const { return m_version; }

private:
    std::vector<JointType> m_types;
    uint64_t m_version = 1;
};

} // namespace khy
