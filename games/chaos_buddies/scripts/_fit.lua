-- _fit.lua: pack models brought down to the size they should have (loads early: "_" sorts before the
-- letters). Kees 2026-11-26 17:01: "the giant vertical thing is the computer screen that ... has its
-- horizontal scaling wrong ... some of these assets are imported giantly" (the huge grey slabs over the
-- bases in the PC films).
--
--   shared.cb.fitScale(model, most, what) -> scale (1, or a Vec per axis), lo (the model's bounds' low corner)
--
-- Each side no bigger than `most` (Vec, m), per axis: one axis imported far too big comes back without
-- flattening the others. A model that fits keeps scale 1. It says what it found and did, once per name.
shared.cb = shared.cb or {}

local told = {}
shared.cb.fitScale = function(m, most, what)
  if not m or not models or not models.bounds then return 1 end
  local lo, hi = models.bounds(m)
  if not lo then return 1 end
  local size = hi - lo
  local sc = Vec(math.min(1, most.x / math.max(size.x, 1e-3)), math.min(1, most.y / math.max(size.y, 1e-3)),
    math.min(1, most.z / math.max(size.z, 1e-3)))
  local fits = sc.x >= 0.999 and sc.y >= 0.999 and sc.z >= 0.999
  if not told[what] then
    told[what] = true
    print(string.format("fit: %s %.2f x %.2f x %.2f m%s", what, size.x, size.y, size.z,
      fits and ", fits" or string.format(", too big: scaled %.3f %.3f %.3f to fit %.1f x %.1f x %.1f m", sc.x, sc.y, sc.z, most.x, most.y, most.z)))
  end
  return fits and 1 or sc, lo
end
