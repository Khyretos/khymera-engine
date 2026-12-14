-- hit_words.lua: comic cuss bubbles (Kees 2026-12-09 20:52: "When the enemy or you get hit, I would like the pop-up
-- balloons, like the kapow and the boom, but instead they would be cuss words, but with letters and numbers inside of
-- it ... colloquial cuss words and phrases, and then we mask it"). Whoever is hit (shared.cb.hitFeedback: a player,
-- the rival, an ally) or knocked down (CbKnockedOut) gets a comic burst over the head with a cuss word or phrase from
-- data/cuss.json, masked grawlix-style (some letters stay, the rest become symbols and numbers: "B0ll@#k$!").
-- A knock-down's bubble is bigger and red. One bubble per person at a time (BUBBLE_GAP).
-- Kees 10 Dec 17:01: in the game's language; the one hit swears ("ah sh*t", "you a**hole"), the one who hit taunts
-- ("haha gotcha b*tch", data/cuss.json "taunts"); each as a speech bubble coming from that character's head (a tail
-- to the head, following them), not a burst in the middle of the screen.
-- Language: tune "hit_words.LANGUAGE" ("game" = the game's language, loc.language(); "all" = any list; or one list's
-- code: en-GB, nl, es-CO ...).
-- G571 (Kees 10 Dec 22:21, 22:36: "the insults ... are too big and they should appear above ... the head"; "only now
-- and then"; other lines when you hurt yourself): smaller, centred over the head with the tail pointing down to it, a
-- hit gets one CHANCE of the time (a knock-down always), and your own blast or fall says a "self" line (data/cuss.json).
-- Tunables: Inspector > Game settings > Hit words.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local K = tune.table("hit_words", {
  SHOW_S = 1.3,      -- s a bubble shows (it rises and fades in its last third)
  RISE = 0.5,        -- m it rises over that time
  BUBBLE_GAP = 0.7,  -- s before the same person gets a new bubble
  MASK = 0.6,        -- share of the letters (after each word's first) that become symbols and numbers
  HEAD = 1.65,       -- m over the feet the bubble's tail points at (the face of a 1.8 m body)
  ON = true,         -- bubbles at all
  TAUNT = 0.6,       -- chance the one who hit says something back
  TAUNT_AFTER = 0.35, -- s after the hit the taunt comes (the swear first)
  ABOVE = 0.35,      -- m over HEAD the tail's point goes (over the head: G571)
  CHANCE = 0.35,     -- share of the hits that get a bubble (a knock-down always does)
  MIN_Y = 0.22,      -- the highest the bubble goes (0 top .. 1 bottom of the screen): under the top HUD (base badges)
}, "Hit words")

local data = cb and cb.data and cb.data("cuss") or nil
local words = data and data.words or {}
local taunts = data and data.taunts or {}
local selfLines = data and data.self or {}
local codes = {}
for code in pairs(words) do codes[#codes + 1] = code end
table.sort(codes)
if tune.text then
  local choices = { "game", "all" }
  for _, c in ipairs(codes) do choices[#choices + 1] = c end
  tune.text("hit_words.LANGUAGE", "game", "Language", "Which list the cuss words come from: game = the game's language, all = any", choices)
end

-- the lists for a language code: its own ("nl", "en-GB"), else every list of that language ("en" -> en-GB, en-US, en-AU)
local function listsFor(from, code)
  if from[code] then return { from[code] } end
  local base = tostring(code):match("^(%a+)")
  local out = {}
  for _, c in ipairs(codes) do
    if from[c] and base and (c == base or c:sub(1, #base + 1) == base .. "-") then out[#out + 1] = from[c] end
  end
  return out
end
local function pickFrom(from)
  local lang = tune.get and tune.get("hit_words.LANGUAGE") or "game"
  if lang == "game" then lang = (loc and loc.language and loc.language()) or "en" end
  local lists = lang ~= "all" and listsFor(from, lang) or {}
  if #lists == 0 and lang ~= "all" then lists = listsFor(from, "en") end -- (a language with no words yet: English)
  if #lists == 0 then for _, c in ipairs(codes) do if from[c] then lists[#lists + 1] = from[c] end end end
  if #lists == 0 then return nil end
  local list = lists[math.random(#lists)]
  if #list == 0 then return nil end
  return list[math.random(#list)]
end
local function pickPhrase() return pickFrom(words) end
-- a "self" line in the game's language; a language with none says one of its own words
local function pickSelf()
  local lang = tune.get and tune.get("hit_words.LANGUAGE") or "game"
  if lang == "game" then lang = (loc and loc.language and loc.language()) or "en" end
  if lang ~= "all" and #listsFor(selfLines, lang) == 0 then return pickPhrase() end
  return pickFrom(selfLines) or pickPhrase()
end

-- the grawlix: letters past each word's first become symbols or look-alike numbers, MASK of them
local LOOK = { a = "4", e = "3", i = "1", o = "0", s = "5", t = "7", b = "8", g = "9", z = "2", l = "1" }
local GRAWLIX = { "@", "#", "$", "%", "&", "*", "!", "?" }
local function mask(text)
  local out, first = {}, true
  for ch in text:gmatch("[%z\1-\127\194-\244][\128-\191]*") do
    local letter = #ch > 1 or ch:match("%a") ~= nil
    if not letter then
      out[#out + 1] = ch
      first = true
    elseif first then
      out[#out + 1] = ch
      first = false
    elseif math.random() < K.MASK then
      local look = #ch == 1 and LOOK[ch:lower()]
      out[#out + 1] = (look and math.random() < 0.5) and look or GRAWLIX[math.random(#GRAWLIX)]
    else
      out[#out + 1] = ch
    end
  end
  return table.concat(out)
end
shared.cb.maskCuss = mask

local POOL = 8
local parts = {}
for i = 1, POOL do
  parts[#parts + 1] = string.format('<div class="b" id="b%d"><div class="t" id="t%d"></div><div class="w" id="w%d"></div></div>', i, i, i)
end
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
  div { display: block; }
  /* a speech bubble: .b sits on the speaker's face (the tail's point), the words beside it to the right, level with it
     (PC check 12 Dec: above the head it sat too high, over the top HUD, and the tail missed the head) */
  .b { display: none; position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; }
  /* G571: centred over the head (the .b point), smaller */
  .w { position: absolute; left: -130dp; bottom: 9dp; width: 260dp; text-align: center; }
  .w span { display: inline-block; padding: 4dp 10dp; border-radius: 14dp; border-width: 2dp; border-color: #1c1424;
            background-color: #ffffff; color: #1c1424; font-size: 15dp; font-weight: bold; }
  .w.big span { background-color: #e8423a; color: #ffe14a; font-size: 19dp; padding: 5dp 12dp; }
  .w.taunt span { background-color: #fff2a6; }
  /* the tail: a turned square under the bubble's middle, its bottom corner on the head */
  .t { position: absolute; left: -5dp; top: -14dp; width: 10dp; height: 10dp; background-color: #ffffff; border-width: 2dp;
       border-color: #1c1424; transform: rotate(45deg); }
  .t.big { background-color: #e8423a; }
  .t.taunt { background-color: #fff2a6; }
</style></head>
<body>]] .. table.concat(parts) .. [[</body></rml>]])

local bubbles = {} -- slot -> { who, at (Vec), born, big }
local proofRun = khy.option and khy.option("proof") ~= nil
local lastFor = {}
local shownSlot = {}

local function pop(who, at, big, taunt, delay, own)
  if not K.ON or not at then return end
  local now = khy.time()
  if lastFor[who] and now - lastFor[who] < K.BUBBLE_GAP and not big then return end
  local phrase = taunt and pickFrom(taunts) or own and pickSelf() or pickPhrase()
  if not phrase then return end
  lastFor[who] = now
  -- the free slot, or the oldest one
  local slot, oldest = nil, math.huge
  for i = 1, POOL do
    local b = bubbles[i]
    if not b then slot = i break end
    if b.who == who then slot = i break end
    if b.born < oldest then slot, oldest = i, b.born end
  end
  -- the document is drawn in this script's own Think: pop is called from other scripts (ally, rival, slap through
  -- shared.cb.hitFeedback), and ui.* only takes documents the calling script opened ("5 is not a document this script opened")
  local text = mask(phrase):gsub("&", "&amp;"):gsub("<", "&lt;")
  bubbles[slot] = { who = who, at = at, born = now + (delay or 0), big = big, taunt = taunt, text = text,
                    rot = math.random(-4, 4), dirty = true }
  -- (G571, BUILD e9955afe5: the log had neither hits nor bubbles) proof runs say each bubble
  if proofRun then print(string.format("hit_words: %s says \"%s\" (%s)", tostring(who), phrase, big and "knock-down" or taunt and "taunt" or own and "self" or "hit")) end
end
shared.cb.hitWord = pop

-- where someone's feet are now: a player, the rival or a buddy (the bubble follows its speaker)
local alliesAt, alliesWhen = {}, -1
local function feetOf(who)
  local p = shared.cb.people and shared.cb.people[who]
  if p then
    if p.playing and p.playing() and p.pos then return p.pos() end
    return nil
  end
  if who == "rival" then
    local r = shared.cb.rival and shared.cb.rival()
    return r and r.pos
  end
  local now = khy.time()
  if alliesWhen ~= now then
    alliesWhen = now
    alliesAt = {}
    for _, a in ipairs(shared.cb.allies and shared.cb.allies() or {}) do alliesAt[a.id] = a.pos end
  end
  return alliesAt[who]
end

-- every hit: hit_feedback.lua's shared.cb.hitFeedback (loads before this file: the name sorts first)
local before = shared.cb.hitFeedback
if before then
  shared.cb.hitFeedback = function(victim, at, from, who, strength, ...)
    -- only now and then (G571); your own doing says a "self" line
    local roll = math.random()
    if proofRun then print(string.format("hit_words: hit on %s by %s: %s (chance %.2f)", tostring(victim), tostring(who), roll < K.CHANCE and "bubble" or "no bubble", K.CHANCE)) end
    if roll >= K.CHANCE then return before(victim, at, from, who, strength, ...) end
    local feet = feetOf(victim)
    pop(victim, feet and feet + Vec(0, K.HEAD, 0) or (at and at + Vec(0, 0.5, 0)), false, false, nil, who == victim)
    -- the one who hit taunts back (a moment later, not every time)
    if who and who ~= victim and math.random() < K.TAUNT then
      local hf = feetOf(who)
      if hf then pop(who, hf + Vec(0, K.HEAD, 0), false, true, K.TAUNT_AFTER) end
    end
    return before(victim, at, from, who, strength, ...)
  end
end
hook.Add("CbKnockedOut", "cb.hit_words", function(who)
  local feet = feetOf(who)
  local b = bubbles
  local at = feet and feet + Vec(0, K.HEAD, 0)
  if not at then
    for i = 1, POOL do if b[i] and b[i].who == who then at = b[i].at end end
  end
  pop(who, at, true)
end)

hook.Add("Think", "cb.hit_words", function()
  local now = khy.time()
  for i = 1, POOL do
    local b = bubbles[i]
    if b and b.dirty and now >= b.born then
      b.dirty = false
      ui.rml(doc, "w" .. i, "<span>" .. b.text .. "</span>")
      for _, id in ipairs({ "w" .. i, "t" .. i }) do
        ui.class(doc, id, "big", b.big and true or false)
        ui.class(doc, id, "taunt", b.taunt and true or false)
      end
      ui.property(doc, "w" .. i, "transform", string.format("rotate(%ddeg)", b.rot))
    end
    local x, y
    local t = b and (now - b.born) / math.max(0.1, K.SHOW_S) or 2
    if b and t >= 0 and t < 1 then
      -- on the speaker's head where they are now (they move), else where it was said
      local feet = feetOf(b.who)
      if feet then b.at = feet + Vec(0, K.HEAD, 0) end
      x, y = camera.toScreen(b.at + Vec(0, K.ABOVE + K.RISE * 0.3 * t, 0))
    end
    if y then y = math.max(K.MIN_Y, y) end
    local on = x ~= nil
    if not on and b and t >= 1 then bubbles[i] = nil end
    if b and b.dirty then on = false end -- (a taunt waiting for its moment)
    if on ~= (shownSlot[i] or false) then
      shownSlot[i] = on
      ui.property(doc, "b" .. i, "display", on and "block" or "none")
    end
    if on then
      ui.property(doc, "b" .. i, "left", string.format("%.2f%%", x * 100))
      ui.property(doc, "b" .. i, "top", string.format("%.2f%%", y * 100))
      local pop0 = math.min(1, t / 0.08) -- pops in, fades in the last third
      ui.property(doc, "b" .. i, "opacity", string.format("%.2f", math.min(pop0, (1 - t) * 3)))
    end
  end
end)

print(string.format("hit_words: cuss bubbles on hits and knock-downs (%d lists)", #codes))
