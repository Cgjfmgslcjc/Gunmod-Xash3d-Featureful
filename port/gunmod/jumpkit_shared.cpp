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
        return;
    }

    if (IsGrounded(move))
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
            return;
    }

    if (move->iuser4 & GUNMOD_JUMPKIT_SLIDING)
        move->iuser4 &= ~GUNMOD_JUMPKIT_SLIDING;

    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        Vector normal = Normalize2D(move->vuser1);
        float wallDistance = 0.0f;
        const bool wallFound = FindWallAlongNormal(move, normal, wallDistance);
        if (wallFound)
        {
            move->vuser1 = normal;
            move->vuser3.x = move->time;
            ApplyWallRunTangentControl(move);
        }
        else if (move->time - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE)
        {
            ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
        }
        return;
    }

    if (move->waterlevel >= 2 || move->time < move->fuser4)
        return;

    Vector wallNormal;
    float wallDistance = 0.0f;
    if (!FindNearbyWall(move, wallNormal, wallDistance))
        return;

    const float horizontalSpeed = Length2D(move->velocity);
    const float inputSpeed = std::sqrt(
        move->cmd.forwardmove * move->cmd.forwardmove +
        move->cmd.sidemove * move->cmd.sidemove);
    const float incomingWallSpeed = Dot2D(move->vuser3, wallNormal);
    if (horizontalSpeed < 50.0f &&
        std::fabs(move->velocity.z) < 50.0f &&
        inputSpeed < 50.0f &&
        incomingWallSpeed > -50.0f)
    {
        return;
    }

    StartWallRun(move, wallNormal);
}
#include <cmath>
#include <string>
#include "pm_defs.h"
#include "pm_movevars.h"
#include "pm_shared.h"
#include "in_defs.h"
#include "jumpkit_shared.h"

