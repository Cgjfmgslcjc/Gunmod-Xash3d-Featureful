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
