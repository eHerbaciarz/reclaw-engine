#include "BouncingGoodieComponent.h"

#include "../Actor.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../Physics/ClawPhysics.h"

#include <algorithm>
#include <cmath>

const char* BouncingGoodieComponent::g_Name = "BouncingGoodieComponent";

namespace
{
    // CLAW.EXE 0x40f620, 0x40f760, 0x4df490
    const int LANDINGS = 4;
    const double BOUNCE = 0.5;
    const double MAX_BOUNCE_SPEED = 500.0;
    const double MIN_SPEED = 1.0;
    // Rising goodie stopped faster than gravity alone could do it: it hit a ceiling
    const double MIN_CEILING_SPEED = 60.0;
}

BouncingGoodieComponent::BouncingGoodieComponent()
    :
    m_LastSpeedX(0),
    m_LastSpeedY(0),
    m_LandingCount(0)
{ }

void BouncingGoodieComponent::VUpdate(uint32 msDiff)
{
    if (m_LandingCount >= LANDINGS)
    {
        return;
    }

    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const Point velocity = pPhysics->VGetVelocity(m_pOwner->GetGUID());
    double speedX = velocity.x * METERS_TO_PIXELS;
    double speedY = velocity.y * METERS_TO_PIXELS;
    bool changed = false;

    // The physics drops slow bounces, the original does not
    if (fabs(m_LastSpeedX) > MIN_SPEED && fabs(speedX) < MIN_SPEED)
    {
        speedX = -m_LastSpeedX * BOUNCE;
        changed = true;
    }

    if (m_LastSpeedY > MIN_SPEED && speedY < MIN_SPEED)
    {
        ++m_LandingCount;
        Util::PlaySimpleSound("/GAME/SOUNDS/PUBOUNCE1.WAV");

        if (m_LandingCount >= LANDINGS)
        {
            speedX = 0;
            speedY = 0;
        }
        else
        {
            speedY = -std::min(std::max(-speedY, m_LastSpeedY * BOUNCE), MAX_BOUNCE_SPEED);
        }
        changed = true;
    }
    else if (m_LastSpeedY < -MIN_CEILING_SPEED && speedY >= 0)
    {
        speedY = -m_LastSpeedY;
        changed = true;
    }

    if (changed)
    {
        pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), Point(speedX / METERS_TO_PIXELS, speedY / METERS_TO_PIXELS));
    }

    m_LastSpeedX = speedX;
    m_LastSpeedY = speedY;
}
