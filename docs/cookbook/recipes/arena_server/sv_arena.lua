-- sv_arena.lua: a dedicated server's script (docs/SERVER_HOSTING.md). It
-- greets everyone who joins by the server's name, counts the hits players
-- report, puts each round's score on the "arena" leaderboard and says the
-- best three to everyone. A player who sends more than ten hits a second
-- is kicked, with the reason. Run it with
--   khy_server --roles players,scripts,leaderboard --scripts <this folder>
-- (docs/cookbook/systems.md)

local hits, names, lastSecond = {}, {}, {}

hook.Add("PlayerJoin", "arena", function(id, name)
  hits[id], names[id], lastSecond[id] = 0, name, {}
  server.say(string.format("Welcome to %s, %s!", server.name(), name))
end)

hook.Add("PlayerLeave", "arena", function(id)
  hits[id], names[id], lastSecond[id] = nil, nil, nil
end)

hook.Add("NetMessage", "arena", function(name, data, from)
  if not hits[from] then return end
  if name == "hit" then
    -- Hits in the last second: more than ten is a cheat.
    local now, recent = khy.time(), {}
    for _, t in ipairs(lastSecond[from]) do if now - t < 1 then recent[#recent + 1] = t end end
    recent[#recent + 1] = now
    lastSecond[from] = recent
    if #recent > 10 then server.kick(from, "too many hits a second") return end
    hits[from] = hits[from] + 1
  elseif name == "round_over" then
    server.score("arena", names[from], hits[from])   -- the server's count, not the player's
    hits[from] = 0
    local best = {}
    for i, row in ipairs(server.top("arena", 3)) do best[#best + 1] = string.format("%d. %s %d", i, row.name, row.score) end
    server.say("Best: " .. table.concat(best, ", "))
  end
end)
