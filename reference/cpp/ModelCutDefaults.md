# khy/ModelCutDefaults.h

The engine's own model cuts under a game's (G670): assets/kits/model_cuts.json holds cuts for the packs the engine knows (Synty vehicles' windows painted into the body's atlas, cut into "Window" so vehicle.spawn draws them see-through), and every game gets them. Both are in the model_cuts.json format (khy/ModelFaceCut.h).

- `inline nlohmann::json withDefaultCuts(nlohmann::json game, const nlohmann::json& defaults)`: `game` with `defaults` added under it: each of the defaults' cuts goes into its model's list unless the game already has a cut of that name for that model (the game's wins). Keys starting "_doc" are notes and are left out of the defaults. Anything that is not the format is left for ModelFaceCuts::fromJson to report.
