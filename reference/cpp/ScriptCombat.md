# khy/ScriptCombat.h

ScriptCombat: melee combat for Lua scripts, combat.* (khy/Combat.h, khy/Moveset.h, task 175).

- `struct WeaponGrip`: Task 175b: how a hand holds a weapon model (combat.wield without an offset or a turn). The handle, `gripAt` of the way up the item's long side (khy::modelHeldShape: a model lying in its file is turned up), lies in the palm (khy::Equipment, the palms measured on the body's skin), `handleRadius` m thick, the blade out past the thumb: a sword as a hand holds one, not hung from the wrist bone by its origin (the partner's sword went through the floor at rest).
- `WeaponGrip weaponGrip(const ModelData& body, int handBone, bool left, const ModelData& item, float gripAt = 0.12f, float handleRadius = 0.02f)`: Where a weapon sits in the hand of a body.
- `WeaponGrip weaponGripAt(const ModelData& body, int handBone, bool left, const ModelData& item, const glm::mat4& gripFrame, float handleRadius = 0.02f)`: The same from a grip someone placed (a grab point from the editor's Interactions, task 158-6 / 202b): `gripFrame` in item space, its origin on the handle's axis where the palm's middle goes, +Y toward the blade (the working end), +Z the way the palm faces through the handle.
- `bool liftHeldOffFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& facing)`: Turns `held` (the item, world) about its handle so that neither its tip nor its pommel is under `floorY`, keeping the blade's heading; true when it had to. Nothing when the hand itself is there.
- `bool layHeldOnFloor(glm::mat4& held, const WeaponGrip& grip, float floorY, const glm::vec3& away, float amount)`: Task 196: a fighter that is down holds its weapon loosely on the floor: the blade turned about the handle to lie flat (its tip `floorY` high), pointing `away` (from the body, so it lies beside it, never across it or stood on its point). `amount` 0..1 eases it in. True when it turned.
- `bool keepHeldOutOfBody(glm::mat4& held, const WeaponGrip& grip, float bladeRadius, const std::vector<Capsule>& body)`: Turns `held` about its handle until its blade (handle to tip, `bladeRadius` thick) is out of every one of `body`'s capsules (the wielder's own torso, head, legs, other arm: Kees saw the knife arm go through the attacker when it settled); true when it had to. A few small turns, each just far enough for the deepest capsule.
- `bool restHeld(glm::mat4& held, const WeaponGrip& grip, const glm::vec3& facing, bool left, float weight)`: Task 202b: turns `held` about its handle `weight` (0..1) of the way to the rest guard: the blade forward, kHeldRestDown below level and kHeldRestOut to the holding hand's side, clear of the body at its side (the partner's resting blade lay across its own body). True when it turned.
- `glm::vec3 strikeWideAxis(const ModelData& item, const WeaponGrip& grip, float from, float to, float* flatness = nullptr)`: Task 196: the wide way of an item's cross-section between `from` and `to` of its length past the handle (item space, square to grip.along): the way a blade's edges or a hammer head's faces point. `flatness`: how much wider than thick that part is (1 = round, a stick: no edge to lead with).
- `class ScriptCombat`: Melee combat for Lua scripts (combat.*).
- `void bind(ScriptVM& vm, std::function<ModelModule*()> models)`: `models` gives the model module (weapons follow hand bones), or null.
- `void setGrabLookup(GrabLookup lookup)`: Sets how to find where a fighter can be grabbed.
- `void setFolders(std::vector<std::filesystem::path> folders)`: Folders weapons are read from, first match wins (the game's combat/, then assets/combat).
- `void release(const std::string& source)`: `source` was unloaded: its fighters go.
- `CombatWorld& world()`: The combat world.
- `size_t fighters() const`: How many fighters there are.
- `const Weapon* weapon(const std::string& name, std::string* error = nullptr)`: A weapon by name (loaded once), null with the reason in `error`.
- `std::shared_ptr<const WeaponFormData> weaponForm(const std::string& name, std::string* error = nullptr)`: The style file `name`.form.json|yml in the weapon folders (khy/WeaponForm.h), or null with the reason.
- `struct StyleFighter`: For the editor's Weapon Styles view (EditorWeaponStyleUi.cpp): the fighters that fight from a style file, a loaded style to change in place (every fighter in it shows the change with its next frame), the file it was read from, and one fighter held still in one key of its style (null: it moves again).
- `std::vector<StyleFighter> styleFighters() const`: Who fights from a style file now.
- `WeaponFormData* editStyle(const std::string& name)`: The loaded style `name` to change in place, or null when no fighter has asked for it yet.
- `std::filesystem::path styleFile(const std::string& name) const`: The file style `name` is read from ("" when there is none).
- `bool saveStyle(const std::string& name, std::filesystem::path* written = nullptr, std::string* error = nullptr)`: Writes style `name` as it is now over its file (saveWeaponFormFile). False with the reason.
- `bool reloadStyle(const std::string& name, std::string* error = nullptr)`: Reads style `name` from its file again, dropping what was changed here. False with the reason.
- `void holdStyleKey(CombatantId id, const WeaponFormKey* key)`: Holds fighter `id`'s weapon in this key of its style (a copy), or lets it move again (null).
- `const WeaponFormResult* styleResult(CombatantId id) const`: What a fighter's last frame of its style came to (the hands' places and misses, the clipping), or null.
- `std::vector<std::string> styleNames() const`: Every style file in the weapon folders by name ("longsword_plough"), sorted (Kees 2026-12-04: "the dropdown should occupy all the styles").
- `std::string styleWeapon(const std::string& style)`: The weapon style `style` belongs to: the weapon whose file names it as its form, else the weapon its name starts with ("longsword_ox": longsword); "" when none.
- `bool setFighterStyle(CombatantId id, const std::string& name, float seconds = 0.3f, std::string* error = nullptr)`: Fighter `id` changes to style `name` of its weapon, as combat.formStyle does (the blade goes to the new guard over `seconds`). False with the reason.
- `bool previewStyleAttack(CombatantId id, SwingFrom from, float speed = 1.0f)`: Shows fighter `id`'s attack from `from` once, the style alone (no hit is made), `speed` times as fast as a light attack (0.25: slow motion). Let go of a held key first (holdStyleKey(id, null)). False when its style has no such attack.
- `bool styleCutting(CombatantId id) const`: True while fighter `id`'s style is in a cut (a preview or a real attack).