namespace
{
constexpr float JUMPKIT_DOUBLE_JUMP_SPEED = 350.0f;
constexpr float JUMPKIT_SLIDE_MAXSPEED_RATIO = 0.70f;
constexpr float JUMPKIT_SLIDE_MIN_SPEED = 250.0f;
constexpr float JUMPKIT_SLIDE_FRICTION = 0.20f;
constexpr float JUMPKIT_SLIDE_SPEED_BOOST = 1.15f;

constexpr float JUMPKIT_WALL_TRACE_DISTANCE = 24.0f;
constexpr float JUMPKIT_WALL_NORMAL_Z_LIMIT = 0.25f;
constexpr float JUMPKIT_WALL_TARGET_DISTANCE = 16.0f;
constexpr float JUMPKIT_WALL_ADHESION_STIFFNESS = 500.0f;
constexpr float JUMPKIT_WALL_ADHESION_DAMPING = 45.0f;
constexpr float JUMPKIT_WALL_ADHESION_MAX_ACCEL = 1400.0f;
constexpr float JUMPKIT_WALL_HEIGHT_STIFFNESS = 24.0f;
constexpr float JUMPKIT_WALL_HEIGHT_DAMPING = 10.0f;
constexpr float JUMPKIT_WALL_HEIGHT_MAX_ACCEL = 1800.0f;
constexpr float JUMPKIT_WALL_RUN_ACCEL = 1100.0f;
constexpr float JUMPKIT_WALL_RUN_DRAG = 180.0f;
constexpr float JUMPKIT_WALL_RUN_SPEED_SCALE = 1.15f;
constexpr float JUMPKIT_WALL_RUN_DURATION = 1.75f;
constexpr float JUMPKIT_WALL_RUN_EXIT_OUTWARD_SPEED = 15.0f;
constexpr float JUMPKIT_WALL_CROUCH_EXIT_BOOST = 150.0f;
constexpr float JUMPKIT_WALL_CONTACT_GRACE = 0.20f;

constexpr float JUMPKIT_WALL_REENTRY_DELAY = 0.20f;

constexpr float JUMPKIT_WALL_JUMP_OUTWARD = 220.0f;
constexpr float JUMPKIT_WALL_JUMP_UPWARD = 250.0f;

constexpr int JUMPKIT_SOUND_CHANNEL_BODY = 4; // GoldSrc CHAN_BODY

bool IsGrounded(const playermove_s* move);
constexpr float JUMPKIT_SOUND_ATTENUATION = 0.8f;

static const char* const g_doubleJumpSounds[] =
{
    "tf2/jumpjet_dj_1.wav",
    "tf2/jumpjet_dj_2.wav",
    "tf2/jumpjet_dj_3.wav"
};
static const char* const g_wallRunSounds[] =
{
    "tf2/jumpjet_jumpstart_1.wav",
    "tf2/jumpjet_jumpstart_2.wav",
    "tf2/jumpjet_jumpstart_3.wav"
};
static const char* const g_rechargeSounds[] =
{
    "tf2/jumpjet_wallrunbody_1.wav",
    "tf2/jumpjet_wallrunbody_2.wav",
    "tf2/jumpjet_wallrunbody_3.wav"
};
static const char* const g_wallLeaveSounds[] =
{
    "tf2/jumpjet_chuff_1.wav",
    "tf2/jumpjet_chuff_2.wav",
    "tf2/jumpjet_chuff_3.wav",
    "tf2/jumpjet_chuff_4.wav"
};

static bool g_jumpKitSoundAuditDone = false;
static bool g_doubleJumpSoundAvailable[3] = { false, false, false };
static bool g_wallRunSoundAvailable[3] = { false, false, false };
static bool g_rechargeSoundAvailable[3] = { false, false, false };
static bool g_wallLeaveSoundAvailable[4] = { false, false, false, false };

void AuditSoundGroup(playermove_s* move, const char* const* sounds,
                     bool* available, int count)
{
    for (int i = 0; i < count; ++i)
    {
        available[i] = move->COM_FileSize && move->COM_FileSize((std::string("sound/") + sounds[i]).c_str()) > 0;
        if (!available[i] && move->Con_Printf)
            move->Con_Printf("Gunmod Jump Kit: missing sound: %s\n", sounds[i]);
    }
}

void AuditJumpKitSounds(playermove_s* move)
{
    if (g_jumpKitSoundAuditDone || !move)
        return;

    g_jumpKitSoundAuditDone = true;
    AuditSoundGroup(move, g_doubleJumpSounds, g_doubleJumpSoundAvailable, 3);
    AuditSoundGroup(move, g_wallRunSounds, g_wallRunSoundAvailable, 3);
    AuditSoundGroup(move, g_rechargeSounds, g_rechargeSoundAvailable, 3);
    AuditSoundGroup(move, g_wallLeaveSounds, g_wallLeaveSoundAvailable, 4);
}

void PlayRandomJumpKitSound(playermove_s* move, const char* const* sounds,
                            const bool* available, int count)
{
    if (!move || !move->runfuncs || !move->PM_PlaySound || count <= 0)
        return;

    int index = move->RandomLong ? move->RandomLong(0, count - 1) : 0;
    if (index < 0 || index >= count || !available[index])
        return;

    move->PM_PlaySound(JUMPKIT_SOUND_CHANNEL_BODY, sounds[index],
                       1.0f, JUMPKIT_SOUND_ATTENUATION, 0, 100);
}

void PlayDoubleJumpSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_doubleJumpSounds,
                           g_doubleJumpSoundAvailable, 3);
}

void PlayWallRunSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_wallRunSounds,
                           g_wallRunSoundAvailable, 3);
}

void PlayRechargeSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_rechargeSounds,
                           g_rechargeSoundAvailable, 3);
}

void PlayWallLeaveSound(playermove_s* move)
{
    PlayRandomJumpKitSound(move, g_wallLeaveSounds,
                           g_wallLeaveSoundAvailable, 4);
}

