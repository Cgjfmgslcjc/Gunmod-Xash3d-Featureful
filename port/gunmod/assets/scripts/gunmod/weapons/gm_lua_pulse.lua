entity.register_behavior("weapon_gm_lua_pulse", {
    primary_attack = function(self, owner)
        if not owner or not owner:IsValid() then
            return
        end

        local clip = Weapon.GetClip(self)
        if clip == 0 then
            Weapon.SetNextPrimaryAttack(self, Game.GetTime() + 0.15)
            return
        end

        local source = Player.GetEyePosition(owner)
        local direction = Player.GetAimVector(owner)

        Weapon.FireBullets(
            owner,
            1,
            source,
            direction,
            Vector(0.015, 0.015, 0),
            8192,
            18
        )

        if clip > 0 then
            Weapon.SetClip(self, clip - 1)
        end
        Weapon.SetNextPrimaryAttack(self, Game.GetTime() + 0.18)
    end
})
