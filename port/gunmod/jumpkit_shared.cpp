#include <cmath>
#include "pm_defs.h"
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
constexpr float JUMPKIT_WALL_TRACE_HEIGHT = 24.0f;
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

constexpr float JUMPKIT_WALL_MAX_DURATION = 0.0f;
constexpr float JUMPKIT_WALL_REENTRY_DELAY = 0.75f;
constexpr float JUMPKIT_WALL_CONTACT_GRACE = 0.12f;

constexpr float JUMPKIT_WALL_JUMP_OUTWARD = 220.0f;
constexpr float JUMPKIT_WALL_JUMP_UPWARD = 250.0f;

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
    move->iuser4 &= ~(GUNMOD_JUMPKIT_WALLRUN | GUNMOD_JUMPKIT_WALL_LOCKED |
                      GUNMOD_JUMPKIT_WALL_DESCENDING);
    move->fuser4 = move->time + reentryDelay;
    move->vuser1 = Vector(0.0f, 0.0f, 0.0f);
    move->vuser2 = Vector(0.0f, 0.0f, 0.0f);
}

void StartWallRun(playermove_s* move, const Vector& wallNormal)
{
    const Vector normal = Normalize2D(wallNormal);
    move->iuser4 &= ~(GUNMOD_JUMPKIT_WALL_DESCENDING | GUNMOD_JUMPKIT_WALL_LOCKED);
    move->iuser4 |= GUNMOD_JUMPKIT_WALLRUN;
    move->fuser1 = move->time;
    // fuser2 is the height target for the wallrun's vertical stabilizer.
    move->fuser2 = move->origin.z;
    move->vuser1 = normal;
    move->vuser2 = Vector(0.0f, 0.0f, 0.0f);
    // vuser3.x stores the last confirmed wall-contact time while wallrunning.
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
    // Reuse GoldSrc's own press-edge tracking. PM_Jump sets oldbuttons while
    // airborne and clears it after release, making the second tap deterministic.
    const bool jumpPressed = JumpPressed(move);

    if (IsGrounded(move))
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        return;
    }

    if (jumpPressed &&
        !(move->iuser4 & GUNMOD_JUMPKIT_DOUBLE_USED) &&
        !(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
    {
        // Only vertical velocity changes; GoldSrc's horizontal momentum is preserved.
        if (move->velocity.z < JUMPKIT_DOUBLE_JUMP_SPEED)
            move->velocity.z = JUMPKIT_DOUBLE_JUMP_SPEED;
        move->iuser4 |= GUNMOD_JUMPKIT_DOUBLE_USED;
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

    if (move->dead)
    {
        move->iuser4 &= ~(GUNMOD_JUMPKIT_SLIDING |
                          GUNMOD_JUMPKIT_WALLRUN |
                          GUNMOD_JUMPKIT_WALL_LOCKED |
                          GUNMOD_JUMPKIT_WALL_DESCENDING);
        return;
    }

    // Keep pre-physics velocity for wall-entry detection. During a wallrun,
    // vuser3.x is reserved for the last confirmed wall-contact timestamp.
    if (!(move->iuser4 & GUNMOD_JUMPKIT_WALLRUN))
        move->vuser3 = move->velocity;

    if (IsGrounded(move))
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        move->iuser4 &= ~(GUNMOD_JUMPKIT_WALLRUN | GUNMOD_JUMPKIT_WALL_LOCKED |
                          GUNMOD_JUMPKIT_WALL_DESCENDING);
    }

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
        else if (JumpPressed(move))
        {
            // Jump away from the wall while retaining the along-wall momentum.
            move->velocity.x += normal.x * JUMPKIT_WALL_JUMP_OUTWARD;
            move->velocity.y += normal.y * JUMPKIT_WALL_JUMP_OUTWARD;
            if (move->velocity.z < JUMPKIT_WALL_JUMP_UPWARD)
                move->velocity.z = JUMPKIT_WALL_JUMP_UPWARD;
            move->iuser4 |= GUNMOD_JUMPKIT_DOUBLE_USED;
            ClearWallRun(move, 0.15f);
        }
        else
        {
            // Keep the last valid wall normal for a brief missed trace frame.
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
                          GUNMOD_JUMPKIT_WALL_LOCKED);
        return;
    }

    if (IsGrounded(move))
    {
        move->iuser4 &= ~GUNMOD_JUMPKIT_DOUBLE_USED;
        move->iuser4 &= ~(GUNMOD_JUMPKIT_WALLRUN | GUNMOD_JUMPKIT_WALL_LOCKED |
                          GUNMOD_JUMPKIT_WALL_DESCENDING);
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
            ApplyWallRunAdhesion(move, wallDistance);
        }

        if (!wallFound && move->time - move->vuser3.x > JUMPKIT_WALL_CONTACT_GRACE)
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
