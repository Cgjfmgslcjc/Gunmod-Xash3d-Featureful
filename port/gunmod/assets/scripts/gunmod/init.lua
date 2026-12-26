-- Gunmod Lua server bootstrap.
-- Scripts are loaded through the game VFS; no filesystem or socket library is exposed.

Hook.Add("OnMapStart", "gunmod.lua.map_start", function()
    print("Lua map started: " .. Game.GetMapName())
end)

Hook.Add("OnMapEnd", "gunmod.lua.map_end", function()
    print("Lua map ended: " .. Game.GetMapName())
end)

Command.Register("gunmod_lua_status", function(args, raw)
    print("Gunmod Lua 5.4.9")
    print("Map: " .. Game.GetMapName())
    print("Time: " .. tostring(Game.GetTime()))
    print("Players: " .. tostring(#Player.GetAll()))
end)
