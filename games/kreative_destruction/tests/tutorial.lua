-- tutorial.lua (test): the foreman's first-day steps (foreman.lua, Kees 2026-11-29 "Tutorial: first day on the job").
-- Each step's event is sent as the game sends it (the hooks the nails, the skip, the shop, the wheelbarrow, the tools and
-- the job run), one every 20 frames, and the step is printed after each: 1 .. 9, then 10 "Job done", 11 "look at this"
-- (the skill tree opens), then the card goes. A wheelbarrow load counts only the pieces that were in it when it tipped:
-- 2 paid from a load of 3 do not tick the first barrow step, the third does; 5 from one load tick the second.
-- G343 (n89): three pieces of the wrecked house first (2 leave it on step 1). Kees 2026-12-06: the next three are a plank paid, the claw hammer bought ($10; a look at the shop alone ticks
-- nothing), a nail recycled in the skip (a pulled nail alone ticks nothing).
-- Run with KHY_OPTION_INTRO=off (the first morning, intro.lua, holds the work order back till it ends).
local f = 0
local function step() return shared.foreman.step() end
local function log(what) print(("TEST f%d %s: step %d"):format(f, what, step())) end
local function pay(body, mat) hook.Run("Paid", { body = body }, 1, mat or "wood", 5) end
local events = {
  function() -- G343: the rubble first, 3 pieces of the wrecked house (real bodies of it: a plank of the shed is not one)
    local h = shared.meteorHouse
    local n = 0
    for k = 1, #(h and h.layout or {}) do
      if n >= 3 then break end
      local b = (breakable.release(h.id, k, Vec(0, 0, 0)) or {})[1]
      if b then pay(b, h.layout[k].material); n = n + 1; if n == 2 then log("2 pieces of the house paid") end end
    end
    log("3 pieces of the house paid")
  end,
  function() pay(nil, "wood"); log("a plank paid") end,
  function() hook.Run("ShopOpened"); log("the shop opened (no claw bought yet)") end,
  function() shared.state.tools.claw = true; hook.Run("ToolBought", "claw"); log("claw hammer bought") end,
  function() hook.Run("NailPulled", nil, true); log("a nail out (not paid yet)") end,
  function() hook.Run("NailsRecycled", 1, 0.05); log("the nail recycled in the skip") end,
  function() shared.state.tools.sledge = true; hook.Run("ToolBought", "sledge"); log("sledgehammer bought") end,
  function()
    hook.Run("CartTipped", { [101] = true, [102] = true, [103] = true }, 3)
    pay(101); pay(102); pay(999); log("2 of a load of 3 paid, and one not from it")
  end,
  function() pay(103); log("the third of the load paid") end,
  function()
    hook.Run("CartTipped", { [201] = true, [202] = true, [203] = true, [204] = true, [205] = true }, 5)
    for b = 201, 205 do pay(b, "stone") end
    log("5 from one load paid")
  end,
  function()
    local h = shared.meteorHouse
    local at = h and h.pos or Vec(0, 0, 0)
    hook.Run("ToolHit", { id = "claw" }, { pos = at }, 3, "drywall"); log("a claw hit on the house")
    hook.Run("ToolHit", { id = "sledge" }, { pos = at + Vec(2, 1, 0) }, 3, "drywall"); log("a sledge hit on the house")
  end,
  function() hook.Run("JobDone", { pay = 0, xp = 0 }); log("job done") end,
}
hook.Add("Think", "zz_tutorial", function()
  f = f + 1
  if f == 10 then
    shared.state.tutorial = 1
    shared.state.tools.sledge = nil
    shared.state.tools.claw = nil
    for k in pairs(shared.foreman.did) do shared.foreman.did[k] = nil end
    log("start")
  end
  local k = (f - 10) / 20
  if k >= 1 and k == math.floor(k) and events[k] then events[k]() end
  if f == 10 + 20 * #events + 8 * 60 + 30 then log("8 s after job done") end
  if f == 10 + 20 * #events + 16 * 60 + 30 then log("16 s after job done") end
end)
