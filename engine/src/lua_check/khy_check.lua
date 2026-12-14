-- The engine's Lua script checker (docs/LUA_CHECK.md, khy/LuaCheck.h).
--
-- Runs in its own Lua state (never a game's), with luacheck's modules
-- (third_party/luacheck, MIT) preloaded. luacheck finds the usual slips
-- (typo'd globals, unused locals, unreachable code); this file adds what
-- only the engine knows: its API from the documented index (unknown
-- functions, argument counts, hook names, deprecated functions), the
-- sandbox (no load, require, io, os), and lockups (loops that never end,
-- functions that always call themselves), which the ScriptVM's instruction
-- budget would otherwise stop at run time.
--
-- LuaCheck.cpp calls setup(api) once and then check(src, opts) and
-- tokens(src). Positions given back are 1-based lines and byte columns.

local check_state = require "luacheck.check_state"
local core_utils = require "luacheck.core_utils"
local filter = require "luacheck.filter"
local lexer = require "luacheck.lexer"
local parser = require "luacheck.parser"
local stages = require "luacheck.stages"
local utils = require "luacheck.utils"

local M = {}

-- ------------------------------------------------------------------ codes

-- Every code the checker gives, with its severity and tooltip line.
-- docs/LUA_CHECK.md lists the same (tests/test_lua_check.cpp keeps them
-- in step). L codes are luacheck's own numbers with an L in front.
local CODES = {
   K000 = {"error", "The checker itself failed; the script may still be fine."},
   K001 = {"error", "Lua can't read this: fix the syntax and the rest gets checked."},
   K002 = {"error", "The file could not be read."},
   K101 = {"warning", "No such engine function: it is nil, so calling it is an error."},
   K102 = {"warning", "Too few arguments: this function needs more."},
   K103 = {"warning", "More arguments than this function takes; the extras are ignored."},
   K104 = {"warning", "Not an engine hook: check the spelling (hooks are CamelCase)."},
   K105 = {"error", "Not in the script sandbox: scripts can't load code or reach files."},
   K106 = {"warning", "Deprecated: still works, but use the newer function."},
   K107 = {"info", "Experimental: may change in a later engine version."},
   K108 = {"error", "Engine tables are read-only; keep your data in a local or in shared."},
   K109 = {"warning", "Engine functions take a dot, not a colon: physics.box, not physics:box."},
   K110 = {"error", "This loop never ends: the engine stops the script after its budget."},
   K111 = {"warning", "Nothing in this loop changes its condition, so it never ends."},
   K112 = {"error", "A for loop with step 0 is an error in Lua."},
   K113 = {"error", "This function always calls itself: it can never finish."},
   K114 = {"error", "rawget(_G, ...) of an engine table is nil in a script: use the name itself."},
   K115 = {"error", "An and/or gives one value: the second name is always nil."},
   L011 = {"error", "Syntax error."},
   L111 = {"warning", "Sets a global inside a function; did you mean a local?"},
   L112 = {"warning", "Changes a field of a global that isn't defined."},
   L113 = {"warning", "Reads a global that is never set: a typo, or a missing local?"},
   L121 = {"error", "Sets a read-only global."},
   L122 = {"error", "Sets a field of a read-only global."},
   L131 = {"hint", "A global that is set but never used."},
   L142 = {"error", "Sets a field of a read-only table."},
   L143 = {"warning", "Reads a field that does not exist."},
   L211 = {"hint", "A local that is never used."},
   L212 = {"hint", "An argument that is never used (name it _ to say so)."},
   L213 = {"hint", "A loop variable that is never used (name it _ to say so)."},
   L221 = {"warning", "A local that is read but never set: always nil."},
   L231 = {"hint", "A local that is set but never read."},
   L232 = {"hint", "An argument that is set but never read."},
   L233 = {"hint", "A loop variable that is set but never read."},
   L241 = {"hint", "A local that is changed but never read."},
   L311 = {"hint", "A value that is overwritten before anything reads it."},
   L312 = {"hint", "An argument overwritten before anything reads it."},
   L313 = {"hint", "A loop variable overwritten before anything reads it."},
   L314 = {"warning", "The same field twice in one table: the first value is lost."},
   L321 = {"warning", "Reads a local before anything sets it: it is nil here."},
   L331 = {"warning", "Changes a local before anything sets it: it is nil here."},
   L341 = {"warning", "Changes a field of a local that is nil here."},
   L411 = {"info", "Declares a local again in the same scope."},
   L412 = {"info", "Declares an argument again."},
   L413 = {"info", "Declares a loop variable again."},
   L421 = {"info", "A local hides another local of the same name."},
   L422 = {"info", "An argument hides a local of the same name."},
   L423 = {"info", "A loop variable hides a local of the same name."},
   L431 = {"info", "A local hides an outer local (an upvalue) of the same name."},
   L432 = {"info", "An argument hides an outer local of the same name."},
   L433 = {"info", "A loop variable hides an outer local of the same name."},
   L511 = {"warning", "Code that can never run."},
   L512 = {"warning", "A loop that runs at most once."},
   L521 = {"hint", "A label nothing jumps to."},
   L531 = {"warning", "More names than values: the last names get nil."},
   L532 = {"warning", "More values than names: the extra values are dropped."},
   L541 = {"hint", "An empty do ... end block."},
   L542 = {"hint", "An empty if branch."},
   L551 = {"hint", "An empty statement (a stray ;)."},
   L561 = {"info", "This function has many branches; consider splitting it."},
   L571 = {"warning", "Counts down without a negative step, so it never runs."},
   L581 = {"hint", "not (a == b) reads better as a ~= b."},
   L582 = {"warning", "not binds tighter than ==: not a == b is (not a) == b."},
   L611 = {"hint", "A line with only spaces."},
   L612 = {"hint", "Spaces at the end of the line."},
   L613 = {"hint", "Spaces at the end of a string."},
   L614 = {"hint", "Spaces at the end of a comment."},
   L621 = {"hint", "Mixed tabs and spaces in the indent."},
   L631 = {"hint", "A line longer than the limit."},
}
M.codes = CODES

-- ------------------------------------------------------------------ the API

-- What the sandbox has (khy/ScriptVM.h): base minus dofile/loadfile/load/
-- require, string minus dump, table, math, utf8, coroutine.
local BASE = {"assert", "collectgarbage", "error", "getmetatable", "ipairs", "next", "pairs", "pcall",
   "print", "rawequal", "rawget", "rawlen", "rawset", "select", "setmetatable", "tonumber", "tostring",
   "type", "xpcall", "warn", "_G", "_VERSION"}
local LIBS = {
   string = {"byte", "char", "find", "format", "gmatch", "gsub", "len", "lower", "match", "pack",
      "packsize", "rep", "reverse", "sub", "unpack", "upper"},
   table = {"concat", "insert", "move", "pack", "remove", "sort", "unpack"},
   math = {"abs", "acos", "asin", "atan", "ceil", "cos", "deg", "exp", "floor", "fmod", "huge", "log",
      "max", "maxinteger", "min", "mininteger", "modf", "pi", "rad", "random", "randomseed", "sin", "sqrt",
      "tan", "tointeger", "type", "ult"},
   utf8 = {"char", "charpattern", "codepoint", "codes", "len", "offset"},
   coroutine = {"close", "create", "isyieldable", "resume", "running", "status", "wrap", "yield"},
}
-- Things scripts reach for that the sandbox leaves out on purpose, and what to do instead.
local NOT_IN_SANDBOX = {
   load = "load is not in the sandbox: scripts can't compile code at run time",
   loadfile = "loadfile is not in the sandbox: scripts can't read files",
   dofile = "dofile is not in the sandbox: every script in scripts/ is loaded for you",
   require = "require is not in the sandbox: every script in scripts/ is loaded for you; share through `shared`",
   io = "io is not in the sandbox: save data with saves.* or store.*",
   os = "os is not in the sandbox: use khy.time for time and math.random for chance",
   debug = "debug is not in the sandbox",
   package = "package is not in the sandbox",
   loadstring = "loadstring is Lua 5.1 and not in the sandbox",
   setfenv = "setfenv is Lua 5.1; scripts already have their own globals",
   getfenv = "getfenv is Lua 5.1; scripts already have their own globals",
   unpack = "unpack is Lua 5.1: use table.unpack",
   module = "module is Lua 5.1: keep functions in locals or in shared",
}

local API = {tables = {}, hooks = {}, ids = {}}
local SANDBOX_GLOBALS = {}
local STD

-- api = {tables = {[name] = {id, functions = {[fname] = {id, min, max, deprecated,
-- stability, draft, tip, signature}}}}, hooks = {[name] = {id, tip}}}. A function
-- named "" is the table itself called (Vec(...)).
function M.setup(api)
   API = api
   API.ids = {}
   local read_globals = {}
   for _, name in ipairs(BASE) do
      read_globals[name] = {}
      SANDBOX_GLOBALS[name] = true
   end
   read_globals._G = {other_fields = true}
   for lib, names in pairs(LIBS) do
      local fields = {}
      for _, n in ipairs(names) do fields[n] = {} end
      read_globals[lib] = {fields = fields}
      SANDBOX_GLOBALS[lib] = true
   end
   for tname, t in pairs(api.tables) do
      API.ids[t.id] = t
      local fields, any = {}, false
      for fname, f in pairs(t.functions) do
         API.ids[f.id] = f
         if fname ~= "" then fields[fname] = {}; any = true end
      end
      read_globals[tname] = any and {fields = fields} or {}
   end
   for _, h in pairs(api.hooks) do API.ids[h.id] = h end
   STD = {read_globals = read_globals, globals = {shared = {other_fields = true, read_only = false}}}
end

-- Does the sandbox or the index have this global? (LuaChecker::extraGlobals)
function M.known(name)
   return API.tables[name] ~= nil or SANDBOX_GLOBALS[name] == true or name == "shared" or name == "hook"
      or name == "timer" or NOT_IN_SANDBOX[name] ~= nil
end

-- ------------------------------------------------------------------ helpers

local function edit_distance(a, b)
   if a == b then return 0 end
   local la, lb = #a, #b
   if math.abs(la - lb) > 3 then return 99 end
   local prev = {}
   for j = 0, lb do prev[j] = j end
   for i = 1, la do
      local cur = {[0] = i}
      local ca = a:byte(i)
      for j = 1, lb do
         local cost = (ca == b:byte(j)) and 0 or 1
         cur[j] = math.min(prev[j] + 1, cur[j - 1] + 1, prev[j - 1] + cost)
      end
      prev = cur
   end
   return prev[lb]
end

-- The closest of `names` to `name` (case first, then up to two edits), or nil.
local function closest(name, names)
   local lower = name:lower()
   local best, best_d
   for n in pairs(names) do
      if n ~= "" then
         local d = (n:lower() == lower) and 0 or edit_distance(lower, n:lower())
         local limit = (#name <= 3 or (#name == 4 and n:sub(1, 1):lower() ~= lower:sub(1, 1))) and 1 or 2
         if d <= limit and (not best_d or d < best_d or (d == best_d and n < best)) then
            best, best_d = n, d
         end
      end
   end
   return best
end

local function plural(n, word)
   return n .. " " .. word .. (n == 1 and "" or "s")
end

-- ------------------------------------------------------------------ positions

-- luacheck counts columns in characters (it decodes UTF-8); editors want bytes.
local function make_columns(source_bytes)
   if not source_bytes:find("[\128-\255]") then
      return function(_, col) return col end
   end
   local lines = {}
   for l in (source_bytes .. "\n"):gmatch("([^\n]*)\n") do lines[#lines + 1] = l end
   return function(line, col)
      local text = lines[line]
      if not text then return col end
      local ok, b = pcall(utf8.offset, text, col)
      if ok and b then return b end
      return col
   end
end

-- ------------------------------------------------------------------ AST walking

local function is_id(node, name)
   return node and node.tag == "Id" and node[1] == name and not node.var
end

-- table.fn as written (an engine table read as a global): tname, fname, keynode.
local function api_index(node)
   if node and node.tag == "Index" and node[1].tag == "Id" and not node[1].var and node[2].tag == "String" then
      local t = API.tables[node[1][1]]
      if t then return node[1][1], node[2][1], node[2] end
   end
end

local function walk(node, fn, parent)
   if type(node) ~= "table" then return end
   if node.tag and fn(node, parent) == false then return end
   for i = 1, #node do
      local c = node[i]
      if type(c) == "table" then walk(c, fn, node.tag and node or parent) end
   end
end

-- The statements of `block` and everything under them, not going into
-- functions defined there (their code runs at another time).
local function walk_here(node, fn)
   walk(node, function(n, parent)
      if n.tag == "Function" and n ~= node then return false end
      return fn(n, parent)
   end)
end

local EXIT_CALLS = {error = true, assert = true}

-- Can the code in `body` leave the loop around it? A break that belongs
-- to an inner loop doesn't count; return, goto, error() and a yield do.
-- `unknown_calls` is set when it calls a function the checker can't see
-- into (a script's own helper might yield or raise an error).
local function loop_exits(body)
   local exits, unknown_calls = false, false
   local function visit(n, depth)
      if type(n) ~= "table" or exits then return end
      local tag = n.tag
      if tag == "Function" then return end
      if tag == "Break" and depth == 0 then exits = true return end
      if tag == "Return" or tag == "Goto" then exits = true return end
      if tag == "Call" or tag == "Invoke" then
         local f = n[1]
         if tag == "Call" and f.tag == "Id" and not f.var and EXIT_CALLS[f[1]] then
            exits = true return
         elseif tag == "Call" and f.tag == "Index" and is_id(f[1], "coroutine") and f[2].tag == "String" and f[2][1] == "yield" then
            exits = true return
         elseif tag == "Call" and api_index(f) then
            -- engine functions don't yield or loop back into the script's loop
         elseif tag == "Call" and f.tag == "Index" and f[1].tag == "Id" and not f[1].var and LIBS[f[1][1]] then
            -- nor do the standard libraries (except coroutine.yield, above)
         elseif tag == "Call" and f.tag == "Id" and not f.var and SANDBOX_GLOBALS[f[1]] then
            -- print, pairs, ...: plain
         else
            unknown_calls = true
         end
      end
      local inner = (tag == "While" or tag == "Repeat" or tag == "Fornum" or tag == "Forin") and depth + 1 or depth
      for i = 1, #n do visit(n[i], inner) end
   end
   for i = 1, #body do visit(body[i], 0) end
   return exits, unknown_calls
end

local function const_truth(node)
   if not node then return nil end
   local tag = node.tag
   if tag == "True" or tag == "Number" or tag == "String" or tag == "Table" or tag == "Function" then return true end
   if tag == "False" or tag == "Nil" then return false end
   if tag == "Paren" then return const_truth(node[1]) end
   if tag == "Op" and node[1] == "not" then
      local v = const_truth(node[2])
      if v == nil then return nil end
      return not v
   end
   return nil
end

-- The local variables a condition reads, or nil when it reads anything
-- else (a global, a field, a call: those can change behind its back).
local function cond_locals(node)
   local vars, ok = {}, true
   local any = false
   walk(node, function(n)
      if not ok then return false end
      local tag = n.tag
      if tag == "Id" then
         if n.var then vars[n.var] = true; any = true else ok = false end
      elseif tag == "Index" or tag == "Call" or tag == "Invoke" or tag == "Function" or tag == "Dots"
            or (tag == "Op" and n[1] == "len") then
         -- a field, a call, #t: things that can change without an assignment to the name
         ok = false
         return false
      end
   end)
   if ok and any then return vars end
   return nil
end

-- Does `body` set any of `vars` (by assignment, or by declaring a local of
-- its own that the condition then reads)?
local function sets_any(body, vars)
   local hit = false
   walk(body, function(n)
      if hit then return false end
      if n.tag == "Set" then
         for _, lhs in ipairs(n[1]) do
            if lhs.tag == "Id" and lhs.var and vars[lhs.var] then hit = true end
         end
      end
   end)
   return hit
end

-- ------------------------------------------------------------------ the engine's checks

local function engine_checks(chstate, report, assigned_elsewhere)
   local function at(code, node, extra)
      local w = extra or {}
      w.code = code
      w.line = node.line
      w.column = chstate:offset_to_column(node.line, node.offset)
      w.end_column = chstate:offset_to_column(node.line, node.end_offset)
      report[#report + 1] = w
      return w
   end

   -- the function each node is in, for K113 and K111
   local function check_calls(n)
      local tag = n.tag
      if tag == "Call" then
         local f = n[1]
         -- K114: a script's environment inherits the engine tables (its metatable's
         -- __index), so rawget(_G, "console") skips them and gives nil: every
         -- kd_/cb_ console command once went unregistered without a word (G660, G689).
         if is_id(f, "rawget") and (is_id(n[2], "_G") or is_id(n[2], "_ENV")) and n[3] and n[3].tag == "String"
            and API.tables[n[3][1]] then
            local tname = n[3][1]
            at("K114", n, {msg = ("rawget(%s, \"%s\") is always nil in a script: the engine tables come from the "
               .. "script's environment, not from _G itself; write %s"):format(n[2][1], tname, tname)})
         end
         local tname, fname, key = api_index(f)
         local entry
         if tname then
            entry = API.tables[tname].functions[fname]
         elseif f.tag == "Id" and not f.var and API.tables[f[1]] and API.tables[f[1]].functions[""] then
            entry = API.tables[f[1]].functions[""]
            key = f
         end
         if entry then
            local nargs = #n - 1
            local open = nargs > 0 and (n[#n].tag == "Call" or n[#n].tag == "Invoke" or n[#n].tag == "Dots")
            local name = tname and (tname .. "." .. fname) or f[1]
            -- Drafts' argument lists are guessed from the C++ (tools/api_index/draft.py):
            -- only reviewed entries are trusted for counts.
            if entry.draft then
               -- nothing
            elseif entry.min and nargs < entry.min and not open then
               at("K102", f.tag == "Index" and f or f, {msg = ("%s needs %s, got %d (%s)"):format(name,
                  plural(entry.min, "argument"), nargs, entry.signature or name)})
            elseif entry.max and (open and nargs - 1 or nargs) > entry.max then
               local extra = n[entry.max + 2]
               at("K103", extra or f, {msg = ("%s takes at most %s, got %d (%s)"):format(name,
                  plural(entry.max, "argument"), open and nargs - 1 or nargs, entry.signature or name)})
            end
            if entry.deprecated then
               local why = type(entry.deprecated) == "string" and entry.deprecated ~= "" and (": " .. entry.deprecated) or ""
               at("K106", key, {msg = name .. " is deprecated" .. why})
            elseif entry.stability == "experimental" then
               at("K107", key, {msg = name .. " is experimental and may change"})
            end
         end
         -- hook.Add("Thnik", ...)
         if f.tag == "Index" and is_id(f[1], "hook") and f[2].tag == "String" then
            local m = f[2][1]
            local ev = n[2]
            if (m == "Add" or m == "Remove") and ev and ev.tag == "String" and not API.hooks[ev[1]] then
               local guess = closest(ev[1], API.hooks)
               -- "CbPlayerJoined": a game's own event named after an engine hook with its prefix put in front, not a slip.
               if guess and #ev[1] > #guess and ev[1]:sub(-#guess) == guess and ev[1]:match("^%u%l+") then guess = nil end
               if guess then
                  local w = at("K104", ev, {msg = ("'%s' is not an engine hook; did you mean '%s'?"):format(ev[1], guess)})
                  w.fix = {text = '"' .. guess .. '"', title = "Change to " .. guess}
               end
               -- No close match: a script's own event (another script hook.Runs it). Fine.
            end
         end
      elseif tag == "Invoke" then
         -- physics:box(...) passes the physics table as the first argument
         local obj, method = n[1], n[2]
         if obj.tag == "Id" and not obj.var and API.tables[obj[1]] and method.tag == "String"
               and API.tables[obj[1]].functions[method[1]] then
            local w = at("K109", method, {msg = ("%s:%s passes the %s table as the first argument; write %s.%s"):format(
               obj[1], method[1], obj[1], obj[1], method[1])})
            w.fix_colon = true
         end
      elseif tag == "Fornum" then
         local step = n[5] and n[4] or nil   -- {var, start, stop, step, block} or {var, start, stop, block}
         if step then
            local s = step
            if s.tag == "Op" and s[1] == "unm" then s = s[2] end
            if s.tag == "Number" and tonumber(s[1]) == 0 then
               at("K112", step, {msg = "for loop step is 0: Lua stops with an error ('for' step is zero)"})
            end
         end
      elseif tag == "While" or tag == "Repeat" then
         local cond, body
         if tag == "While" then cond, body = n[1], n[2] else body, cond = n[1], n[2] end
         local truth = const_truth(cond)
         local endless = (tag == "While" and truth == true) or (tag == "Repeat" and truth == false)
         local exits, unknown = loop_exits(body)
         if endless and not exits and not unknown then
            at("K110", n, {msg = (tag == "While" and "while true" or "repeat ... until false") ..
               " with no break, return or coroutine.yield inside: it never ends, and the engine stops this script " ..
               "after its instruction budget"}).end_column = chstate:offset_to_column(n.line, n.offset + (tag == "While" and 4 or 5))
         elseif truth == nil and not exits and not unknown then
            local vars = cond_locals(cond)
            if vars then
               local outside = false
               for v in pairs(vars) do
                  if assigned_elsewhere[v] then outside = true end
                  if tag == "Repeat" then
                     -- a local declared inside the repeat body is new every time round
                     walk(body, function(m)
                        if (m.tag == "Local" or m.tag == "Localrec") then
                           for _, id in ipairs(m[1]) do if id.var == v then outside = true end end
                        end
                     end)
                  end
               end
               if not outside and not sets_any(body, vars) then
                  local names = {}
                  for v in pairs(vars) do names[#names + 1] = v.name end
                  table.sort(names)
                  at("K111", cond, {msg = ("nothing in this loop changes %s, so once it runs it never stops"):format(
                     table.concat(names, ", "))})
               end
            end
         end
      end
   end
   walk(chstate.ast, check_calls)

   -- K115: `local a, b = f and f(x)` keeps only one value: Lua cuts a call to its first
   -- result inside an expression, so b is always nil (KD hit it twice, 14 Dec).
   local function target_name(t)
      if t.tag == "Id" then return t[1] end
      if t.tag == "Index" and t[2].tag == "String" and t[1].tag == "Id" then return t[1][1] .. "." .. t[2][1] end
      return nil
   end
   walk(chstate.ast, function(n)
      if (n.tag == "Local" or n.tag == "Set") and n[1] and #n[1] >= 2 and n[2] and #n[2] == 1 then
         local e = n[2][1]
         local r = e.tag == "Op" and e[3]
         if r and r.tag == "Paren" then r = r[1] end
         if r and (e[1] == "and" or e[1] == "or") and (r.tag == "Call" or r.tag == "Invoke") then
            local names = {}
            for i, t in ipairs(n[1]) do names[i] = target_name(t) or ("value " .. i) end
            local list = table.concat(names, ", ")
            local first = n.tag == "Local" and ("local " .. list) or list
            local function text(x, fallback)
               if x.offset and x.end_offset and chstate.source_bytes then
                  return chstate.source_bytes:sub(x.offset, x.end_offset)
               end
               return fallback
            end
            local test, call = text(e[2], "<test>"), text(e[3], "<call>")
            local fix
            if e[1] == "and" then
               fix = ("%s; if %s then %s = %s end"):format(first, test, list, call)
            else
               fix = ("%s = %s; if not %s then %s = %s end"):format(first, test, names[1], list, call)
            end
            at("K115", n, {msg = ("%s = ... %s <call>: an %s gives one value, so %s %s always nil. "
               .. "Write it in two lines: %s"):format(list, e[1], e[1], table.concat(names, ", ", 2),
               #names == 2 and "is" or "are", fix)})
         end
      end
   end)

   -- K113: a function whose every run calls itself before anything can stop it.
   local function self_call(fnode, matches)
      local body = fnode[2]
      local found
      local function scan_expr(e)
         if found or type(e) ~= "table" then return end
         if e.tag == "Function" then return end
         if e.tag == "Op" and (e[1] == "and" or e[1] == "or") then scan_expr(e[2]) return end
         if e.tag == "Call" and matches(e[1]) then found = e return end
         for i = 1, #e do scan_expr(e[i]) end
      end
      local function scan_block(block)
         for _, st in ipairs(block) do
            if found then return end
            local tag = st.tag
            if tag == "Return" then
               for i = 1, #st do scan_expr(st[i]) end
               return "stop"
            elseif tag == "Do" then
               if scan_block(st) == "stop" then return "stop" end
            elseif tag == "If" or tag == "While" or tag == "Repeat" or tag == "Fornum" or tag == "Forin"
                  or tag == "Goto" or tag == "Label" or tag == "Break" then
               -- a branch or a loop: past here the call may not happen
               if tag == "If" then scan_expr(st[1]) end
               return "stop"
            elseif tag == "Call" or tag == "Invoke" then
               scan_expr(st)
            elseif tag == "Local" or tag == "Set" then
               if st[2] then for _, e in ipairs(st[2]) do scan_expr(e) end end
            end
         end
      end
      scan_block(body)
      return found
   end
   walk(chstate.ast, function(n)
      local fnode, matches, name
      if n.tag == "Localrec" then
         local id, f = n[1][1], n[2][1]
         if f and f.tag == "Function" and id.var then
            fnode, name = f, id[1]
            matches = function(e) return e.tag == "Id" and e.var == id.var end
         end
      elseif n.tag == "Set" and #n[1] == 1 and n[2] and n[2][1] and n[2][1].tag == "Function" then
         local lhs = n[1][1]
         fnode = n[2][1]
         if lhs.tag == "Id" and not lhs.var then
            name = lhs[1]
            matches = function(e) return e.tag == "Id" and not e.var and e[1] == lhs[1] end
         elseif lhs.tag == "Index" and lhs[1].tag == "Id" and lhs[2].tag == "String" then
            name = lhs[1][1] .. "." .. lhs[2][1]
            matches = function(e)
               return e.tag == "Index" and e[1].tag == "Id" and e[1][1] == lhs[1][1] and e[1].var == lhs[1].var
                  and e[2].tag == "String" and e[2][1] == lhs[2][1]
            end
         end
      end
      if fnode and matches then
         local call = self_call(fnode, matches)
         if call then
            at("K113", call, {msg = ("%s calls itself every time it runs, before anything can stop it; it never finishes"):format(name)})
         end
      end
   end)
end

-- ------------------------------------------------------------------ check

local SEVERITY_ORDER = {error = 1, warning = 2, info = 3, hint = 4}

local function message_of(w)
   if w.msg and w.code:sub(1, 1) == "K" then return w.msg end
   local info = stages.warnings[(w.code:gsub("^L", ""))]
   if not info then return w.msg or w.code end
   local fmt = info.message_format
   if type(fmt) == "function" then fmt = fmt(w) end
   return (fmt:gsub("{([_a-zA-Z0-9]+)(!?)}", function(field, highlight)
      local v = w[field]
      if v == nil then return "" end
      if highlight == "!" then return "'" .. tostring(v) .. "'" end
      return tostring(v)
   end))
end

-- Turns luacheck's global warnings about engine tables and sandbox names
-- into the engine's own codes, with a "did you mean" and a fix.
local function rewrite(w)
   local code = w.code
   if (code == "113" or code == "111" or code == "112") and NOT_IN_SANDBOX[w.name] then
      w.code, w.msg = "K105", NOT_IN_SANDBOX[w.name]
   elseif code == "143" and w.name == "string" and w.field == "dump" then
      w.code, w.msg = "K105", "string.dump is not in the sandbox"
   elseif code == "143" and API.tables[w.name] and w.indexing and #w.indexing >= 1 then
      local fname = w.indexing[1]
      local t = API.tables[w.name]
      local guess = closest(fname, t.functions)
      w.code = "K101"
      w.msg = ("%s.%s is not an engine function"):format(w.name, fname) ..
         (guess and ("; did you mean %s.%s?"):format(w.name, guess) or (" (see docs: the %s table)"):format(w.name))
      w.field_only = fname
      if guess then w.fix = {text = guess, title = ("Change to %s.%s"):format(w.name, guess)} end
   elseif (code == "121" or code == "122" or code == "142") and API.tables[w.name] then
      w.code = "K108"
      w.msg = ("%s is an engine table and read-only: keep your data in a local, or in shared"):format(w.name)
   elseif code == "113" and not API.tables[w.name] then
      local names = {}
      for n in pairs(API.tables) do names[n] = true end
      for n in pairs(SANDBOX_GLOBALS) do names[n] = true end
      local guess = closest(w.name, names)
      if guess then
         w.guess = guess
         w.fix = {text = guess, title = "Change to " .. guess}
      end
   end
   if code:match("^%d") and w.code == code then w.code = "L" .. code end
   return w
end

local function finish(chstate, w, columns, src_lines)
   local code = w.code
   local spec = CODES[code] or {"warning", ""}
   local d = {
      code = code,
      severity = spec[1],
      tip = spec[2],
      line = w.line,
      message = message_of(w),
   }
   if w.guess then d.message = d.message .. "; did you mean '" .. w.guess .. "'?" end
   d.col = columns(w.line, w.column or 1)
   d.end_line = w.end_line or w.line
   d.end_col = columns(d.end_line, (w.end_column or w.column or 1) + 1) - 1
   if w.field_only then
      -- luacheck points at the table's name; underline the field instead
      local line = src_lines[d.line] or ""
      local s, e = line:find("^" .. w.name .. "%s*%.%s*" .. w.field_only:gsub("%p", "%%%0"), d.col)
      if s then
         d.col = e - #w.field_only + 1
         d.end_col = e
      end
   end
   if w.fix then
      d.fix = {text = w.fix.text, title = w.fix.title, line = d.line, end_line = d.end_line, col = d.col, end_col = d.end_col}
   end
   if w.fix_colon then
      local line = src_lines[d.line] or ""
      local colon = d.col - 1
      if line:sub(colon, colon) == ":" then
         d.fix = {text = ".", title = "Use a dot", line = d.line, col = colon, end_line = d.line, end_col = colon}
      end
   end
   if w.prev_line then
      d.related = {{line = w.prev_line, col = columns(w.prev_line, w.prev_column or 1),
         message = "the block that is not closed starts here"}}
   end
   return d
end

local function split_lines(src)
   local lines = {}
   for l in (src .. "\n"):gmatch("([^\n]*)\n") do lines[#lines + 1] = (l:gsub("\r$", "")) end
   return lines
end

-- opts: {strict, hints, style, max_line_length, max_cyclomatic_complexity,
-- globals = {...}, ignore = {...}}. Returns a list of diagnostics (tables with
-- code, severity, tip, line, col, end_line, end_col, message, fix?, related?)
-- and the check state (for tokens).
local function run(src, opts)
   opts = opts or {}
   local chstate = check_state.new(src)
   local ok, err = utils.try(stages.run, chstate)
   local columns = make_columns(src)
   local src_lines = split_lines(src)
   if not ok then
      local e = err.err
      if not utils.is_instance(e, parser.SyntaxError) then
         return {{code = "K000", severity = "error", tip = CODES.K000[2], line = 1, col = 1, end_line = 1, end_col = 1,
            message = "the checker failed: " .. tostring(e) .. "\n" .. tostring(err.traceback)}}, nil
      end
      local w = {code = "011", line = e.line, msg = e.msg,
         column = chstate:offset_to_column(e.line, e.offset),
         end_column = chstate:offset_to_column(e.line, e.end_offset)}
      if e.prev_line then
         w.prev_line = e.prev_line
         w.prev_column = chstate:offset_to_column(e.prev_line, e.prev_offset)
      end
      local d = finish(chstate, w, columns, src_lines)
      d.code, d.severity, d.tip = "K001", "error", CODES.K001[2]
      return {d}, nil
   end

   core_utils.sort_by_location(chstate.warnings)
   local check_result = {
      warnings = chstate.warnings,
      inline_options = chstate.inline_options,
      line_lengths = chstate.line_lengths,
      line_endings = chstate.line_endings,
   }
   local fopts = {
      std = "khy",
      allow_defined_top = true,
      max_line_length = opts.style and (opts.max_line_length or 120) or false,
      max_cyclomatic_complexity = (opts.max_cyclomatic_complexity or 0) > 0 and opts.max_cyclomatic_complexity or false,
      read_globals = (function()
         local g = {}
         for _, name in ipairs(opts.globals or {}) do g[#g + 1] = name end
         return g
      end)(),
      ignore = {},
   }
   if not opts.style then
      for _, c in ipairs({"611", "612", "613", "614", "621", "631"}) do fopts.ignore[#fopts.ignore + 1] = c end
   end
   local report = filter.filter({check_result}, fopts, {khy = STD})[1]
   if report.fatal then
      return {{code = "K000", severity = "error", tip = CODES.K000[2], line = 1, col = 1, end_line = 1, end_col = 1,
         message = "the checker failed: " .. tostring(report.msg or report.fatal)}}, chstate
   end
   local warnings = {}
   for _, w in ipairs(report) do warnings[#warnings + 1] = rewrite(w) end

   -- variables set inside a function other than the one they live in
   local assigned_elsewhere = {}
   do
      local fn_of = {}
      local function visit(n, fn)
         if type(n) ~= "table" then return end
         if n.tag == "Function" then fn = n end
         if (n.tag == "Local" or n.tag == "Localrec") and n[1] then
            for _, id in ipairs(n[1]) do if id.var then fn_of[id.var] = fn_of[id.var] or fn end end
         elseif n.tag == "Function" and n[1] then
            for _, id in ipairs(n[1]) do if id.var then fn_of[id.var] = n end end
         elseif (n.tag == "Fornum" or n.tag == "Forin") and n[1] then
            local vars = n.tag == "Fornum" and {n[1]} or n[1]
            for _, id in ipairs(vars) do if id.var then fn_of[id.var] = fn end end
         end
         if n.tag == "Set" then
            for _, lhs in ipairs(n[1]) do
               if lhs.tag == "Id" and lhs.var and fn_of[lhs.var] ~= fn then assigned_elsewhere[lhs.var] = true end
            end
         end
         for i = 1, #n do visit(n[i], fn) end
      end
      visit(chstate.ast, "top")
   end
   engine_checks(chstate, warnings, assigned_elsewhere)

   local ignore = opts.ignore or {}
   local out = {}
   for _, w in ipairs(warnings) do
      local d = finish(chstate, w, columns, src_lines)
      local skip = false
      for _, ig in ipairs(ignore) do
         if d.code:sub(1, #ig) == ig then skip = true end
      end
      if d.severity == "hint" and opts.hints == false then skip = true end
      if not skip then
         if opts.strict and d.severity == "warning" then d.severity = "error" end
         out[#out + 1] = d
      end
   end
   table.sort(out, function(a, b)
      if a.line ~= b.line then return a.line < b.line end
      if a.col ~= b.col then return a.col < b.col end
      if a.severity ~= b.severity then return SEVERITY_ORDER[a.severity] < SEVERITY_ORDER[b.severity] end
      return a.code < b.code
   end)
   return out, chstate
end

function M.check(src, opts)
   local out = run(src, opts)
   return out
end

local tokens_of

-- ------------------------------------------------------------------ tokens

local KEYWORD_TOKENS = utils.array_to_set({"and", "break", "do", "else", "elseif", "end", "false", "for",
   "function", "goto", "if", "in", "local", "nil", "not", "or", "repeat", "return", "then", "true", "until", "while"})

-- {line, col, len, kind, id} rows for highlighting (kind names as in
-- khy/LuaCheck.h: keyword, string, number, comment, operator, local, global,
-- api_table, api_function, hook_name, deprecated, unknown, error, name).
tokens_of = function(src, chstate)
   local columns = make_columns(src)
   -- what each name in the source is, by its character offset
   local kind_at, id_at = {}, {}
   local defined_top = {}
   if chstate then
      walk(chstate.ast, function(n)
         if n.tag == "Set" then
            for _, lhs in ipairs(n[1]) do
               if lhs.tag == "Id" and not lhs.var then defined_top[lhs[1]] = true end
            end
         end
      end)
      walk(chstate.ast, function(n)
         local tag = n.tag
         if tag == "Id" then
            if not kind_at[n.offset] then
               if n.var then
                  kind_at[n.offset] = "local"
               elseif API.tables[n[1]] then
                  local fn = API.tables[n[1]].functions[""]
                  kind_at[n.offset] = fn and "api_function" or "api_table"
                  id_at[n.offset] = fn and fn.id or API.tables[n[1]].id
               elseif SANDBOX_GLOBALS[n[1]] or n[1] == "shared" or defined_top[n[1]] then
                  kind_at[n.offset] = "global"
               else
                  kind_at[n.offset] = "unknown"
               end
            end
         elseif tag == "Index" then
            local tname, fname, key = api_index(n)
            if tname then
               local f = API.tables[tname].functions[fname]
               if not f then
                  kind_at[key.offset] = "unknown"
               elseif f.deprecated then
                  kind_at[key.offset], id_at[key.offset] = "deprecated", f.id
               else
                  kind_at[key.offset], id_at[key.offset] = "api_function", f.id
               end
            end
         elseif tag == "Call" then
            local f = n[1]
            if f.tag == "Index" and is_id(f[1], "hook") and n[2] and n[2].tag == "String" then
               local h = API.hooks[n[2][1]]
               if h then kind_at[n[2].offset], id_at[n[2].offset] = "hook_name", h.id end
            end
         end
      end)
   end

   local decoder = require "luacheck.decoder"
   local decoded = decoder.decode(src)
   local state = lexer.new_state(decoded)
   local out = {}
   local function emit(line, offset, end_offset, kind, id)
      -- one row per line for tokens that span lines
      local line_offsets = state.line_offsets
      local l = line
      local start = offset
      while true do
         local next_start = line_offsets[l + 1]
         local stop = end_offset
         if next_start and next_start <= end_offset then stop = next_start - 2 end
         local c0 = start - line_offsets[l] + 1
         local c1 = stop - line_offsets[l] + 1
         if c1 >= c0 then
            local b0 = columns(l, c0)
            local b1 = columns(l, c1 + 1) - 1
            out[#out + 1] = {l, b0, b1 - b0 + 1, kind, id}
         end
         if not next_start or next_start > end_offset then break end
         l = l + 1
         start = next_start
      end
   end
   -- Lua 5.5: `global` is a keyword only where it starts a declaration
   -- (`global x`, `global <const> *`, `global function f`); anywhere else it
   -- is still a name. A use as a variable is in kind_at already.
   local function starts_global_declaration(prev_token)
      if prev_token == "." or prev_token == ":" then return false end
      local l, o = state.line, state.offset
      local nxt
      repeat nxt = lexer.next_token(state) until nxt ~= "short_comment" and nxt ~= "long_comment"
      state.line, state.offset = l, o
      return nxt == "<" or nxt == "name" or nxt == "*" or nxt == "function"
   end
   local prev_token
   while true do
      local token, value, line, offset, err_end = lexer.next_token(state)
      if not token then
         emit(line, offset, err_end or offset, "error")
         break
      end
      if token == "eof" then break end
      local end_offset = state.offset - 1
      local kind, id
      if token == "name" then
         kind, id = kind_at[offset] or "name", id_at[offset]
         if kind == "name" and value == "global" and starts_global_declaration(prev_token) then kind = "keyword" end
      elseif KEYWORD_TOKENS[token] then
         kind = "keyword"
      elseif token == "string" then
         kind, id = kind_at[offset] or "string", id_at[offset]
         if kind ~= "hook_name" then kind = "string" end
      elseif token == "number" then
         kind = "number"
      elseif token == "short_comment" or token == "long_comment" then
         kind = "comment"
      else
         kind = "operator"
      end
      emit(line, offset, end_offset, kind, id)
      if kind ~= "comment" then prev_token = token end
   end
   return out
end

function M.tokens(src)
   local _, chstate = run(src, {hints = false})
   return tokens_of(src, chstate)
end

-- Both at once, from one parse (what the editor calls after an edit).
function M.analyze(src, opts)
   local diags, chstate = run(src, opts)
   return diags, tokens_of(src, chstate)
end

return M
