# khy/SettingRefs.h

G876: tunables by name, so a game sets them from a data file or Lua instead of its own C++ (no rebuild). A ref points at one value in a live object (a number, an on/off or a whole number); a group of them (Locomotion::settingRefs, a module's own) is read from and written to one JSON object, {"key": value, ...}.

- `struct SettingRef`: G876: tunables by name, so a game sets them from a data file or Lua instead of its own C++ (no rebuild). A ref points at one value in a live object (a number, an on/off or a whole number); a group of them (Locomotion::settingRefs, a module's own) is read from and written to one JSON object, {"key": value, ...}.
- `const SettingRef* findSettingRef(const std::vector<SettingRef>& refs, const std::string& key)`: The ref named `key` in `refs`, or null.
- `std::string settingRefsToJson(const std::vector<SettingRef>& refs)`: Every ref's value as one JSON object, in the refs' order.
- `bool settingRefsFromJson(const std::string& json, const std::vector<SettingRef>& refs, std::string* skipped = nullptr)`: Sets every ref the JSON object names; a key with no ref or a value of the wrong kind is skipped and named in `skipped` (comma-separated). False: not a JSON object (nothing set).
- `std::string mergeJsonObjects(const std::string& into, const std::string& more)`: One JSON object with `more`'s keys put over `into`'s (either may be "" for none). Not objects: `into` unchanged.
