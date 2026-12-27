#include <cmath>
#ifndef CLIENT_DLL
#include <cstring>
#include "extdll.h"
#include "util.h"
#endif
#include "pm_defs.h"
#include "pm_movevars.h"
#include "pm_shared.h"
#include "in_defs.h"
#include "jumpkit_shared.h"

namespace
{
constexpr float JUMPKIT_DOUBLE_JUMP_SPEED = 350.0f;
constexpr float JUMPKIT_DOUBLE_JUMP_HORIZONTAL_SPEED = 250.0f;
constexpr float JUMPKIT_SLIDE_START_SPEED = 170.0f;
constexpr float JUMPKIT_SLIDE_END_SPEED = 80.0f;
constexpr float JUMPKIT_SLIDE_FRICTION = 0.20f;
constexpr float JUMPKIT_SLIDE_SPEED_BOOST = 1.25f;
constexpr float JUMPKIT_SLIDE_ACCELERATION = 650.0f;
constexpr float JUMPKIT_SLIDE_MAX_SPEED_SCALE = 1.60f;

constexpr float JUMPKIT_WALL_TRACE_DISTANCE = 24.0f;
constexpr float JUMPKIT_WALL_NORMAL_Z_LIMIT = 0.25f;
constexpr float JUMPKIT_WALL_TARGET_DISTANCE = 16.0f;
constexpr float JUMPKIT_WALL_ADHESION_STIFFNESS = 500.0f;
constexpr float JUMPKIT_WALL_VERTICAL_DAMPING = 120.0f;
constexpr float JUMPKIT_WALL_ADHESION_MAX_ACCEL = 1400.0f;
constexpr float JUMPKIT_WALL_RUN_ACCEL = 1100.0f;
constexpr float JUMPKIT_WALL_RUN_DRAG = 180.0f;
constexpr float JUMPKIT_WALL_RUN_SPEED_SCALE = 1.15f;
constexpr float JUMPKIT_WALL_VIEW_TILT = 12.0f;
constexpr float JUMPKIT_WALL_VIEW_TILT_RESPONSE = 12.0f;
constexpr float JUMPKIT_WALL_RUN_DURATION = 1.75f;
constexpr float JUMPKIT_WALL_RUN_EXIT_OUTWARD_SPEED = 15.0f;
constexpr float JUMPKIT_WALL_CROUCH_EXIT_BOOST = 150.0f;
constexpr float JUMPKIT_WALL_CONTACT_GRACE = 0.20f;

constexpr float JUMPKIT_WALL_REENTRY_DELAY = 0.20f;

constexpr float JUMPKIT_WALL_JUMP_OUTWARD = 220.0f;
constexpr float JUMPKIT_WALL_JUMP_UPWARD = 250.0f;

constexpr int JUMPKIT_SOUND_CHANNEL_ITEM = 3; // GoldSrc CHAN_ITEM
constexpr int JUMPKIT_SOUND_CHANNEL_BODY = 4; // GoldSrc CHAN_BODY

bool IsGrounded(const playermove_s* move);
constexpr float JUMPKIT_SOUND_ATTENUATION = 0.8f;

static const char* const g_doubleJumpSounds[] =
{
    "sound/tf2/jumpjet_dj_1.wav",
    "sound/tf2/jumpjet_dj_2.wav",
    "sound/tf2/jumpjet_dj_3.wav"
};
static const char* const g_wallRunSounds[] =
{
    "sound/tf2/jumpjet_jumpstart_1.wav",
    "sound/tf2/jumpjet_jumpstart_2.wav",
    "sound/tf2/jumpjet_jumpstart_3.wav"
};
static const char* const g_rechargeSounds[] =
{
    "sound/tf2/jumpjet_wallrunbody_1.wav",
    "sound/tf2/jumpjet_wallrunbody_2.wav",
    "sound/tf2/jumpjet_wallrunbody_3.wav"
};
static const char* const g_wallLeaveSounds[] =
{
    "sound/tf2/jumpjet_chuff_1.wav",
    "sound/tf2/jumpjet_chuff_2.wav",
    "sound/tf2/jumpjet_chuff_3.wav",
    "sound/tf2/jumpjet_chuff_4.wav"
};

void PlayRandomJumpKitSound(playermove_s* move, const char* const* sounds,
                            int count, int channel)
{
#ifdef CLIENT_DLL
    if (!move || !move->PM_PlaySound || count <= 0)
        return;
#else
    if (!move || count <= 0)
        return;
#endif

    const int index = move->RandomLong ? move->RandomLong(0, count - 1) : 0;
    if (index < 0 || index >= count)
        return;

#ifndef CLIENT_DLL
    // PM_PlaySound is filtered from the player whose PMove is being simulated.
    // Emit from the authoritative server player entity so the owner also hears it.
    edict_t* player = INDEXENT(move->player_index + 1);
    if (!player || player->free)
        return;

    const char* sample = sounds[index];
    if (std::strncmp(sample, "sound/", 6) == 0)
        sample += 6; // EMIT_SOUND_DYN paths are relative to sound/.
    EMIT_SOUND_DYN(player, channel, sample,
                   1.0f, JUMPKIT_SOUND_ATTENUATION, 0, 100);
#else
    // Keep the existing client-side implementation unchanged. The Jump Kit
    // PM_Move hooks are injected server-side only, so this path is not used.
    if (!move->PM_PlaySound)
        return;
    move->PM_PlaySound(channel, sounds[index],
                       1.0f, JUMPKIT_SOUND_ATTENUATION, 0, 100);
#endif
}

void PlayRandomJumpKitSound(playermove_s* move, const char* const* sounds,
                            const bool* available, int count, int channel)
{
#ifdef CLIENT_DLL
    if (!move || !move->PM_PlaySound || count <= 0)
        return;
#else
    if (!move || count <= 0)
        return;
#endif

    int index = move->RandomLong ? move->RandomLong(0, count - 1) : 0;
    if (index < 0 || index >= count || !available[index])
        return;

#ifndef CLIENT_DLL
    edict_t* player = INDEXENT(move->player_index + 1);
    if (!player || player->free)
        return;

    const char* sample = sounds[index];
    if (std::strncmp(sample, "sound/", 6) == 0)
        sample += 6;
    EMIT_SOUND_DYN(player, channel, sample,
                   1.0f, JUMPKIT_SOUND_ATTENUATION, 0, 100);
#else
    if (!move->PM_PlaySound)
        return;
    move->PM_PlaySound(channel, sounds[index],
                       1.0f, JUMPKIT_SOUND_ATTENUATION, 0, 100);
#endif
}

void PlayDoubleJumpSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_doubleJumpSounds, 3, JUMPKIT_SOUND_CHANNEL_BODY);
}

void PlayWallRunSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_wallRunSounds, 3, JUMPKIT_SOUND_CHANNEL_BODY);
}

void PlayRechargeSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_rechargeSounds, 3, JUMPKIT_SOUND_CHANNEL_ITEM);
}

void PlayWallLeaveSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_wallLeaveSounds, 4, JUMPKIT_SOUND_CHANNEL_BODY);
}

float FrameDelta(const playermove_s* move)
{
    // PM_Move invokes this hook before PM_PlayerMove initializes frametime.
    return move && move->cmd.msec > 0
        ? static_cast<float>(move->cmd.msec) * 0.001f
        : 0.0f;
}

float CurrentTimeSeconds(const playermove_s* move)
{
    // Xash3D SV_SetupPMove supplies playermove_s::time in milliseconds.
    return move ? move->time * 0.001f : 0.0f;
}

float Dot2D(const Vector& a, const Vector& b)
{
    return a.x * b.x + a.y * b.y;
}

float Length2D(const Vector& value)
{
    return std::sqrt(Dot2D(value, value));
}

Vector Normalize2D(Vector value)
{
    const float length = Length2D(value);
    if (length > 0.001f)
    {
        value.x /= length;
        value.y /= length;
    }
    value.z = 0.0f;
    return value;
}

bool IsValidWallNormal(const Vector& normal)
{
    return std::fabs(normal.z) <= JUMPKIT_WALL_NORMAL_Z_LIMIT &&
           Length2D(normal) > 0.5f;
}

