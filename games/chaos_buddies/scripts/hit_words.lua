-- hit_words.lua: comic cuss bubbles (Kees 2026-12-09 20:52: "When the enemy or you get hit, I would like the pop-up
-- balloons, like the kapow and the boom, but instead they would be cuss words, but with letters and numbers inside of
-- it ... colloquial cuss words and phrases, and then we mask it"). Whoever is hit (shared.cb.hitFeedback: a player,
-- the rival, an ally) or knocked down (CbKnockedOut) gets a comic burst over the head with a cuss word or phrase from
-- data/cuss.json, masked grawlix-style (some letters stay, the rest become symbols and numbers: "B0ll@#k$!").
-- A knock-down's bubble is bigger and red. One bubble per person at a time (BUBBLE_GAP).
-- Language: tune "hit_words.LANGUAGE" ("all" = any list, or one list's code: en-GB, nl, es-CO ...).
-- Tunables: Inspector > Game settings > Hit words.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end -- the main menu scene: no match yet (_setup_lobby.lua)

shared.cb = shared.cb or {}
local K = tune.table("hit_words", {
  SHOW_S = 1.3,      -- s a bubble shows (it rises and fades in its last third)
  RISE = 0.5,        -- m it rises over that time
  BUBBLE_GAP = 0.7,  -- s before the same person gets a new bubble
  MASK = 0.6,        -- share of the letters (after each word's first) that become symbols and numbers
  HEAD = 2.0,        -- m over the feet the bubble starts (hits give the point hit; it goes up to here)
  ON = true,         -- bubbles at all
}, "Hit words")

local data = cb and cb.data and cb.data("cuss") or nil
local words = data and data.words or {}
local codes = {}
for code in pairs(words) do codes[#codes + 1] = code end
table.sort(codes)
if tune.text then
  local choices = { "all" }
  for _, c in ipairs(codes) do choices[#choices + 1] = c end
  tune.text("hit_words.LANGUAGE", "all", "Language", "Which list the cuss words come from: all = any", choices)
end

local function pickPhrase()
  local lang = tune.get and tune.get("hit_words.LANGUAGE") or "all"
  local list = words[lang]
  if not list then
    if #codes == 0 then return nil end
    list = words[codes[math.random(#codes)]]
  end
  if not list or #list == 0 then return nil end
  return list[math.random(#list)]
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
  parts[#parts + 1] = string.format('<div class="b" id="b%d"><div class="w" id="w%d"></div></div>', i, i)
end
local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; pointer-events: none; font-family: Noto Sans; }
  div { display: block; }
  .b { display: none; position: absolute; left: 0px; top: 0px; width: 0px; height: 0px; }
  .w { position: absolute; left: -150dp; top: -34dp; width: 300dp; text-align: center; }
  .w span { display: inline-block; padding: 8dp 16dp; border-radius: 26dp; border-width: 4dp; border-color: #1c1424;
            background-color: #fff2a6; color: #e8423a; font-size: 26dp; font-weight: bold; }
  .w.big span { background-color: #e8423a; color: #ffe14a; font-size: 34dp; padding: 10dp 20dp; }
</style></head>
<body>]] .. table.concat(parts) .. [[</body></rml>]])

local bubbles = {} -- slot -> { who, at (Vec), born, big }
local lastFor = {}
local shownSlot = {}

local function pop(who, at, big)
  if not K.ON or not at then return end
  local now = khy.time()
  if lastFor[who] and now - lastFor[who] < K.BUBBLE_GAP and not big then return end
  local phrase = pickPhrase()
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
  bubbles[slot] = { who = who, at = at, born = now, big = big, text = text, rot = math.random(-12, 12), dirty = true }
end
shared.cb.hitWord = pop

local function feetOf(who)
  local p = shared.cb.people and shared.cb.people[who]
  if p and p.playing and p.playing() and p.pos then return p.pos() end
  return nil
end

-- every hit: hit_feedback.lua's shared.cb.hitFeedback (loads before this file: the name sorts first)
local before = shared.cb.hitFeedback
if before then
  shared.cb.hitFeedback = function(victim, at, from, who, strength, ...)
    local feet = feetOf(victim)
    pop(victim, feet and feet + Vec(0, K.HEAD, 0) or (at and at + Vec(0, 0.5, 0)), false)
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
    if b and b.dirty then
      b.dirty = false
      ui.rml(doc, "w" .. i, "<span>" .. b.text .. "</span>")
      ui.class(doc, "w" .. i, "big", b.big and true or false)
      ui.property(doc, "b" .. i, "transform", string.format("rotate(%ddeg)", b.rot))
    end
    local x, y
    local t = b and (now - b.born) / math.max(0.1, K.SHOW_S) or 2
    if b and t < 1 then
      x, y = camera.toScreen(b.at + Vec(0, K.RISE * t, 0))
    end
    local on = x ~= nil
    if not on and b and t >= 1 then bubbles[i] = nil end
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
