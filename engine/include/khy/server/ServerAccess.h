#pragma once

#include <string>
#include <vector>

namespace khy::server {

// Who may join and who may run console commands (docs/SERVER_HOSTING.md
// "Security"), like 7 Days to Die's serveradmin.xml: saveDir/access.json.
//
//   { "admins": ["Kees"],
//     "bans": [ { "name": "griefer", "address": "203.0.113.7", "reason": "..." } ],
//     "allow": [] }                // non-empty: only these names may join
//
// Names compare without case ("Kees" == "kees"). A ban matches on its name
// or its address, whichever it has. The console edits it and save()
// writes it atomically; an owner may also edit the file while the server
// is stopped.
class ServerAccess {
public:
    // One ban, by name, address or both, with the reason the player is shown.
    struct Ban {
        std::string name;    // "" = address only
        std::string address; // "" = name only
        std::string reason;
    };

    // "" when the player may join; otherwise why not, as shown to them.
    std::string admit(const std::string& name, const std::string& address) const;

    // True when the name is an admin.
    bool isAdmin(const std::string& name) const;
    // Adds (or updates) a ban; false when it names nothing.
    bool ban(const std::string& name, const std::string& address, const std::string& reason);
    // Removes every ban on this name or address; how many went.
    size_t unban(const std::string& nameOrAddress);
    void addAdmin(const std::string& name); // makes the name an admin (once)
    // Puts the name on the allow list; while the list has names, only they and admins get in.
    void allow(const std::string& name);

    // The bans.
    const std::vector<Ban>& bans() const { return m_bans; }
    // The admins.
    const std::vector<std::string>& admins() const { return m_admins; }
    // The names that may join.
    const std::vector<std::string>& allowList() const { return m_allow; }

    // The lists as JSON.
    std::string toJson() const;
    // Keeps what it could read; "where: what" lines in `errors` for the rest.
    [[nodiscard]] bool fromJson(const std::string& text, std::vector<std::string>& errors);
    // A missing file is an empty list (true). Errors are reported, never thrown.
    // False when any of the file could not be read: saving then would lose that part, so the server doesn't start on it.
    [[nodiscard]] bool load(const std::string& path, std::vector<std::string>& errors);
    // Writes the lists to `path` atomically (a .yml stays YAML); false and `error` when it can't.
    [[nodiscard]] bool save(const std::string& path, std::string* error = nullptr) const;

private:
    std::vector<std::string> m_admins, m_allow;
    std::vector<Ban> m_bans;
};

// Lower-cased ASCII, for comparing names.
std::string foldName(const std::string& name);

} // namespace khy::server