pmtrace_t* TraceLine(playermove_s* move, const Vector& start, const Vector& end)
{
    if (!move || !move->PM_TraceLine)
        return nullptr;

    return move->PM_TraceLine(
        const_cast<float*>(&start.x),
        const_cast<float*>(&end.x),
        PM_TRACELINE_ANYVISIBLE,
        0, // point trace: player hull checks can start inside nearby wall geometry.
        -1);
}

bool FindNearbyWall(playermove_s* move, Vector& normal, float& distance)
{
    const Vector forward = Normalize2D(move->forward);
    const Vector right = Normalize2D(move->right);
    const float heights[] = { 12.0f, 28.0f, 44.0f };
    Vector directions[8] =
    {
        forward, right, forward * -1.0f, right * -1.0f,
        Normalize2D(forward + right),
        Normalize2D(forward - right),
        Normalize2D(forward * -1.0f + right),
        Normalize2D(forward * -1.0f - right)
    };

    float bestDistance = JUMPKIT_WALL_TRACE_DISTANCE + 1.0f;
    bool found = false;

    // Probe at several body heights so a ledge, step, or crouch-height trace
    // cannot make a valid vertical wall disappear for the whole player.
    for (float height : heights)
    {
        const Vector start = move->origin + Vector(0.0f, 0.0f, height);
        for (const Vector& direction : directions)
        {
            if (Length2D(direction) < 0.5f)
                continue;

            const Vector end = start + direction * JUMPKIT_WALL_TRACE_DISTANCE;
            pmtrace_t* trace = TraceLine(move, start, end);
            if (!trace || trace->allsolid || trace->startsolid ||
                trace->fraction >= 1.0f ||
                !IsValidWallNormal(trace->plane.normal))
            {
                continue;
            }

            const float hitDistance = trace->fraction * JUMPKIT_WALL_TRACE_DISTANCE;
            if (hitDistance >= bestDistance)
                continue;

            bestDistance = hitDistance;
            normal = Normalize2D(trace->plane.normal);
            distance = hitDistance;
            found = true;
        }
    }

    return found;
}

bool FindWallAlongNormal(playermove_s* move, Vector& normal, float& distance)
{
    const float heights[] = { 12.0f, 28.0f, 44.0f };
    float nearestDistance = JUMPKIT_WALL_TRACE_DISTANCE + 1.0f;
    bool found = false;

    for (float height : heights)
    {
        const Vector start = move->origin + Vector(0.0f, 0.0f, height);
        const Vector end = start - normal * JUMPKIT_WALL_TRACE_DISTANCE;
        pmtrace_t* trace = TraceLine(move, start, end);

        if (!trace || trace->allsolid || trace->startsolid ||
            trace->fraction >= 1.0f || !IsValidWallNormal(trace->plane.normal))
        {
            continue;
        }

        const float hitDistance = trace->fraction * JUMPKIT_WALL_TRACE_DISTANCE;
        if (hitDistance < nearestDistance)
        {
            nearestDistance = hitDistance;
            normal = Normalize2D(trace->plane.normal);
            found = true;
        }
    }

    if (found)
        distance = nearestDistance;
    return found;
}

bool IsGrounded(const playermove_s* move)
{
    return move->onground != -1;
}


bool JumpPressed(const playermove_s* move)
{
    return (move->cmd.buttons & IN_JUMP) != 0 &&
           (move->oldbuttons & IN_JUMP) == 0;
}

void ClearWallRun(playermove_s* move, float reentryDelay)
{
    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        // Remember the wall normal after detaching. This prevents the same
        // surface from immediately reacquiring the player.
        const Vector lastWallNormal = Normalize2D(move->vuser1);
        move->vuser2 = Vector(lastWallNormal.x, lastWallNormal.y, 1.0f);

        // Leaving the wall restores the airborne jump, but requires a fresh
        // release and press after the wallrun has actually ended.
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        move->iuser4 |= GUNMOD_JUMPKIT_AIRBORNE;
        move->iuser4 &= ~GUNMOD_JUMPKIT_JUMP_RELEASED;
        PlayWallLeaveSound(move);
    }
    move->iuser4 &= ~GUNMOD_JUMPKIT_WALLRUN;
    move->fuser4 = CurrentTimeSeconds(move) + reentryDelay;
    move->vuser1 = Vector(0.0f, 0.0f, 0.0f);
}
void StartWallRun(playermove_s* move, const Vector& wallNormal)
{
    PlayWallRunSound(move);
    const Vector normal = Normalize2D(wallNormal);
    move->iuser4 |= GUNMOD_JUMPKIT_WALLRUN;
    move->fuser1 = CurrentTimeSeconds(move);
    move->fuser2 = move->origin.z;
    move->vuser1 = normal;
    // vuser2 is reserved for the last detached wall normal (x/y) and
    // its validity flag (z), so re-entry can be blocked on that same wall.
    move->vuser3.x = CurrentTimeSeconds(move);
}

