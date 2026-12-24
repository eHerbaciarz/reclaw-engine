#include "StackedCrateComponent.h"

#include "PositionComponent.h"
#include "../Actor.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"

#include <algorithm>

const char* StackedCrateComponent::g_Name = "StackedCrateComponent";

namespace
{
    // CLAW.EXE 0x434c30, 0x435990; the fall was checked in the running game
    const double CRATE_HEIGHT = 40.0;
    const double FALL_ACCELERATION = 2000.0;    // px/s^2
    const double MAX_FALL_SPEED = 500.0;        // px/s
    const double MIN_BOUNCE_SPEED = 200.0;      // px/s, slower landings stop
    const double BOUNCE = 0.5;
}

StackedCrateComponent::StackedCrateComponent()
    :
    m_StackId(0),
    m_Index(0),
    m_BottomY(0),
    m_IsBroken(false),
    m_IsFalling(false),
    m_SpeedY(0)
{ }

bool StackedCrateComponent::VInit(TiXmlElement* pData)
{
    ParseValueFromXmlElem(&m_StackId, pData->FirstChildElement("StackId"));
    ParseValueFromXmlElem(&m_Index, pData->FirstChildElement("Index"));
    ParseValueFromXmlElem(&m_BottomY, pData->FirstChildElement("BottomY"));
    return true;
}

void StackedCrateComponent::VPostInit()
{
    if (shared_ptr<HealthComponent> pHealth = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name)))
    {
        pHealth->AddObserver(this);
    }
}

double StackedCrateComponent::GetY() const
{
    return MakeStrongPtr(m_pOwner->GetComponent<PositionComponent>(PositionComponent::g_Name))->GetY();
}

std::vector<shared_ptr<StackedCrateComponent>> StackedCrateComponent::FindStack() const
{
    std::vector<shared_ptr<StackedCrateComponent>> stack;
    for (const auto& actor : g_pApp->GetGameLogic()->GetActorMap())
    {
        if (!actor.second) continue;
        shared_ptr<StackedCrateComponent> pCrate =
            MakeStrongPtr(actor.second->GetComponent<StackedCrateComponent>(StackedCrateComponent::g_Name));
        if (pCrate && IsSameStack(*pCrate)) stack.push_back(pCrate);
    }
    return stack;
}

void StackedCrateComponent::VOnHealthBelowZero(DamageType damageType, int sourceActorId)
{
    if (m_IsBroken) return;

    // (the ones above start to fall at once, while this one still plays its breaking)
    m_IsBroken = true;
    for (const shared_ptr<StackedCrateComponent>& pCrate : FindStack())
    {
        if (pCrate->m_Index > m_Index && !pCrate->m_IsBroken) pCrate->m_IsFalling = true;
    }
}

void StackedCrateComponent::VUpdate(uint32 msDiff)
{
    if (!m_IsFalling || m_IsBroken) return;

    // What it lands on: the next crate left below, or the bottom crate's place
    shared_ptr<StackedCrateComponent> pBelow;
    for (const shared_ptr<StackedCrateComponent>& pCrate : FindStack())
    {
        if (!pCrate->m_IsBroken && pCrate->m_Index < m_Index && (!pBelow || pCrate->m_Index > pBelow->m_Index)) pBelow = pCrate;
    }
    const double targetY = pBelow ? pBelow->GetY() - CRATE_HEIGHT : m_BottomY;
    const double targetSpeed = pBelow ? pBelow->m_SpeedY : 0.0;

    const double seconds = msDiff / 1000.0;
    m_SpeedY = std::min(m_SpeedY + FALL_ACCELERATION * seconds, MAX_FALL_SPEED);
    double y = GetY() + m_SpeedY * seconds;
    if (y >= targetY)
    {
        y = targetY;
        if (m_SpeedY - targetSpeed > MIN_BOUNCE_SPEED)
        {
            m_SpeedY = -m_SpeedY * BOUNCE;
        }
        else
        {
            m_SpeedY = targetSpeed;
            m_IsFalling = pBelow && pBelow->m_IsFalling;
        }
    }

    shared_ptr<PositionComponent> pPosition = MakeStrongPtr(m_pOwner->GetComponent<PositionComponent>(PositionComponent::g_Name));
    pPosition->SetY(y);
    g_pApp->GetGameLogic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(), pPosition->GetPosition());
}
