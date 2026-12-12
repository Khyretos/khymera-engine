-- zz_perf.lua: where the frame goes, for the 8-base cost (G610: Windows HD 4600, 8-base Ring with the rival 4.7 fps
-- against 9.5 on the default map). KHY_OPTION_PERF=1: from 15 s on, every 15 s, one block of lines "zzperf: ..."
--   frame   avg / worst / gpu ms over 120 frames (profile.frame)
--   cpu     the slowest engine modules and the scripts' own zones (profile.modules, avg ms)
--   gpu     the slowest GPU passes (profile.gpu, avg ms)
--   draws   models.stats (draw calls, instances) and how much there is: bodies, characters, breakables, decals
--   cb      the game's own counts that grow with the bases: bases, standing parts, props, crates, allies
-- Run it 4 vs 8 bases on the same build (KHY_OPTION_LEVEL=ring KHY_OPTION_BASES=4 / 8, rival on), 60 s each; with
-- KHY_LUA_SLOW_MS=40 (dev builds) the engine also names the scripts of each slow frame.
-- Proof only: nothing in the game changes.
if shared.cb and shared.cb.inMenu and shared.cb.inMenu() then return end
if not (khy.option and khy.option("perf") == "1") then return end
if not profile then print("zz_perf.lua: no profile table (old engine)"); return end

local say = function(fmt, ...) print("zzperf: " .. string.format(fmt, ...)) end
local t0, nextAt = nil, 15

local function flat(t, depth)
  if type(t) ~= "table" then return tostring(t) end
  local keys = {}
  for k in pairs(t) do keys[#keys + 1] = k end
  table.sort(keys, function(a, b) return tostring(a) < tostring(b) end)
  local out = {}
  for _, k in ipairs(keys) do
    local v = t[k]
    if type(v) == "number" then out[#out + 1] = string.format("%s %.4g", tostring(k), v)
    elseif type(v) ~= "table" or (depth or 0) < 1 then out[#out + 1] = tostring(k) .. " " .. flat(v, (depth or 0) + 1) end
  end
  return "{" .. table.concat(out, ", ") .. "}"
end

local function count(t)
  if type(t) ~= "table" then return -1 end
  local n = 0
  for _ in pairs(t) do n = n + 1 end
  return n
end

local function block(t)
  local avg, worst, _, gpu = profile.frame()
  local nb = count(shared.cb and shared.cb.bases)
  say("t=%.0f s, %d bases: frame avg %.2f ms, worst %.2f ms, gpu %s ms", t, nb, avg or -1, worst or -1,
    gpu and string.format("%.2f", gpu) or "?")
  for i, m in ipairs(profile.modules(14) or {}) do
    say("  cpu %2d %-34s avg %.3f max %.3f", i, tostring(m.name), m.avg or -1, m.max or -1)
  end
  for i, g in ipairs(profile.gpu(14) or {}) do
    say("  gpu %2d %-34s avg %.3f max %.3f", i, tostring(g.name), g.avg or -1, g.max or -1)
  end
  local ms = models.stats and models.stats()
  say("  draws %s", flat(ms))
  say("  bodies %s, characters %s, breakables %s, decals %s, lights (crates) %s",
    tostring(physics.count and physics.count()), tostring(character and character.count and character.count()),
    tostring(breakable and breakable.count and breakable.count()), tostring(decal and decal.count and decal.count()),
    tostring(light and light.count and light.count()))
  local cb = shared.cb or {}
  say("  cb: crates %s, allies %s, vehicles %s", tostring(count(cb.crates)), tostring(cb.allyCount and cb.allyCount() or "?"),
    tostring(count(cb.vehicles)))
end

hook.Add("Think", "cb.zz.perf", function()
  local s = shared.cb
  if not s or s.inSetup then return end
  local now = khy.time()
  t0 = t0 or now
  local t = now - t0
  if t >= nextAt then
    nextAt = nextAt + 15
    local ok, why = pcall(block, t)
    if not ok then say("block failed: %s", tostring(why)) end
  end
end)
print("zz_perf.lua: frame report every 15 s (KHY_OPTION_PERF=1)")