void ApplyWallRunAdhesion(playermove_s* move, float wallDistance)
{
    // The trace plane normal points from the wall toward the player.
    // Attraction is one-way: pull inward only when outside the target gap.
    // Never push the player outward merely because the trace is closer than
    // the nominal gap; the wall collision itself handles that constraint.
    const Vector normal = Normalize2D(move->vuser1);
    const float gapError = wallDistance - JUMPKIT_WALL_TARGET_DISTANCE;
    float acceleration = gapError > 0.0f
        ? -JUMPKIT_WALL_ADHESION_STIFFNESS * gapError
        : 0.0f;

    if (acceleration > JUMPKIT_WALL_ADHESION_MAX_ACCEL)
        acceleration = JUMPKIT_WALL_ADHESION_MAX_ACCEL;
    else if (acceleration < -JUMPKIT_WALL_ADHESION_MAX_ACCEL)
        acceleration = -JUMPKIT_WALL_ADHESION_MAX_ACCEL;

    const float frameTime = FrameDelta(move);
    move->velocity.x += normal.x * acceleration * frameTime;
    move->velocity.y += normal.y * acceleration * frameTime;
}

void ApplyWallSlideVerticalControl(playermove_s* move)
{
    // Vertical damping is deliberately isolated to Z. The horizontal
    // wall-normal component is controlled only by the inward adhesion force.
    // Exponential damping resists both upward and downward velocity without
    // abruptly snapping it to zero; it also counters gravity each frame.
    const float frameTime = FrameDelta(move);
    const float damping = std::exp(-JUMPKIT_WALL_VERTICAL_DAMPING * frameTime);
    move->velocity.z *= damping;
}

void ApplyWallRunViewTilt(playermove_s* move)
{
    float targetTilt = 0.0f;
    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        const Vector normal = Normalize2D(move->vuser1);
        // Positive roll lowers the right side of the view. The wall normal
        // points away from the surface, hence the negated side projection.
        targetTilt = -Dot2D(normal, Normalize2D(move->right)) * JUMPKIT_WALL_VIEW_TILT;
    }

    float currentTilt = move->vuser4.x;
    const float blend = FrameDelta(move) * JUMPKIT_WALL_VIEW_TILT_RESPONSE;
    const float fraction = blend < 1.0f ? blend : 1.0f;
    currentTilt += (targetTilt - currentTilt) * fraction;
    move->vuser4.x = currentTilt;

    // PM_CheckParameters rebuilds angles from cmd.viewangles every frame.
    // Apply the additive roll after PM_PlayerMove so it does not accumulate.
    move->angles.z += currentTilt;
}

void ApplyWallRunTimedExit(playermove_s* move)
{
    const Vector normal = Normalize2D(move->vuser1);
    move->velocity.x += normal.x * JUMPKIT_WALL_RUN_EXIT_OUTWARD_SPEED;
    move->velocity.y += normal.y * JUMPKIT_WALL_RUN_EXIT_OUTWARD_SPEED;
    ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
}

void ApplyWallRunCrouchExit(playermove_s* move)
{
    const Vector normal = Normalize2D(move->vuser1);
    Vector inputDirection(
        move->forward.x * move->cmd.forwardmove + move->right.x * move->cmd.sidemove,
        move->forward.y * move->cmd.forwardmove + move->right.y * move->cmd.sidemove,
        0.0f);

    Vector exitDirection = Normalize2D(inputDirection) + normal;
    if (Length2D(exitDirection) <= 0.001f)
        exitDirection = normal;
    else
        exitDirection = Normalize2D(exitDirection);

    move->velocity.x += exitDirection.x * JUMPKIT_WALL_CROUCH_EXIT_BOOST;
    move->velocity.y += exitDirection.y * JUMPKIT_WALL_CROUCH_EXIT_BOOST;
    ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
}

