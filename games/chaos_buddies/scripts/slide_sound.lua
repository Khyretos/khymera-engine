-- slide_sound.lua: a scrape along the ground when a player slides (Kees 2026-12-10: "we need a sliding sound. Right now,
-- you can only hear ... the walking"). The sound library's "cb.slide" (tools/sounds/sound_rules.json: a slide, skid or
-- scrape recording), held while the slide lasts and faded out when it ends; without one, a soft dirt impact at the start.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not audio then return end

local K = tune.table("slideSound", {
  ON = 0,        -- off (Kees 12 Dec: the screechy sound when sliding on foot goes; 1 brings the scrape back)
  VOLUME = 0.8, -- how loud the scrape is
  FADE_S = 0.25, -- s it fades out when the slide ends
}, "Slide sound")

local voices = {} -- pid -> voice
local warned = false
hook.Add("Think", "cb.slide.sound", function()
  local people = shared.cb and shared.cb.people
  if not people then return end
  if K.ON == 0 then
    for pid, v in pairs(voices) do
      if v and audio.stop then pcall(audio.stop, v, K.FADE_S) end
      voices[pid] = nil
    end
    return
  end
  for _, pid in ipairs({ "p1", "p2" }) do
    local person = people[pid]
    local sliding = person and person.playing and person.playing() and person.slide and person.slide() == "slide"
    local v = voices[pid]
    if sliding and not v then
      local pos = person.pos()
      local id, why = audio.event("cb.slide", { pos = pos, volume = K.VOLUME, loop = true, intensity = 0.7 })
      if id then
        voices[pid] = id
      else
        voices[pid] = false -- played the fallback: nothing to stop
        if not warned then warned = true; print("slide_sound: " .. tostring(why) .. ": a dirt scuff instead") end
        if audio.impact then audio.impact(pos, "Dirt", 0.7) end
      end
    elseif sliding and v then
      if audio.move then pcall(audio.move, v, person.pos()) end
    elseif not sliding and v ~= nil then
      if v and audio.stop then pcall(audio.stop, v, K.FADE_S) end
      voices[pid] = nil
    end
  end
end)
