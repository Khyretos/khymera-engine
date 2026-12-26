# khy/HumanLook.h

What a player made in a character creator (docs/HUMANS.md): the sliders by name and the colours. Saved as JSON (a .kkhuman file), and sent to other players as a short share code: only values travel, never meshes, and every machine bakes the same body from them.

- `struct HumanLook`: Pure CPU, unit-tested in tests/test_human.cpp.
- `struct Worn`: What it wears (khy/HumanClothes.h): a garment id and its colour (sRGB).
- `void applyLook(Human& human, const HumanLook& look)`: The look's sliders as a body. Values are set as they are (the ancestry three are only scaled to add up to 1), so a look decoded from a share code bakes the same body on every machine.
- `void takeShape(const Human& human, HumanLook& look)`: A human's sliders (only those away from their defaults) into `look`, leaving its colours and hair as they are.
- `std::string lookToJson(const HumanLook& look)`: JSON, for saving: {"format": "kk-human", "version": 1, "shape": {...}, ...}. Unknown keys are ignored, missing ones keep the defaults.
- `bool lookFromJson(const std::string& json, HumanLook& look, std::string* error = nullptr)`: false and why: not a kk-human look, or newer
- `HumanLook lookFromMhm(const std::string& mhm)`: A MakeHuman .mhm save (its "modifier <name> <value>" lines and the skin and eye colours where it has them), so a face made in MakeHuman comes across. Lines this doesn't know are skipped.
- `std::string shareCode(const HumanLook& look, const HumanPack& pack)`: The share code: "kh1." and URL-safe base64 of the colours, one bit per slider saying whether it is off its default, and those sliders' values (8 bits each, 0.4% steps of their range). About 90 characters for a few changed sliders, 250 for a random person with 130. Tied to the pack's slider list: another pack refuses it instead of building a different body.
- `[[nodiscard]] bool fromShareCode(const std::string& code, const HumanPack& pack, HumanLook& look, std::string* error = nullptr)`: And back; false and why when it is broken or made for another pack.
- `HumanLook quantised(const HumanLook& look, const HumanPack& pack)`: A look rounded the way the share code rounds it: what other players will see. Apply this to the player's own body too, so it matches theirs.
