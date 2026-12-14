-- shape_cook.lua (test): G816 SHAPE-2 (Kontact proof, Kees 2026-12-14 16:06): each model's collision cooked from its own mesh by
-- models.cook (khy/ShapeCook.h): islands, stairs/rails/ladders kept apart, each part a box or a convex wrap within 2 cm of the
-- real faces. tests/run.sh shape_cook 40. Needs POLYGON_Construction (KHY_SYNTY_DIR). TEST lines, one per model:
--   TEST cook <name>: <pieces> pieces -> <parts> parts (<boxes> boxes, <wraps> wraps, <attachments> attachments), out <mm> mm,
--   in <mm> mm, <ms> ms
-- then one "TEST cook part" line per part (kind, attachment, mesh name, pieces, out/in mm, size). out = how far a part sticks
-- out past the real faces (a hand would stop that far short of the visible mesh); in = how far the faces stick out of it.
local f = 0
local names = { "SM_Bld_Crane_01", "SK_Veh_Crane_01", "SK_Veh_Truck_01", "SK_Veh_Truck_01_DumpTray_01", "SK_Veh_Truck_01_DumpTray_02" }
hook.Add("Think", "zz_shape_cook", function()
  f = f + 1
  if f ~= 10 then return end
  if not models.cook then print("TEST cook: no models.cook in this build") return end
  for _, n in ipairs(names) do
    local m = models.load((shared.assets and shared.assets.path(n)) or ("POLYGON_Construction/" .. n))
    if not m then
      print(("TEST cook %s: no model (set KHY_SYNTY_DIR)"):format(n))
    else
      local r = models.cook(m)
      print(("TEST cook %s: %d pieces -> %d parts (%d boxes, %d wraps, %d attachments), out %.1f mm, in %.1f mm, %.0f ms"):format(
        n, r.pieces, #r.parts, r.boxes, r.wraps, r.attachments, r.out_mm, r.in_mm, r.ms))
      for i, p in ipairs(r.parts) do
        local size = p.size and ("%.2f x %.2f x %.2f"):format(p.size.x, p.size.y, p.size.z) or ("%d corners"):format(#(p.points or {}))
        print(("TEST cook part %s %d: %s%s '%s' %d pieces, out %.1f mm, in %.1f mm, %s"):format(n, i, p.kind,
          p.attachment and " ATTACHMENT" or "", p.name, p.pieces, p.out_mm, p.in_mm, size))
      end
    end
  end
  print("TEST cook done")
end)