void ApplyWallRunTangentControl(playermove_s* move)
{
    // This runs after PM_PlayerMove has refreshed forward/right from the
    // current view angles. Project the user's actual wish direction onto
    // the wall tangent so forward/back and strafe can both run along it.
    const Vector normal = Normalize2D(move->vuser1);
    Vector wish(
        move->forward.x * move->cmd.forwardmove + move->right.x * move->cmd.sidemove,
        move->forward.y * move->cmd.forwardmove + move->right.y * move->cmd.sidemove,
        0.0f);

    const float intoNormal = Dot2D(wish, normal);
    wish.x -= normal.x * intoNormal;
    wish.y -= normal.y * intoNormal;
    const float wishSpeed = Length2D(wish);
    const float frameTime = FrameDelta(move);

    if (wishSpeed > 1.0f)
    {
        const Vector wishDirection = Normalize2D(wish);
        const float currentSpeed = Dot2D(move->velocity, wishDirection);
        const float targetSpeed = move->maxspeed * JUMPKIT_WALL_RUN_SPEED_SCALE;
        const float addSpeed = targetSpeed - currentSpeed;
        if (addSpeed > 0.0f)
        {
            const float acceleration = JUMPKIT_WALL_RUN_ACCEL * frameTime;
            const float applied = addSpeed < acceleration ? addSpeed : acceleration;
            move->velocity.x += wishDirection.x * applied;
            move->velocity.y += wishDirection.y * applied;
        }
    }
    else
    {
        // No directional input: retain momentum but bleed it off gradually.
        const Vector tangentVelocity(
            move->velocity.x - normal.x * Dot2D(move->velocity, normal),
            move->velocity.y - normal.y * Dot2D(move->velocity, normal),
            0.0f);
        const float speed = Length2D(tangentVelocity);
        const float drop = JUMPKIT_WALL_RUN_DRAG * frameTime;
        if (speed > 0.001f)
        {
            const float nextSpeed = speed > drop ? speed - drop : 0.0f;
            const float scale = nextSpeed / speed;
            move->velocity.x = normal.x * Dot2D(move->velocity, normal) + tangentVelocity.x * scale;
            move->velocity.y = normal.y * Dot2D(move->velocity, normal) + tangentVelocity.y * scale;
        }
    }
}

