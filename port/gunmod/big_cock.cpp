#include "extdll.h"
#include "util.h"
#include "cbase.h"
#include "weapons.h"
#ifndef CLIENT_DLL
#include "gunmod_rules.h"
#include "ammoregistry.h"
#endif
#include "gunmod_weapon_ids.h"
#include "player.h"

namespace
{
enum big_cock_anim_e
{
    BIGCOCK_IDLE1 = 0,
    BIGCOCK_IDLE2,
    BIGCOCK_IDLE3,
    BIGCOCK_SHOOT,
    BIGCOCK_SHOOT_EMPTY,
    BIGCOCK_RELOAD,
    BIGCOCK_RELOAD_NOT_EMPTY,
    BIGCOCK_DRAW,
    BIGCOCK_HOLSTER,
    BIGCOCK_ADD_SILENCER
};
}

class CBigCock : public CConfigurableWeapon
{
public:
    void Spawn() override
    {
        pev->classname = MAKE_STRING("weapon_big_cock");
        CConfigurableWeapon::Spawn();
    }

    void PrecacheDefaultModelSounds() override
    {
#ifndef CLIENT_DLL
        GunmodRules_RegisterCVars();
        // 9mm is a Featureful-owned ammo type. Its max carry is controlled
        // by features/maxammo.cfg; this weapon must not override it globally.
#endif
        PRECACHE_SOUND("items/9mmclip1.wav");
        PRECACHE_SOUND("items/9mmclip2.wav");
        PRECACHE_SOUND("weapons/pl_gun1.wav");
        PRECACHE_SOUND("weapons/pl_gun2.wav");
        PRECACHE_SOUND("weapons/ck_gun3.wav");
        PRECACHE_GENERIC("sprites/weapon_big_cock.txt");
    }

    int WeaponId() const override { return WEAPON_BIG_COCK; }
	bool IsEnabledInMod() override
	{
#ifndef CLIENT_DLL
		GunmodRules_RegisterCVars();
		return GunmodRules_CustomWeaponsEnabled();
#else
		return true;
#endif
	}
    bool UseDecrement() override { return false; }

    // Gunmod's glock1/glock2 client events always play fire animations with
    // viewmodel body 2, while deploy/reload/idle use the default body.
    void PrimaryAttack() override
    {
        const int clipBefore = m_iClip;
        m_bFiring = true;
        CConfigurableWeapon::PrimaryAttack();
        FinishGunmodAttack(clipBefore);
        m_bFiring = false;
    }

    void SecondaryAttack() override
    {
        const int clipBefore = m_iClip;
        m_bFiring = true;
        CConfigurableWeapon::SecondaryAttack();
        FinishGunmodAttack(clipBefore);
        m_bFiring = false;
    }

    int ViewModelBody() override
    {
        return m_bFiring ? 2 : CConfigurableWeapon::ViewModelBody();
    }

    bool GetItemInfo(ItemInfo* p) override
    {
        p->iSlot = 1;
        p->iPosition = 3;
        return true;
    }

