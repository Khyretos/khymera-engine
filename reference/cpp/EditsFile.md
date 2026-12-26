# khy/EditsFile.h

Saves one of the editor's edits files (zones, clips, cloth, hair, wires), unless the file there now has a fault. A file with a typo isn't used, only warned about in the log, so the panel starts empty; its next Save then wrote only the new edits and the rest was gone (code review R6). The fault is mended in the file first. `Edits` has load(file, error) and toJson().

- `[[nodiscard]] bool saveEditsFile(const Edits& edits, const File& file, std::string* error)`: Saves one of the editor's edits files (zones, clips, cloth, hair, wires), unless the file there now has a fault. A file with a typo isn't used, only warned about in the log, so the panel starts empty; its next Save then wrote only the new edits and the rest was gone (code review R6). The fault is mended in the file first. `Edits` has load(file, error) and toJson().
