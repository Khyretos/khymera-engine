# khy/UnityModelFind.h

Task 175b: a model from a Unity Asset Store pack by name, for models.load("unity:<pack>/<name>").

- `struct UnityModelRef`: Where a model of a Unity pack is: its file and pack.
- `bool findUnityModel(const std::filesystem::path& storeRoot, const std::string& packAndName, UnityModelRef& out, std::string* why = nullptr)`: `packAndName` = "<pack>/<model name>" (the text after "unity:"). Fills `out` and returns true when found; else false and `why` says what was missing (no pack folder of that name, no such model).
- `float unityImportScaleOf(const std::filesystem::path& model)`: The import scale `<model>.meta` asks for (Unity's globalScale), 1 without one or for a silly value.
- `std::string unityKey(const std::string& s)`: Folder and file names compared the way findUnityModel does: lower case letters and digits only.
