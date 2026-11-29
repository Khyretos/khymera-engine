# Command Kit: src/

The C++ of Command Kit. It uses only the engine's API (`khy/...`); no SDL, RmlUi, ImGui or Vulkan header is included here
(`python3 tools/ci/check_layer.py` checks that). Quoted includes resolve across `src/` and `animation/`.

- `CommandHud.cpp`: the HUD page (ui/command_hud.rml): status lines, buttons, wheel, reticle, drag box, toast
- `CommandHud.h`: CommandHud: what a command game puts on the HUD
- `CommandInput.cpp`: mouse, pad and touch turned into pointer, click, context order, drag-box and wheel pick (onInput)
- `CommandInput.h`: CommandInput and its per-frame Frame; the rebindable cmd.* actions
- `Scenery.cpp`: the field: ground, crates, walls and pack art when it is installed
- `Scenery.h`: Scenery: what the field is made of