float FrameDelta(const playermove_s* move)
{
    // PM_Move invokes this hook before PM_PlayerMove initializes frametime.
    return move && move->cmd.msec > 0
        ? static_cast<float>(move->cmd.msec) * 0.001f
        : 0.0f;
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
        // Leaving the wall restores the airborne jump, but requires a fresh
        // release and press after the wallrun has actually ended.
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        move->iuser4 |= GUNMOD_JUMPKIT_AIRBORNE;
        move->iuser4 &= ~GUNMOD_JUMPKIT_JUMP_RELEASED;
        PlayWallLeaveSound(move);
    }
    move->iuser4 &= ~GUNMOD_JUMPKIT_WALLRUN;
    move->fuser4 = move->time + reentryDelay;
    move->vuser1 = Vector(0.0f, 0.0f, 0.0f);
    move->vuser2 = Vector(0.0f, 0.0f, 0.0f);
}
void StartWallRun(playermove_s* move, const Vector& wallNormal)
{
    PlayWallRunSound(move);
    const Vector normal = Normalize2D(wallNormal);
    move->iuser4 |= GUNMOD_JUMPKIT_WALLRUN;
    move->fuser1 = move->time;
    move->fuser2 = move->origin.z;
    move->vuser1 = normal;
    // vuser2.x marks whether height locking has begun; vuser2.y stores
    // the height captured at the 0.30-second transition.
    move->vuser2 = Vector(0.0f, 0.0f, 0.0f);
    move->vuser3.x = move->time;
}

void ApplyWallRunAdhesion(playermove_s* move, float wallDistance)
{
    const Vector normal = Normalize2D(move->vuser1);
    const float normalSpeed = Dot2D(move->velocity, normal);
    float acceleration =
        JUMPKIT_WALL_ADHESION_STIFFNESS *
            (JUMPKIT_WALL_TARGET_DISTANCE - wallDistance) -
        JUMPKIT_WALL_ADHESION_DAMPING * normalSpeed;

    if (acceleration > JUMPKIT_WALL_ADHESION_MAX_ACCEL)
        acceleration = JUMPKIT_WALL_ADHESION_MAX_ACCEL;
    else if (acceleration < -JUMPKIT_WALL_ADHESION_MAX_ACCEL)
        acceleration = -JUMPKIT_WALL_ADHESION_MAX_ACCEL;

    const float frameTime = FrameDelta(move);
    move->velocity.x += normal.x * acceleration * frameTime;
    move->velocity.y += normal.y * acceleration * frameTime;
}

void ApplyWallRunVerticalStabilizer(playermove_s* move)
{
    const float frameTime = FrameDelta(move);
    if (frameTime <= 0.0f)
        return;

    // PM_PlayerMove applies half of gravity before movement and half after it.
    // Add the full counter-acceleration here, then a PD correction keeps the
    // player close to the height where the wallrun began.
    const float gravityScale = move->gravity != 0.0f ? move->gravity : 1.0f;
    const float worldGravity = move->movevars
        ? move->movevars->gravity * gravityScale
        : 800.0f * gravityScale;
    float acceleration = worldGravity +
        (move->fuser2 - move->origin.z) * JUMPKIT_WALL_HEIGHT_STIFFNESS -
        move->velocity.z * JUMPKIT_WALL_HEIGHT_DAMPING;

    if (acceleration > JUMPKIT_WALL_HEIGHT_MAX_ACCEL)
        acceleration = JUMPKIT_WALL_HEIGHT_MAX_ACCEL;
    else if (acceleration < -JUMPKIT_WALL_HEIGHT_MAX_ACCEL)
        acceleration = -JUMPKIT_WALL_HEIGHT_MAX_ACCEL;

    move->velocity.z += acceleration * frameTime;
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
    const bool grounded = IsGrounded(move);
    const bool duckHeld = (move->cmd.buttons & IN_DUCK) != 0;
    const float speed = Length2D(move->velocity);

    const float slideTriggerSpeed = move->maxspeed > 0.0f
        ? move->maxspeed * JUMPKIT_SLIDE_MAXSPEED_RATIO
        : JUMPKIT_SLIDE_MIN_SPEED;
    const bool duckPressed = duckHeld && !(move->oldbuttons & IN_DUCK);

    if (!(move->iuser4 & GUNMOD_JUMPKIT_SLIDING) &&
        grounded && duckHeld && duckPressed &&
        speed >= slideTriggerSpeed)
    {
        move->iuser4 |= GUNMOD_JUMPKIT_SLIDING;

        // Give the slide a noticeable initial burst without changing its direction.
        move->velocity.x *= JUMPKIT_SLIDE_SPEED_BOOST;
        move->velocity.y *= JUMPKIT_SLIDE_SPEED_BOOST;
    }

    if (!(move->iuser4 & GUNMOD_JUMPKIT_SLIDING))
        return;

    if (!grounded || !duckHeld || speed < 80.0f)
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_SLIDING;
        return;
    }

    // Reduce ground friction instead of assigning a slide speed.
    move->friction = JUMPKIT_SLIDE_FRICTION;
}
}

