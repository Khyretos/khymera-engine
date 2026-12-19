-- 02_action_panel.lua: what the thing in your hands can do, on a small panel at the left (Kees 16 Dec 00:22: "the
-- actions of what you have equipped in a small context panel on the left, not the interact prompt": the wheelbarrow's
-- Tip / Let go, a carried piece's Throw / Place / Drop). Each button is drawn for the device you play on (<prompt>).
-- shared.actionPanel.set(key, title, rows) -> nothing: rows = { { action, label }, ... }; nil rows takes `key`'s panel
-- down. The last one set shows. shared.actionPanel.on() -> false with KHY_OPTION_ACTION_PANEL=0 (before: the callout on
-- the barrow and the line under the crosshair).
local ON = not (khy and khy.option and khy.option("action_panel") == "0")

local doc = ui.open([[
<rml><head><style>
  body { width: 100%; height: 100%; font-family: Noto Sans; pointer-events: none; }
  div { display: block; }
  #panel { display: none; position: absolute; left: 2%; top: 40%; width: 230dp; padding: 8dp 12dp 10dp 12dp;
           background-color: #14141acc; border-radius: 6dp; color: #f4f2ee; font-size: 15dp; }
  #panel .t { font-size: 13dp; color: #ffd84a; font-weight: bold; margin-bottom: 4dp; }
  #panel .r { margin: 3dp 0; }
</style></head><body><div id="panel"></div></body></rml>]])
ui.show(doc, not shared.hudShown or shared.hudShown())
hook.Add("HudShown", "action_panel", function(on) ui.show(doc, on) end)

local panels, order = {}, {}
local drawn = nil
local function draw()
  local top = order[#order]
  local p = top and panels[top]
  local rml = ""
  if p then
    local out = { ('<div class="t">%s</div>'):format(p.title or "") }
    for _, r in ipairs(p.rows) do out[#out + 1] = ('<div class="r"><prompt action="%s" label="%s"/></div>'):format(r[1], r[2]) end
    rml = table.concat(out)
  end
  if rml == drawn then return end
  drawn = rml
  ui.rml(doc, "panel", rml)
  ui.property(doc, "panel", "display", p and "block" or "none")
end

local function set(key, title, rows)
  for i = #order, 1, -1 do if order[i] == key then table.remove(order, i) end end
  if rows then
    panels[key] = { title = title, rows = rows }
    order[#order + 1] = key
  else
    panels[key] = nil
  end
end
-- (drawn from this script's own Think: a doc may only be changed by the script that opened it, and set() runs as the
-- caller, carry.lua or wheelbarrow.lua; BUILD 8041047ae: "not a document this script opened")
hook.Add("Think", "action_panel", draw)

shared.actionPanel = { set = set, on = function() return ON end }
