# khy/HotPe.h

Fixes a copy of a Windows hot module before it is loaded (khy/HotModule.h, task 74c, docs/HOT_RELOAD.md). Plain byte work on the PE file, so it builds and is tested on every platform.

- `struct HotPeFix`: / What fixHotModuleCopy found and changed.
- `bool fixHotModuleCopy(std::vector<uint8_t>& image, std::string_view hostName, std::string_view pdbName, HotPeFix* fix = nullptr, std::string* error = nullptr)`: / Changes the stand-in import to `hostName` (when not empty) and the CodeView .pdb name to `pdbName` (when not / empty) in a PE image held in memory. Returns false, with the reason in `error`, when the bytes are not a PE / file or a new name is longer than the room for it; nothing is changed then.
