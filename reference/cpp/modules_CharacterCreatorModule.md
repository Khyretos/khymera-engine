# khy/modules/CharacterCreatorModule.h

A character creator screen (docs/HUMANS.md "The creator screen"): a MakeHuman body in the middle, tabs of sliders on the right (body type, shape, torso, arms and legs, head, eyes, nose, mouth, ears, skin, hair: strands grown from the body's own scalp, simulated by the engine's hair physics against the body; clothes: tops, shorts, trousers, socks and shoes that fit any body, skirts as the engine's cloth), mirror, undo and redo, randomise, camera views, save, load and the share code other players need to see this character.

- `class CharacterCreatorModule : public Module`: While a slider moves only the vertices move (ModelModule's deformed vertices); bakeSkinned() gives the game the finished, animatable model.
- `void open()`: Opens the creator.
- `void close()`: Closes it.
- `bool isOpen() const`: True when it is open.
- `void onDone(DoneFn fn)`: Sets what is called when the player is done.
- `HumanLook look() const`: The look as other players will see it (rounded like the share code).
- `std::string shareCode() const`: The same look as a short code to paste or share.
- `void setLook(const HumanLook& look)`: Puts a look on the figure (shape, colours, hair and clothes are rebuilt).
- `const HumanPack* pack() const`: The body pack the sliders come from.
- `ModelData bakeSkinned() const`: The current body, dressed, as a skinned model (bones and weights), for a game to add to its ModelModule and animate.
- `std::string savePath() const`: Where the save goes (empty when the platform has no save folder).
- `void setView(const std::string& view)`: The view the camera keeps to: "body", "face", "profile" or "back".
