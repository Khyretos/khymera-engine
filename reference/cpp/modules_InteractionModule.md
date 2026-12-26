# khy/modules/InteractionModule.h

The one interaction system every 3D game and demo shares (task 208, docs/INTERACTION.md). Walk up to something you can use: it gets a white outline, and low in the middle of the screen the prompt says the button and what it does ("E Pick up the lantern", "E Light the brazier"). A thing with several actions (a chair: Sit, Pick up) shows them as a short list; the mouse wheel or the d-pad up / down moves the choice and the button does the chosen one. A press is an event: the thing's owner is called back with the action's id. No prompt is ever on screen for something you can't reach.

- `class InteractionModule : public Module`: The one interaction system every 3D game shares: things to use, grab or sit on.
- `struct Settings`: How interaction looks and feels: colours, ranges and times.
- `struct Event`: Something that happened: which thing, its owner, name and action.
- `Interactables& things()`: The things that can be interacted with.
- `const Interactables& things() const`: The things (read only).
- `Settings& settings()`: The settings, to change.
- `void setPlayerSource(PlayerSource source)`: Sets where the player is.
- `void addBlocker(std::function<bool()> blocks)`: While any of these says true (a bag open, riding, a cutscene), no focus, no prompt, no press. The pause menu always counts.
- `bool listOpen() const`: The list of choices shows now (more than one action): games leave the wheel and the d-pad up / down to it (no camera zoom while it does).
- `const Interactable* focused() const`: The thing in focus now, or null (what a game's own HUD may read).
- `const std::vector<Event>& events() const`: The presses this frame, in order (besides each thing's onAction).
- `const std::string& promptPlain() const`: The prompt as plain text ("E  Pick up the lantern"), "" when none: checks and logs read it.