void GunmodJumpKit_PreMove(playermove_s* move)
{
    if (!move || !(move->iuser4 & GUNMOD_JUMPKIT_OWNED))
        return;

    AuditJumpKitSounds(move);

    if (move->dead)
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_SLIDING |
                          GUNMOD_JUMPKIT_WALLRUN |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        return;
    }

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
            move->vuser3.x = move->time;
        }

        if (IsGrounded(move) || move->waterlevel >= 2 ||
            (!wallFound && move->time - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE))
        {
            ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
        }
        else if (move->time - move->fuser1 >= JUMPKIT_WALL_RUN_DURATION)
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
            ApplyWallRunVerticalStabilizer(move);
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
        return;
    }

    if (IsGrounded(move))
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_DOUBLE_USED |
                          GUNMOD_JUMPKIT_AIRBORNE |
                          GUNMOD_JUMPKIT_JUMP_RELEASED);
        if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
            return;
    }

    if (move->iuser4 & GUNMOD_JUMPKIT_SLIDING)
        move->iuser4 &= ~GUNMOD_JUMPKIT_SLIDING;

    if (move->iuser4 & GUNMOD_JUMPKIT_WALLRUN)
    {
        Vector normal = Normalize2D(move->vuser1);
        float wallDistance = 0.0f;
        const bool wallFound = FindWallAlongNormal(move, normal, wallDistance);
        if (wallFound)
        {
            move->vuser1 = normal;
            move->vuser3.x = move->time;
            if (move->time - move->fuser1 < JUMPKIT_WALL_RUN_DURATION)
                ApplyWallRunTangentControl(move);
        }
        else if (move->time - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE)
        {
            ClearWallRun(move, JUMPKIT_WALL_REENTRY_DELAY);
        }
        return;
    }

    if (move->waterlevel >= 2 || move->time < move->fuser4)
        return;

    Vector wallNormal;
    float wallDistance = 0.0f;
    if (!FindNearbyWall(move, wallNormal, wallDistance))
        return;

    const float horizontalSpeed = Length2D(move->velocity);
    const float inputSpeed = std::sqrt(
        move->cmd.forwardmove * move->cmd.forwardmove +
        move->cmd.sidemove * move->cmd.sidemove);
    const float incomingWallSpeed = Dot2D(move->vuser3, wallNormal);
    if (horizontalSpeed < 50.0f &&
        std::fabs(move->velocity.z) < 50.0f &&
        inputSpeed < 50.0f &&
        incomingWallSpeed > -50.0f)
    {
        return;
    }

    StartWallRun(move, wallNormal);
}
