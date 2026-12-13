-- zz_team_check.lua: KHY_OPTION_PROOF=team, the G693 gate (Kees 13 Dec CBTEAM1): the console's cb_team puts player 1
-- on the blue team and the match starts again; then player 1's crates, buddy and score are blue's, the rival plays red;
-- cb_team off puts it back on red. Each check prints "TEAMCHECK <what> ok|FAIL ..."; a FAIL is a script error, so the
-- run fails. Off otherwise. Run 60 s (two match restarts, a buddy's parachute):
--   KHY_OPTION_PROOF=team KHY_OPTION_RIVAL=0
-- (its stage is kept in shared.cb.teamProof: cb.restart loads this file again)
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if (khy.option and khy.option("proof")) ~= "team" then return end

local P = shared.cb.teamProof or { stage = "start" }
shared.cb.teamProof = P
local t0, step, waitUntil = nil, 0, nil
local function say(fmt, ...) print(string.format(fmt, ...)) end
local function check(what, ok, fmt, ...)
  local detail = string.format(fmt or "", ...)
  say("TEAMCHECK %s %s%s", what, ok and "ok" or "FAIL", detail ~= "" and (": " .. detail) or "")
  if not ok then P.stage = "failed"; error("zz_team_check: " .. what .. " " .. detail) end
end
local function run(line)
  local con = console
  if not (con and con.run) then error("zz_team_check: no engine console in this build") end
  local out = con.run(line)
  say("TEAMCHECK typed '%s': %s", line, tostring(out))
end
local function flatTo(a, b) return Vec(a.x - b.x, 0, a.z - b.z):length() end

hook.Add("Think", "cb.proof.team", function()
  local cb = shared.cb
  local me = cb and cb.people and cb.people.p1
  if not (me and me.playing() and cb.bases) or cb.inSetup or P.stage == "done" or P.stage == "failed" then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  if t < 2 then return end
  if P.stage == "start" then
    check("start on red", me.team == "red", "player 1 on %s", tostring(me.team))
    if not cb.bases.blue then error("zz_team_check: no blue base on this map") end
    P.stage = "blue"
    run("cb_team blue") -- (the match starts again: this file loads again with stage "blue")
  elseif P.stage == "blue" then
    if step == 0 then
      local b = cb.bases.blue
      check("player 1 on blue", me.team == "blue", "player 1 on %s", tostring(me.team))
      check("spawn at the blue base", flatTo(me.pos(), b.spawn) < 6, "%.1f m from the blue spawn", flatTo(me.pos(), b.spawn))
      check("rival plays red", cb.rivalTeam() == "red", "rival team %s", tostring(cb.rivalTeam()))
      P.red0 = #cb.padCrates("red")
      P.blue0 = #cb.padCrates("blue")
      run("cb_money 4")
      step, waitUntil = 1, now + 1
    elseif step == 1 and now >= waitUntil then
      local blue, red = #cb.padCrates("blue"), #cb.padCrates("red")
      -- (red's CPU buddies may stack a crate meanwhile: not the 4 asked)
      check("crates on the blue pad", blue >= P.blue0 + 4 and red < P.red0 + 4, "blue pad %d -> %d, red pad %d -> %d",
            P.blue0, blue, P.red0, red)
      P.buddies0 = #cb.buddiesOf("blue")
      say("TEAMCHECK summon a buddy for player 1's team: %s", tostring(cb.summon(me.team, "ally")))
      step, waitUntil = 2, now + 20
    elseif step == 2 then
      local list = cb.buddiesOf("blue")
      if #list > P.buddies0 then
        check("buddy on blue", true, "%d blue buddies (were %d), the new one %s", #list, P.buddies0, tostring(list[#list].id))
        -- score: player 1 blasts the red house (another team's now): the demolished share goes to player 1
        local red = cb.bases.red
        local at = red.house or red.centre
        hook.Run("CbBlast", at, 2.2, 4e6, 8, "p1")
        local bonds = 0
        for _, part in ipairs(red.parts or {}) do
          if part.kind ~= "footing" then bonds = bonds + breakable.blast(red.centre + part.pos, 2.2, 4e6, 8) end
        end
        say("TEAMCHECK blew the red house (%d bonds), credited to p1", bonds)
        step, waitUntil = 3, now + 4
      elseif now >= waitUntil then
        check("buddy on blue", false, "no new blue buddy in 20 s")
      end
    elseif step == 3 and now >= waitUntil then
      local s = cb.scores and cb.scores().p1
      local d = s and s.destroyed or 0
      check("score for blue's player", d > 0, "p1 destroyed %.1f%% of the red base", d)
      P.stage = "back"
      run("cb_team off")
    end
  elseif P.stage == "back" then
    check("back on red", me.team == "red" and cb.testTeam == nil and cb.rivalTeam() == "blue", "player 1 on %s, rival %s",
          tostring(me.team), tostring(cb.rivalTeam()))
    P.stage = "done"
    say("TEAMCHECK done: cb_team moved player 1, its crates, buddy and score to blue, and back")
  end
end)
