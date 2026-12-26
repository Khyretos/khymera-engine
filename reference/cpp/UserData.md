# khy/UserData.h

The folder where this user's data for `name` lives (saves, settings): created if it is not there, with a trailing slash. The same place on every run; the engine's own files use the same parent. Empty if it can't be made.

- `std::string userDataFolder(const std::string& name)`: The folder where this user's data for `name` lives (saves, settings): created if it is not there, with a trailing slash. The same place on every run; the engine's own files use the same parent. Empty if it can't be made.
