entity.register_behavior("gm_lua_crate", {
    spawn = function(self)
        self:SetHealth(60)
        print("Lua crate spawned at " .. tostring(self:GetOrigin()))
    end,

    touch = function(self, other)
        if other and other:IsPlayer() then
            Player.PrintMessage(other, "You touched a Lua-controlled crate.")
        end
    end,

    remove = function(self)
        print("Lua crate removed.")
    end
})
