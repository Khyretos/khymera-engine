-- editing.lua: drive the live editor from a script, the same edits the
-- inspector makes, with undo. The script places a figure and a lamp; E
-- moves the figure and turns the lamp blue, Z undoes the last edit, Y
-- redoes it, P saves. Saved edits win over the script's own numbers the
-- next time the game starts (editor_placed.json next to the scripts).
-- Developer builds only. (docs/EDITOR.md, docs/cookbook/systems.md)

local man = models.load("assets/animations/UAL1_Standard.fbx")
local figure = models.spawn(man, { pos = Vec(0, 0, -5), yaw = 180 })
local lamp = light.point { pos = Vec(2, 3, -5), color = Vec(1, 0.8, 0.5), intensity = 4, range = 6 }

input.define("editing.edit", "Edit", "E")
input.define("editing.undo", "Undo", "Z")
input.define("editing.redo", "Redo", "Y")
input.define("editing.save", "Save", "P")
local step = 0
hook.Add("Think", "editing.keys", function()
  if input.pressed("editing.edit") then
    step = step + 1
    local key = editor.place(figure, { pos = Vec(-2 + step, 0, -5), yaw = 180 - 30 * step })
    local lampKey = editor.light(lamp, { color = Vec(0.3, 0.5, 1), intensity = 6 })
    print(string.format("Edited %s and %s; unsaved edits: %s", key, lampKey, tostring(editor.dirty())))
  end
  if input.pressed("editing.undo") then print("Undo: " .. tostring(editor.undo())) end
  if input.pressed("editing.redo") then print("Redo: " .. tostring(editor.redo())) end
  if input.pressed("editing.save") then
    local ok, what = editor.save()
    print(string.format("Saved: %s (%s); unsaved edits: %s", tostring(ok), what, tostring(editor.dirty())))
  end
end)
