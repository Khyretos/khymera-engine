-- _bodies.lua: the bodies a player can pick (Kees 13 Dec 13:30: "body type male, female, and then the model, which would
-- be human, mannequin ... always start with the mannequin, because the mannequin represents the colour very well").
-- The lobby card's rows (src/Versus.cpp): Body (Male, Female) and Model (Mannequin first, Human). A Human is Quaternius'
-- Universal Base Characters (CC0) in plain clothes, made by tools/characters/ubc_dress.py: its shirt and trousers are the
-- materials M_Main and M_Joints, the mannequin's own names, so the team's main and second colour go on them as on the
-- mannequin (src/TeamColor.h); the skin and hair stay as they are. The bones are the mannequin's, so every clip plays.
-- (The final look, toy action figures that can come apart, comes later from its own art work.)
--   shared.cb.bodyPick(seat)   -> body "male"|"female", model "mannequin"|"human"   (the lobby's picks, seat 1 = player 1)
--   shared.cb.bodyKey(seat)    -> "male" | "female" | "human_male" | "human_female"
--   shared.cb.humanModel(body) -> the Human's model (models.load), or nil and why
-- Tests and pictures: KHY_OPTION_CB_BODY=human_female (or male, female, human_male) is player 1's pick without a lobby.
shared.cb = shared.cb or {}

local HUMAN = {
  male = tune.text("bodies.humanMale", "assets/characters/quaternius_ubc/CB_Human_Male.fbx", "Human body (male)",
    "The male Human body: Quaternius' Superhero_Male dressed by tools/characters/ubc_dress.py (mannequin bones, M_Main shirt, M_Joints trousers)", nil),
  female = tune.text("bodies.humanFemale", "assets/characters/quaternius_ubc/CB_Human_Female.fbx", "Human body (female)",
    "The female Human body: Quaternius' Superhero_Female dressed by tools/characters/ubc_dress.py", nil),
}

local forced = khy.option and khy.option("cb_body") or nil
if forced == "" then forced = nil end

shared.cb.bodyPick = function(seat)
  if forced and (seat or 1) == 1 then
    local human = forced:sub(1, 6) == "human_"
    return human and forced:sub(7) or forced, human and "human" or "mannequin"
  end
  local seats = cblobby and cblobby.seats and cblobby.seats()
  local s = seats and seats[seat or 1]
  return (s and s.body) or "male", (s and s.model) or "mannequin"
end

shared.cb.bodyKey = function(seat)
  local body, model = shared.cb.bodyPick(seat)
  return model == "human" and ("human_" .. body) or body
end

local loaded, why = {}, {}
shared.cb.humanModel = function(body)
  body = body == "female" and "female" or "male"
  if loaded[body] == nil then
    local ok, m = pcall(models.load, HUMAN[body])
    loaded[body] = ok and m or false
    if not loaded[body] then
      why[body] = HUMAN[body] .. " not found (made by tools/characters/ubc_dress.py)"
      print("_bodies.lua: no " .. body .. " Human: " .. why[body])
    end
  end
  return loaded[body] or nil, why[body]
end