void ApplyDoubleJump(playermove_s* move)
{
    const bool jumpHeld = (move->cmd.buttons & IN_JUMP) != 0;

    if (IsGrounded(move))
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_DOUBLE_USED |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        return;
    }

    // Do not arm a second jump until a ground takeoff has been observed as
    // airborne. This prevents the first jump's press/release from leaking
    // across the ground-to-air transition.
    if (!(move->iuser4 & GUNMOD_JUMPKIT_AIRBORNE))
    {
        move->iuser4 |= GUNMOD_JUMPKIT_AIRBORNE;
        move->iuser4 &= ~GUNMOD_JUMPKIT_JUMP_RELEASED;
        return;
    }

    if (!jumpHeld)
    {
        move->iuser4 |= GUNMOD_JUMPKIT_JUMP_RELEASED;
        return;
    }

    if (JumpPressed(move) &&
        (move->iuser4 & GUNMOD_JUMPKIT_JUMP_RELEASED) &&
        !(move->iuser4 & GUNMOD_JUMPKIT_DOUBLE_USED) &&
        !(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
    {
        // Horizontal impulse is driven only by actual directional input.
        // With no movement input, a double jump remains purely vertical and
        // preserves the player's existing horizontal momentum unchanged.
        Vector jumpWish(
            move->forward.x * move->cmd.forwardmove + move->right.x * move->cmd.sidemove,
            move->forward.y * move->cmd.forwardmove + move->right.y * move->cmd.sidemove,
            0.0f);
        const float jumpWishSpeed = Length2D(jumpWish);
        if (jumpWishSpeed > 0.001f)
        {
            const Vector jumpDirection = Normalize2D(jumpWish);
            // Raise the velocity component along the requested direction to
            // the target speed, but never add more once that threshold is met.
            const float currentSpeed = Dot2D(move->velocity, jumpDirection);
            const float addSpeed = JUMPKIT_DOUBLE_JUMP_HORIZONTAL_SPEED - currentSpeed;
            if (addSpeed > 0.0f)
            {
                move->velocity.x += jumpDirection.x * addSpeed;
                move->velocity.y += jumpDirection.y * addSpeed;
            }
        }
        if (move->velocity.z < JUMPKIT_DOUBLE_JUMP_SPEED)
            move->velocity.z = JUMPKIT_DOUBLE_JUMP_SPEED;
        move->iuser4 |= GUNMOD_JUMPKIT_DOUBLE_USED;
        move->iuser4 &= ~GUNMOD_JUMPKIT_JUMP_RELEASED;
        PlayDoubleJumpSound(move);
        PlayRechargeSound(move);
    }
}
void ApplySlide(playermove_s* move)
{
    const bool duckHeld = (move->cmd.buttons & IN_DUCK) != 0;
    const float speed = Length2D(move->velocity);
    const bool sliding = (move->iuser4 & GUNMOD_JUMPKIT_SLIDING) != 0;

    // Sliding is a sustained crouch + momentum state, not a one-shot
    // crouch-press action. It can begin while already crouched and airborne.
    if (!sliding && duckHeld && speed > JUMPKIT_SLIDE_START_SPEED)
    {
        move->iuser4 |= GUNMOD_JUMPKIT_SLIDING;

        // Preserve the current travel direction and add a small entry burst.
        move->velocity.x *= JUMPKIT_SLIDE_SPEED_BOOST;
        move->velocity.y *= JUMPKIT_SLIDE_SPEED_BOOST;
    }

    if (!(move->iuser4 & GUNMOD_JUMPKIT_SLIDING))
        return;

    // Keep the state through airtime and landing. Only releasing crouch or
    // losing too much horizontal momentum ends the slide.
    if (!duckHeld || speed <= JUMPKIT_SLIDE_END_SPEED)
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_SLIDING;
        return;
    }

    // Ground friction only takes effect while grounded; leaving the ground
    // does not clear the slide flag, so it resumes on the next landing.
    move->friction = JUMPKIT_SLIDE_FRICTION;

    // Add a sustained forward impulse along the current travel direction.
    // This makes the slide build speed instead of merely preserving momentum.
    // The cap is based on the player's configured maxspeed, without reducing
    // momentum if an existing movement mode already exceeds that cap.
    if (IsGrounded(move))
    {
        const float currentSpeed = Length2D(move->velocity);
        const float configuredMax = move->maxspeed > 0.0f ? move->maxspeed : 250.0f;
        const float slideMaxSpeed = configuredMax * JUMPKIT_SLIDE_MAX_SPEED_SCALE;
        if (currentSpeed > 0.001f && currentSpeed < slideMaxSpeed)
        {
            const float frameTime = FrameDelta(move);
            const float acceleration = JUMPKIT_SLIDE_ACCELERATION * frameTime;
            const float appliedAcceleration =
                (slideMaxSpeed - currentSpeed) < acceleration
                    ? (slideMaxSpeed - currentSpeed)
                    : acceleration;
            move->velocity.x += (move->velocity.x / currentSpeed) * appliedAcceleration;
            move->velocity.y += (move->velocity.y / currentSpeed) * appliedAcceleration;
        }
    }
}
}

