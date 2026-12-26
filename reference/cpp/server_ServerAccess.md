# khy/server/ServerAccess.h

Who may join and who may run console commands (docs/SERVER_HOSTING.md "Security"), like 7 Days to Die's serveradmin.xml: saveDir/access.json.

- `class ServerAccess`: Names compare without case ("Kees" == "kees"). A ban matches on its name or its address, whichever it has. The console edits it and save() writes it atomically; an owner may also edit the file while the server is stopped.
- `struct Ban`: One ban, by name, address or both, with the reason the player is shown.
- `std::string admit(const std::string& name, const std::string& address) const`: "" when the player may join; otherwise why not, as shown to them.
- `bool isAdmin(const std::string& name) const`: True when the name is an admin.
- `bool ban(const std::string& name, const std::string& address, const std::string& reason)`: Adds (or updates) a ban; false when it names nothing.
- `size_t unban(const std::string& nameOrAddress)`: Removes every ban on this name or address; how many went.
- `void addAdmin(const std::string& name)`: makes the name an admin (once)
- `void allow(const std::string& name)`: Puts the name on the allow list; while the list has names, only they and admins get in.
- `const std::vector<Ban>& bans() const`: The bans.
- `const std::vector<std::string>& admins() const`: The admins.
- `const std::vector<std::string>& allowList() const`: The names that may join.
- `std::string toJson() const`: The lists as JSON.
- `[[nodiscard]] bool fromJson(const std::string& text, std::vector<std::string>& errors)`: Keeps what it could read; "where: what" lines in `errors` for the rest.
- `[[nodiscard]] bool load(const std::string& path, std::vector<std::string>& errors)`: A missing file is an empty list (true). Errors are reported, never thrown. False when any of the file could not be read: saving then would lose that part, so the server doesn't start on it.
- `[[nodiscard]] bool save(const std::string& path, std::string* error = nullptr) const`: Writes the lists to `path` atomically (a .yml stays YAML); false and `error` when it can't.
- `std::string foldName(const std::string& name)`: Lower-cased ASCII, for comparing names.
