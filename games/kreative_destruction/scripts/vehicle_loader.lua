-- vehicle_loader.lua: the aanhanger carries the mini loader (G443, Kees 8 Dec 11:42: "the aanhanger as a vehicle loader with
-- ramps: it carries the mini loader or mini digger to the job, since those drive slowly, 2-3x the time without it").
--
-- Slide the trailer's ramp out (E at its back, trailer.lua), drive the mini loader up it onto the deck and get out: it is
-- strapped down there (vehicle.strap: a fixed joint to the trailer) and rides along as the pickup tows the trailer. At the
-- job, slide the ramp out, get in the loader (the straps come off) and back it down the ramp.
-- What you can edit: B.vehicleLoader (below; 00_balance.lua can override it): which fleet vehicles go on the trailer and how
-- much room round the deck still counts as on it.
-- shared.vehicleLoader = { onDeck(kind) -> bool, strapped(kind) -> trailer id }; hook "VehicleLoader" ("on" | "off", kind).
-- KHY_OPTION_VEHICLE_LOADER=0: the before (nothing is strapped: a loader on the deck slides off as the trailer moves).
-- Proof: tests/vehicle_loader.lua.
if khy.option("vehicle_loader") == "0" then return end
if not (vehicle and vehicle.strap and shared.trailer and shared.fleet) then return end

local B = shared.balance
B.vehicleLoader = B.vehicleLoader or {
  kinds = { ["Mini loader"] = true }, -- the fleet vehicles (B.certificates.vehicles) the trailer carries
  slack = 0.3,                        -- m past the deck's sides and ends the loader's middle may stand and still be on it
  above = 0,                          -- m over the trailer's middle (its own space) the loader's middle must be: up, not under
}
local VL = B.vehicleLoader
local strapped = {} -- kind -> trailer id

-- The trailer you have now: B.yard.trailer with its size laid over it (as trailer.lua picks it)
local function deck()
  local base = (B.yard or {}).trailer or {}
  local t = {}
  for k, v in pairs(base) do t[k] = v end
  local kind = shared.trailer.kind and shared.trailer.kind()
  for k, v in pairs((base.sizes or {})[kind or ""] or {}) do t[k] = v end
  return t
end
local function toLocal(st, p)
  local d = p - st.pos
  if st.right then return Vec(d:dot(st.right), d:dot(st.up), d:dot(st.forward)) end
  local r = math.rad(st.yaw or 0)
  return Vec(d.x * math.cos(r) - d.z * math.sin(r), d.y, d.x * math.sin(r) + d.z * math.cos(r))
end
-- Is this fleet vehicle's middle over the trailer's deck, up on it? Also where it is in the trailer's space (the log).
-- (Was: up more than half bedFloor, 0.43 m. BUILD on 2059f887c: the loader parked on the deck's middle stood 0.3 m up
-- in the trailer's space, so it was never strapped (strapped nil) and slid about as the pickup set off. On the ramp it
-- is behind the deck's rear end, which the z test already leaves out.)
local function onDeck(kind)
  local v = shared.fleet.list()[kind]
  local tid = shared.trailer.id()
  local vs, ts = v and vehicle.state(v.id), tid and vehicle.state(tid)
  if not (vs and vs.pos and ts and ts.pos) then return false end
  local T, s = deck(), VL.slack or 0.3
  local l = toLocal(ts, vs.pos)
  local rear, bed = T.rear or -6.4, T.bed or 4.4
  return math.abs(l.x) < (T.halfWidth or 1.05) + s and l.z > rear - s and l.z < rear + bed + s and l.y > (VL.above or 0), l
end

hook.Add("FleetRide", "vehicle_loader", function(kind, on)
  if not VL.kinds[kind] then return end
  local v = shared.fleet.list()[kind]
  if not v then return end
  if on then
    if strapped[kind] then
      vehicle.strap(v.id, nil)
      strapped[kind] = nil
      print(("vehicle_loader.lua: the %s's straps are off: back it down the ramp"):format(kind))
      hook.Run("VehicleLoader", "off", kind)
    end
    return
  end
  local tid = shared.trailer.id()
  local on, l = onDeck(kind)
  if tid and not on and l then
    print(("vehicle_loader.lua: the %s is not on the deck: x %.2f y %.2f z %.2f in the aanhanger's space"):format(kind, l.x, l.y, l.z))
  end
  if tid and on then
    local ok, why = vehicle.strap(v.id, tid)
    if ok then
      strapped[kind] = tid
      print(("vehicle_loader.lua: the %s is strapped down on the aanhanger"):format(kind))
      hook.Run("VehicleLoader", "on", kind)
    else
      print(("vehicle_loader.lua: the %s could not be strapped down: %s"):format(kind, tostring(why)))
    end
  end
end)

shared.vehicleLoader = { onDeck = onDeck, strapped = function(kind) return strapped[kind] end }