void GunmodJumpKit_PreMove(playermove_s* move)
{
    if (!move || !(move->iuser4 & GUNMOD_JUMPKIT_OWNED))
        return;

    // Sound playback is resolved by the client sound loader when each event
    // occurs. There is no separate preflight audit: COM_FileSize checks the
    // server filesystem and can incorrectly reject valid client-side assets.

    if (move->dead)
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_SLIDING |
                          GUNMOD_JUMPKIT_WALLRUN |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        return;
    }

    const float now = CurrentTimeSeconds(move);

    if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
        move->vuser3 = move->velocity;

    if (IsGrounded(move))
        move->iuser4 &= ~(GUNMOD_JUMPKIT_DOUBLE_USED |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);

    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        Vector normal = Normalize2D(move->vuser1);
        float wallDistance = 0.0f;
        const bool wallFound = FindWallAlongNormal(move, normal, wallDistance);
        if (wallFound)
        {
            move->vuser1 = normal;
            move->vuser3.x = now;
        }

        if (IsGrounded(move) || move->waterlevel >= 2 ||
            (!wallFound && now - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE))
        {
            ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
        }
        else if (now - move->fuser1 >= JUMPKIT_WALL_RUN_DURATION)
        {
            ApplyWallRunTimedExit(move);
        }
        else if ((move->cmd.buttons & IN_DUCK) != 0)
        {
            ApplyWallRunCrouchExit(move);
        }
        else if (JumpPressed(move))
        {
            move->velocity.x += normal.x * JUMPKIT_WALL_JUMP_OUTWARD;
            move->velocity.y += normal.y * JUMPKIT_WALL_JUMP_OUTWARD;
            if (move->velocity.z < JUMPKIT_WALL_JUMP_UPWARD)
                move->velocity.z = JUMPKIT_WALL_JUMP_UPWARD;
            move->iuser4 |= GUNMOD_JUMPKIT_DOUBLE_USED;
            ClearWallRun(move, 0.15f);
        }
        else
        {
            move->vuser1 = normal;
            if (wallFound)
                ApplyWallRunAdhesion(move, wallDistance);
        }
    }

    if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
    {
        ApplyDoubleJump(move);
        ApplySlide(move);
    }
}
void GunmodJumpKit_PostMove(playermove_s* move)
{
    if (!move || !(move->iuser4 & GUNMOD_JUMPKIT_OWNED))
        return;

    if (move->dead)
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_SLIDING |
                          GUNMOD_JUMPKIT_WALLRUN |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        move->vuser4.x = 0.0f;
        return;
    }

    // Also decay the lean when landing or when the wallrun ended in PreMove.
    ApplyWallRunViewTilt(move);

    if (IsGrounded(move))
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_DOUBLE_USED |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
            return;
    }

    // Keep the slide flag across frames. End it only when crouch is released
    // or horizontal momentum reaches the end threshold. Airborne frames
    // deliberately retain the slide state.
    if (move->iuser4 & GUNMOD_JUMPKIT_SLIDING)
    {
        const bool duckHeld = (move->cmd.buttons & IN_DUCK) != 0;
        const float slideSpeed = Length2D(move->velocity);
        if (!duckHeld || slideSpeed <= JUMPKIT_SLIDE_END_SPEED)
            move->iuser4 &= ~GUNMOD_JUMPKIT_SLIDING;
    }

    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        Vector normal = Normalize2D(move->vuser1);
        float wallDistance = 0.0f;
        const bool wallFound = FindWallAlongNormal(move, normal, wallDistance);
        if (wallFound)
        {
            move->vuser1 = normal;
            move->vuser3.x = CurrentTimeSeconds(move);
            ApplyWallSlideVerticalControl(move);
            ApplyWallRunTangentControl(move);
        }
        else if (CurrentTimeSeconds(move) - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE)
        {
            ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
        }
        return;
    }

    if (move->waterlevel >= 2 || CurrentTimeSeconds(move) < move->fuser4)
        return;

    // A detached wall remains locked out while it is still the nearby
    // surface. The lock clears only after that wall is no longer in range.
    if (move->vuser2.z > 0.5f)
    {
        Vector lockedNormal(move->vuser2.x, move->vuser2.y, 0.0f);
        float lockedDistance = 0.0f;
        if (FindWallAlongNormal(move, lockedNormal, lockedDistance))
            return;

        move->vuser2 = Vector(0.0f, 0.0f, 0.0f);
    }

    Vector wallNormal;
    float wallDistance = 0.0f;
    if (!FindNearbyWall(move, wallNormal, wallDistance))
        return;

    // Proximity is sufficient to acquire a wall; movement input is not
    // required because adhesion itself pulls the player onto the surface.
    StartWallRun(move, wallNormal);
}