    WeaponParameters GetDefaultParameters() const override
    {
        WeaponParameters params;

        params.initialAmmoAmount = 17;
        params.maxClip = 14;
        params.ammoName = "9mm";

        params.worldModel = "models/w_9mmcockgunn.mdl";
        params.viewModel = "models/v_9mmcockgunn.mdl";
        params.playerModel = "models/p_9mmcockgunn.mdl";
        params.playerAnimExt = "onehanded";
        params.priority = 21;

        params.deploy.animIndex = BIGCOCK_DRAW;

        params.idleAnims.main = WeaponParameters::IdleAnimArray{
            WeaponParameters::IdleAnim{BIGCOCK_IDLE3, 0.3f, 49.0f / 16.0f},
            WeaponParameters::IdleAnim{BIGCOCK_IDLE1, 0.3f, 60.0f / 16.0f},
            WeaponParameters::IdleAnim{BIGCOCK_IDLE2, 0.4f, 40.0f / 16.0f}
        };

        params.fire.fireType = WeaponParameters::Fire::BULLETS;
        params.fire.fireType.alt = WeaponParameters::Fire::BULLETS;
        params.fire.damageInfo.main.damage = 40.0f;
        params.fire.damageInfo.Materialize(true).damage = 25.0f;
        params.fire.anims.main = {BIGCOCK_SHOOT};
        params.fire.anims.mainEmptied = {BIGCOCK_SHOOT_EMPTY};
        params.fire.anims.alt = {BIGCOCK_SHOOT};
        params.fire.anims.altEmptied = {BIGCOCK_SHOOT_EMPTY};

        params.fire.sound = {
            CHAN_WEAPON,
            {"weapons/ck_gun3.wav"},
            FloatRange(0.92f, 1.0f),
            ATTN_NORM,
            IntRange(98, 101)
        };

        params.fire.spread.SetStaticSpread(false, 0.0f);
        params.fire.spread.SetStaticSpread(true, 0.02f);
        params.fire.cycleTime.main = 0.9f;
        params.fire.cycleTime.alt = 0.06f;
        params.fire.idleDelay = FloatRange(10.0f, 15.0f);
        params.fire.allowUnderwater = true;
        params.fire.autoAimDegree.main = AUTOAIM_10DEGREES;
        params.fire.autoAimDegree.alt = 0.0f;
        params.fire.muzzleFlash = true;
        // Gunmod's BIG_EXPLOSION_VOLUME is 2048; keep the value shared by client/server.
        params.fire.weaponVolume = 2048;
        params.fire.weaponFlash = NORMAL_GUN_FLASH;
        params.fire.tracerFreq = 5;
        params.fire.bulletDistance = 8192;
        params.fire.delayAfterEmpty = 0.4f;
        params.fire.clientPunchPitch = -2.0f; // Gunmod EV_FireGlock1/2 applies V_PunchAxis(0, -2).
        params.fire.clientPunchYaw = 0.0f;
        params.fire.pushbackForce.main = 500.0f;
        params.fire.pushbackForce.alt = 125.0f;
        params.fire.pushbackVertical = true;
        params.fire.shellOffsetForward = 20;
        params.fire.shellOffsetUp = -12;
        params.fire.shellOffsetSide = 4;
        params.fire.shellModel = "models/shell.mdl";
        params.fire.shellSound = TE_BOUNCE_SHELL;

        params.secondaryFireType = SecondaryFireType::ALTERNATIVE_FIRE;

        params.reload.animIndex = {WeaponParameters::ReloadAnim(BIGCOCK_RELOAD_NOT_EMPTY)};
        params.reload.animIndex.mainEmptied = {WeaponParameters::ReloadAnim(BIGCOCK_RELOAD)};
        params.reload.duration = 1.5f;
        params.reload.idleDelay = FloatRange(10.0f, 15.0f);

        params.dropAmmo.classname = "ammo_cockclip";
        return std::move(params);
    }

private:
    void FinishGunmodAttack(int clipBefore)
    {
        // Match the original Gunmod Glock implementation: both attack buttons
        // share the cycle timer, regardless of which fire mode was used.
        if (m_iClip >= clipBefore)
            return;

        m_flNextSecondaryAttack = m_flNextPrimaryAttack;

        // The custom viewmodel stores its firing sequences in body 2. The
        // generic configurable-weapon event does not reliably deliver that
        // body state on every client/server prediction path, so explicitly
        // send the selected firing sequence with the correct bodygroup.
        const int savedBody = pev->body;
        const bool savedForceAnimations = m_ForceSendAnimations;
        pev->body = 2;
        m_ForceSendAnimations = true;
        SendWeaponAnim(m_iClip == 0 ? BIGCOCK_SHOOT_EMPTY : BIGCOCK_SHOOT);
        m_ForceSendAnimations = savedForceAnimations;
        pev->body = savedBody;
    }

    bool m_bFiring{false};
};

LINK_WEAPON_TO_CLASS(weapon_big_cock, CBigCock)
LINK_ENTITY_TO_CLASS(weapon_90mhandcock, CBigCock)
