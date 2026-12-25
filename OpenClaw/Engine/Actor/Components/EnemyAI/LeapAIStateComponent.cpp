#include "LeapAIStateComponent.h"
#include "../PhysicsComponent.h"
#include "EnemyAIComponent.h"
#include "../../Actor.h"
#include "../AnimationComponent.h"
#include "../PositionComponent.h"
#include "../RenderComponent.h"
#include "../ControllableComponent.h"
#include "../ControllerComponents/HealthComponent.h"
#include "../../ActorTemplates.h"
#include "../../../Util/Util.h"

#include "../../../GameApp/BaseGameLogic.h"
#include "../../../GameApp/BaseGameApp.h"
#include "../../../Events/EventMgr.h"
#include "../../../Events/Events.h"

const char* LeapAIStateComponent::g_Name = "LeapAIStateComponent";

namespace
{
    const double kGravity = 2000.0;     // CLAW.EXE objects (0x4082e0)
}

LeapAIStateComponent::LeapAIStateComponent()
    :
    BaseEnemyAIStateComponent("LeapState"),
    m_MinDistance(20),
    m_MaxDistance(20),
    m_Chance(15),
    m_CheckEveryMs(500),
    m_CooldownMs(2000),
    m_CheckMs(0),
    m_CooldownLeftMs(0),
    m_bWantLeap(false),
    m_PlannedX(0.0),
    m_Vx(0), m_Vy(0), m_Duration(0), m_Time(0), m_TargetX(0)
{
}

bool LeapAIStateComponent::VDelegateInit(TiXmlElement* pData)
{
    ParseValueFromXmlElem(&m_Mode, pData->FirstChildElement("Mode"));
    ParseValueFromXmlElem(&m_Animation, pData->FirstChildElement("Animation"));
    ParseValueFromXmlElem(&m_Sound, pData->FirstChildElement("Sound"));
    ParseValueFromXmlElem(&m_MinDistance, pData->FirstChildElement("MinDistance"));
    ParseValueFromXmlElem(&m_MaxDistance, pData->FirstChildElement("MaxDistance"));
    ParseValueFromXmlElem(&m_Chance, pData->FirstChildElement("Chance"));
    ParseValueFromXmlElem(&m_CheckEveryMs, pData->FirstChildElement("CheckEveryMs"));
    ParseValueFromXmlElem(&m_CooldownMs, pData->FirstChildElement("CooldownMs"));
    ParseValueFromXmlElem(&m_ClawMinRange, pData->FirstChildElement("ClawMinRange"));
    ParseValueFromXmlElem(&m_ClawMaxRange, pData->FirstChildElement("ClawMaxRange"));
    ParseValueFromXmlElem(&m_OnClawAttack, pData->FirstChildElement("OnClawAttack"));
    ParseValueFromXmlElem(&m_ContactDamage, pData->FirstChildElement("ContactDamage"));
    ParseValueFromXmlElem(&m_NeedClawOnGround, pData->FirstChildElement("ClawOnGround"));
    ParseValueFromXmlElem(&m_TargetOnFloor, pData->FirstChildElement("TargetOnFloor"));
    ParseValueFromXmlElem(&m_RestMinMs, pData->FirstChildElement("RestMinMs"));
    ParseValueFromXmlElem(&m_RestMaxMs, pData->FirstChildElement("RestMaxMs"));
    ParseValueFromXmlElem(&m_ChanceStep, pData->FirstChildElement("ChanceStep"));
    for (TiXmlElement* p = pData->FirstChildElement("SpeechSound"); p; p = p->NextSiblingElement("SpeechSound"))
    {
        if (p->GetText()) m_SpeechSounds.push_back(p->GetText());
    }
    if (m_MaxDistance < m_MinDistance) m_MaxDistance = m_MinDistance;
    return true;
}

bool LeapAIStateComponent::FindTarget(double& outX)
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return false;
    }
    if (auto pCtrl = MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)))
    {
        if (pCtrl->IsDying()) return false;
    }
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    if (fabs(claw.y - me.y) > 50 || fabs(claw.x - me.x) > m_ClawMaxRange || (!m_AnyRange && fabs(claw.x - me.x) < m_ClawMinRange))
    {
        return false;
    }
    const double side = claw.x < me.x ? -1.0 : 1.0;     // where Claw is, seen from the boss
    const int d = m_MinDistance + (m_MaxDistance > m_MinDistance ? rand() % (m_MaxDistance - m_MinDistance + 1) : 0);
    double x;
    if (m_Mode == "Over")
    {
        // CLAW.EXE (Raux, 0x481ba0): over a Claw who stands on the ground,
        // landing 20 px past him, inside the boss's own range
        auto pClawPhysics = pClaw->GetPhysicsComponent();
        if (m_NeedClawOnGround && pClawPhysics && (!pClawPhysics->IsOnGround() || pClawPhysics->IsInAir()))
        {
            return false;
        }
        x = claw.x + side * d;
    }
    else if (m_Mode == "Back")
    {
        x = me.x - side * d;
    }
    else
    {
        // "Away": d px from Claw, on the boss's side
        x = claw.x - side * d;
    }
    if (m_TargetOnFloor || m_Mode == "Back")
    {
        // CLAW.EXE (Katherine, 0x456550): any spot with floor under it (tile 0x421ad0) -
        // not her patrol path, which ReClaw keeps 35 px off the walls
        RaycastResult down = g_pApp->GetGameLogic()->VGetGamePhysics()->VRayCast(
            Point(x, me.y - 20), Point(x, me.y + 60), CollisionFlag_Solid | CollisionFlag_Ground);
        if (!down.foundIntersection)
        {
            return false;
        }
    }
    // stays on the boss's own floor (its patrol path)
    auto pPatrol = m_TargetOnFloor ? nullptr : MakeStrongPtr(m_pOwner->GetComponent<PatrolEnemyAIStateComponent>(PatrolEnemyAIStateComponent::g_Name));
    if (pPatrol)
    {
        int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
        if (m_Mode == "Over" && pPatrol->GetPresetLeftBorder() > 0 && pPatrol->GetPresetLeftBorder() < pPatrol->GetPresetRightBorder())
        {
            // LaRaux: the same 10 px back, but never past the floor the patrol path was cut to
            l = std::max(l - 10, pPatrol->GetPresetLeftBorder());
            r = std::min(r + 10, pPatrol->GetPresetRightBorder());
        }
        if (m_Mode == "Back" && pPatrol->GetPresetLeftBorder() > 0 && pPatrol->GetPresetLeftBorder() < pPatrol->GetPresetRightBorder())
        {
            // 0x44fe20 goes by the level's own MinX / MaxX (the patrol path is 10 px shorter at each end)
            l = pPatrol->GetPresetLeftBorder();
            r = pPatrol->GetPresetRightBorder();
        }
        if (l < r && (x < l || x > r))
        {
            // a shorter flip that still keeps the minimum distance
            const double clamped = std::max((double)l, std::min((double)r, x));
            if (m_Mode != "Away" || fabs(clamped - claw.x) < m_MinDistance)
            {
                return false;
            }
            x = clamped;
        }
    }
    // no wall in the way
    RaycastResult ray = g_pApp->GetGameLogic()->VGetGamePhysics()->VRayCast(
        Point(me.x, me.y - 20), Point(x, me.y - 20), CollisionFlag_Solid);
    if (ray.foundIntersection)
    {
        return false;
    }
    outX = x;
    return fabs(x - me.x) > (m_Mode == "Over" ? 10.0 : 60.0);
}

bool LeapAIStateComponent::VCanEnter()
{
    return m_IsActive || (m_bWantLeap && !m_pEnemyAIComponent->IsDead());
}

void LeapAIStateComponent::Rest()
{
    if (m_RestMaxMs > 0)
    {
        m_pEnemyAIComponent->SetAttackPause(Util::GetRandomNumber(m_RestMinMs, m_RestMaxMs));
    }
}

void LeapAIStateComponent::UpdateJumpBack(int msDiff)
{
    BaseEnemyAIStateComponent* pCurrent = m_pEnemyAIComponent->GetCurrentState();
    const bool hurt = pCurrent && pCurrent->VGetStateType() == EnemyAIState_TakingDamage;
    if (hurt && !m_bWasHurt) Rest();
    m_bWasHurt = hurt;
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    if (!pCurrent || !pCtrl || m_Chance <= 0 || m_CooldownLeftMs > 0 || m_pEnemyAIComponent->IsDead() || !pCtrl->IsMeleeAttacking())
    {
        return;
    }
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    if (fabs(claw.x - me.x) > m_ClawMaxRange || fabs(claw.y - me.y) > 40 ||
        (pCtrl->GetFacing() == Direction_Right) != (me.x > claw.x) || rand() % 100 >= m_Chance)
    {
        return;
    }

    // CLAW.EXE uses the try up in the middle of its own blow too, only without the jump
    m_Chance -= m_ChanceStep;
    m_CooldownLeftMs = 500;
    if (!m_SpeechSounds.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(100, m_SpeechSounds);
    auto pAttack = dynamic_cast<BaseAttackAIStateComponent*>(pCurrent);
    const bool free = pAttack ? pAttack->IsBeforeAttack() : pCurrent->VGetStateType() == EnemyAIState_Patrolling;
    double x;
    if (free && FindTarget(x))
    {
        m_PlannedX = x;
        m_bWantLeap = true;
        m_pEnemyAIComponent->EnterBestState(true);
        m_bWantLeap = false;
    }
}

void LeapAIStateComponent::VUpdate(uint32 msDiff)
{
    if (!m_IsActive)
    {
        m_CooldownLeftMs = std::max(0, m_CooldownLeftMs - (int)msDiff);
        if (m_Mode == "Back")
        {
            UpdateJumpBack((int)msDiff);
            return;
        }
        BaseEnemyAIStateComponent* pCurrent = m_pEnemyAIComponent->GetCurrentState();
        if (!pCurrent || m_CooldownLeftMs > 0 || m_pEnemyAIComponent->IsDead() ||
            (pCurrent->VGetStateType() != EnemyAIState_Patrolling &&
             pCurrent->VGetStateType() != EnemyAIState_MeleeAttacking))
        {
            m_CheckMs = 0;
            return;
        }
        bool roll;
        if (m_OnClawAttack)
        {
            // a new blow by Claw, facing the boss
            bool attacking = false;
            StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
            auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
            if (pCtrl && pCtrl->IsMeleeAttacking())
            {
                const bool bossRight = m_pPositionComponent->GetX() > pClaw->GetPositionComponent()->GetX();
                attacking = (pCtrl->GetFacing() == Direction_Right) == bossRight;
            }
            roll = attacking && !m_ClawWasAttacking;
            m_ClawWasAttacking = attacking;
        }
        else
        {
            if ((m_CheckMs += msDiff) < m_CheckEveryMs)
            {
                return;
            }
            m_CheckMs = 0;
            roll = true;
        }
        double x;
        if (roll && rand() % 100 < m_Chance && FindTarget(x))
        {
            m_PlannedX = x;
            m_bWantLeap = true;
            m_pEnemyAIComponent->EnterBestState(true);
            m_bWantLeap = false;
        }
        return;
    }

    // flying on the parabola (set every step; the body does not collide meanwhile)
    m_Time = std::min(m_Duration, m_Time + msDiff / 1000.0);
    Point pos(m_Start.x + m_Vx * m_Time, m_Start.y + m_Vy * m_Time + 0.5 * kGravity * m_Time * m_Time);
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    pPhysics->VSetPosition(m_pOwner->GetGUID(), pos);
    pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));
    if (m_ContactDamage > 0 && !m_ContactHit && m_Time > 0.5 * m_Duration)
    {
        // on the way down (CLAW.EXE: Claw hit at LaRaux's frames 804-806, ~30 px apart)
        StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
        if (pClaw && fabs(pClaw->GetPositionComponent()->GetX() - pos.x) < 40.0 &&
            fabs(pClaw->GetPositionComponent()->GetY() - pos.y) < 70.0)
        {
            m_ContactHit = true;
            const bool right = pClaw->GetPositionComponent()->GetX() > pos.x;
            ActorTemplates::CreateAreaDamage(pClaw->GetPositionComponent()->GetPosition(), Point(20, 40),
                m_ContactDamage, CollisionFlag_EnemyAIAttack, "Rectangle", DamageType_MeleeAttack,
                right ? Direction_Right : Direction_Left, m_pOwner->GetGUID());
        }
    }
    if (m_Time >= m_Duration)
    {
        pPhysics->VSetPosition(m_pOwner->GetGUID(), Point(m_TargetX, m_Start.y));
        m_CooldownLeftMs = m_CooldownMs;
        Rest();
        m_IsActive = false;      // let the best state take over again
        m_pEnemyAIComponent->EnterBestState(true);
    }
}

void LeapAIStateComponent::VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState)
{
    m_IsActive = true;
    m_ContactHit = false;
    m_Start = m_pPositionComponent->GetPosition();
    m_TargetX = m_PlannedX;
    // lowest launch speed for the distance (as 0x481ba0 / 0x43e2e0)
    const double dx = m_TargetX - m_Start.x;
    const double dist = fabs(dx);
    const double v2 = kGravity * dist;
    const double t2 = 2.0 * v2 / (kGravity * kGravity);
    m_Duration = sqrt(std::max(0.01, t2));
    m_Vx = dx / m_Duration;
    m_Vy = -0.5 * kGravity * m_Duration;
    m_Time = 0.0;

    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (pClaw)
    {
        // faces Claw when landing (Over) / while flipping (Away)
        const double clawX = pClaw->GetPositionComponent()->GetX();
        const bool faceRight = (m_Mode == "Over") ? (m_TargetX < clawX) : (clawX > m_Start.x);
        m_pRenderComponent->SetMirrored(faceRight);
    }
    if (!m_Animation.empty())
    {
        m_pAnimationComponent->SetAnimation(m_Animation);
    }
    if (!m_Sound.empty())
    {
        SoundInfo sound(m_Sound);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Request_Play_Sound(sound)));
    }
}

void LeapAIStateComponent::VOnStateLeave(BaseEnemyAIStateComponent* pNextState)
{
    if (m_IsActive)
    {
        // interrupted (hit, fight over): land where it is now
        m_CooldownLeftMs = m_CooldownMs;
        if (m_Mode == "Over" && !m_pEnemyAIComponent->IsDead())
        {
            // LaRaux or Katherine hit in the middle of the leap: down to the floor left, as after
            // the other jumps (RauxMovesAIStateComponent::VOnStateLeave)
            g_pApp->GetGameLogic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(),
                Point(m_pPositionComponent->GetX(), m_Start.y));
        }
    }
    m_IsActive = false;
}

//=====================================================================================================================
// StepAIStateComponent
//=====================================================================================================================

const char* StepAIStateComponent::g_Name = "StepAIStateComponent";

StepAIStateComponent::StepAIStateComponent()
    : BaseEnemyAIStateComponent("StepState")
{
}

bool StepAIStateComponent::VDelegateInit(TiXmlElement* pData)
{
    ParseValueFromXmlElem(&m_Animation, pData->FirstChildElement("Animation"));
    ParseValueFromXmlElem(&m_NearRange, pData->FirstChildElement("NearRange"));
    ParseValueFromXmlElem(&m_BackChance, pData->FirstChildElement("BackChance"));
    ParseValueFromXmlElem(&m_BackMin, pData->FirstChildElement("BackMin"));
    ParseValueFromXmlElem(&m_BackMax, pData->FirstChildElement("BackMax"));
    ParseValueFromXmlElem(&m_MidRange, pData->FirstChildElement("MidRange"));
    ParseValueFromXmlElem(&m_AheadChance, pData->FirstChildElement("AheadChance"));
    ParseValueFromXmlElem(&m_AheadMin, pData->FirstChildElement("AheadMin"));
    ParseValueFromXmlElem(&m_AheadMax, pData->FirstChildElement("AheadMax"));
    ParseValueFromXmlElem(&m_Speed, pData->FirstChildElement("Speed"));
    ParseValueFromXmlElem(&m_CheckEveryMs, pData->FirstChildElement("CheckEveryMs"));
    return true;
}

bool StepAIStateComponent::Plan()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return false;
    }
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    const double dx = fabs(claw.x - me.x);
    if (fabs(claw.y - me.y) > 50 || dx > m_MidRange)
    {
        return false;
    }
    const double toward = claw.x < me.x ? -1.0 : 1.0;
    const int roll = rand() % 100;
    double move;
    if (dx <= m_NearRange)
    {
        if (roll >= m_BackChance) return false;
        move = -toward * (m_BackMin + rand() % (std::max(0, m_BackMax - m_BackMin) + 1));
    }
    else
    {
        if (roll >= m_AheadChance) return false;
        move = toward * (m_AheadMin + rand() % (std::max(0, m_AheadMax - m_AheadMin) + 1));
    }
    double x = me.x + move;
    // inside its own patrol range, and floor under the spot (0x421ad0)
    if (auto pPatrol = MakeStrongPtr(m_pOwner->GetComponent<PatrolEnemyAIStateComponent>(PatrolEnemyAIStateComponent::g_Name)))
    {
        const int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
        if (l < r && (x < l || x > r)) return false;
    }
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    if (pPhysics->VRayCast(Point(me.x, me.y - 20), Point(x, me.y - 20), CollisionFlag_Solid).foundIntersection) return false;
    if (!pPhysics->VRayCast(Point(x, me.y), Point(x, me.y + 120), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection) return false;
    m_TargetX = x;
    m_Dir = move < 0 ? -1.0 : 1.0;
    m_FaceRight = toward > 0;
    return true;
}

void StepAIStateComponent::VUpdate(uint32 msDiff)
{
    if (!m_IsActive)
    {
        BaseEnemyAIStateComponent* pCurrent = m_pEnemyAIComponent->GetCurrentState();
        if (!pCurrent || m_pEnemyAIComponent->IsDead() ||
            (pCurrent->VGetStateType() != EnemyAIState_Patrolling &&
             pCurrent->VGetStateType() != EnemyAIState_MeleeAttacking))
        {
            m_CheckMs = 0;
            return;
        }
        if ((m_CheckMs += msDiff) < m_CheckEveryMs)
        {
            return;
        }
        m_CheckMs = 0;
        if (Plan())
        {
            m_bWant = true;
            m_pEnemyAIComponent->EnterBestState(true);
            m_bWant = false;
        }
        return;
    }

    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    Point vel = pPhysics->VGetVelocity(m_pOwner->GetGUID());
    pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), Point(m_Dir * m_Speed / 75.0, vel.y));
    m_pRenderComponent->SetMirrored(m_FaceRight);
    m_TimeLeft -= (int)msDiff;
    const double x = m_pPositionComponent->GetX();
    if ((m_Dir > 0 && x >= m_TargetX) || (m_Dir < 0 && x <= m_TargetX) || m_TimeLeft <= 0)
    {
        pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, vel.y));
        m_IsActive = false;
        m_pEnemyAIComponent->EnterBestState(true);
    }
}

void StepAIStateComponent::VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState)
{
    m_IsActive = true;
    const double dist = fabs(m_TargetX - m_pPositionComponent->GetX());
    m_TimeLeft = (int)(dist / m_Speed * 1000.0) + 300;
    m_pRenderComponent->SetMirrored(m_FaceRight);
    if (!m_Animation.empty())
    {
        m_pAnimationComponent->SetAnimation(m_Animation);
    }
}

void StepAIStateComponent::VOnStateLeave(BaseEnemyAIStateComponent* pNextState)
{
    if (m_IsActive)
    {
        g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));
    }
    m_IsActive = false;
}

bool LeapAIStateComponent::Request(bool anyRange)
{
    if (m_IsActive || m_CooldownLeftMs > 0 || m_pEnemyAIComponent->IsDead())
    {
        return false;
    }
    double x;
    m_AnyRange = anyRange;
    const bool found = FindTarget(x);
    m_AnyRange = false;
    if (!found)
    {
        return false;
    }
    m_PlannedX = x;
    m_bWantLeap = true;
    const bool entered = m_pEnemyAIComponent->EnterBestState(true);
    m_bWantLeap = false;
    return entered && m_IsActive;
}

//=====================================================================================================================
// RauxMovesAIStateComponent
//=====================================================================================================================

const char* RauxMovesAIStateComponent::g_Name = "RauxMovesAIStateComponent";

RauxMovesAIStateComponent::RauxMovesAIStateComponent()
    : BaseEnemyAIStateComponent("RauxMovesState")
{
}

bool RauxMovesAIStateComponent::VCanEnter()
{
    return m_Enabled && !m_pEnemyAIComponent->IsDead();
}

namespace { const double kRauxGravity = 2000.0; }

bool RauxMovesAIStateComponent::VDelegateInit(TiXmlElement* pData)
{
    ParseValueFromXmlElem(&m_Near, pData->FirstChildElement("NearRange"));
    ParseValueFromXmlElem(&m_Mid, pData->FirstChildElement("MidRange"));
    ParseValueFromXmlElem(&m_Far, pData->FirstChildElement("FarRange"));
    ParseValueFromXmlElem(&m_Level, pData->FirstChildElement("LevelRange"));
    ParseValueFromXmlElem(&m_AdvanceSpeed, pData->FirstChildElement("AdvanceSpeed"));
    ParseValueFromXmlElem(&m_FastAdvanceSpeed, pData->FirstChildElement("FastAdvanceSpeed"));
    ParseValueFromXmlElem(&m_StepSpeed, pData->FirstChildElement("StepSpeed"));
    ParseValueFromXmlElem(&m_StrikeChance, pData->FirstChildElement("StrikeChance"));
    ParseValueFromXmlElem(&m_AheadMin, pData->FirstChildElement("AheadMin"));
    ParseValueFromXmlElem(&m_AheadMax, pData->FirstChildElement("AheadMax"));
    ParseValueFromXmlElem(&m_BackMin, pData->FirstChildElement("BackMin"));
    ParseValueFromXmlElem(&m_BackMax, pData->FirstChildElement("BackMax"));
    ParseValueFromXmlElem(&m_StrikeAnim, pData->FirstChildElement("StrikeAnimation"));
    ParseValueFromXmlElem(&m_AdvanceAnim, pData->FirstChildElement("AdvanceAnimation"));
    ParseValueFromXmlElem(&m_FastAdvanceAnim, pData->FirstChildElement("FastAdvanceAnimation"));
    ParseValueFromXmlElem(&m_PauseAnim, pData->FirstChildElement("PauseAnimation"));
    ParseValueFromXmlElem(&m_StrikeFrame, pData->FirstChildElement("StrikeFrame"));
    ParseValueFromXmlElem(&m_Damage, pData->FirstChildElement("Damage"));
    if (TiXmlElement* pElem = pData->FirstChildElement("AttackOffset"))
    {
        pElem->Attribute("x", &m_AttackOffset.x);
        pElem->Attribute("y", &m_AttackOffset.y);
    }
    if (TiXmlElement* pElem = pData->FirstChildElement("AttackSize"))
    {
        pElem->Attribute("width", &m_AttackSize.x);
        pElem->Attribute("height", &m_AttackSize.y);
    }
    ParseValueFromXmlElem(&m_Zone1Level, pData->FirstChildElement("Zone1LevelRange"));
    ParseValueFromXmlElem(&m_ZoneFar, pData->FirstChildElement("Zone0Range"));
    ParseValueFromXmlElem(&m_ZonePad, pData->FirstChildElement("ZoneRangePad"));
    ParseValueFromXmlElem(&m_Enabled, pData->FirstChildElement("Enabled"));
    std::string homeMode;
    ParseValueFromXmlElem(&homeMode, pData->FirstChildElement("HomeMode"));
    m_Soldier = homeMode == "Soldier";
    m_Katherine = homeMode == "Katherine";
    m_Wolvington = homeMode == "Wolvington";
    m_Marrow = homeMode == "Marrow";
    std::string fireProto;
    if (ParseValueFromXmlElem(&fireProto, pData->FirstChildElement("FirePrototype")))
    {
        m_FireProto = StringToEnum_ActorPrototype(fireProto);
    }
    // CLAW.EXE: before Claw has been in any of her zones she has no last zone - she stands
    // (measured: no step while Claw falls onto the stager, the first whip as he lands)
    if (m_Katherine || m_Wolvington) m_LastZone = -1;
    ParseValueFromXmlElem(&m_Zone1Range, pData->FirstChildElement("Zone1Range"));
    ParseValueFromXmlElem(&m_MagicChance, pData->FirstChildElement("MagicChance"));
    ParseValueFromXmlElem(&m_RunChance, pData->FirstChildElement("RunChance"));
    ParseValueFromXmlElem(&m_BlowChance, pData->FirstChildElement("BlowChance"));
    ParseValueFromXmlElem(&m_JumpBackChance, pData->FirstChildElement("JumpBackChance"));
    ParseValueFromXmlElem(&m_RunSpeed, pData->FirstChildElement("RunSpeed"));
    ParseValueFromXmlElem(&m_JumpBackAnim, pData->FirstChildElement("JumpBackAnimation"));
    ParseValueFromXmlElem(&m_IdleMinMs, pData->FirstChildElement("IdleMinMs"));
    std::string magicProto;
    if (ParseValueFromXmlElem(&magicProto, pData->FirstChildElement("MagicPrototype")))
    {
        m_MagicProto = StringToEnum_ActorPrototype(magicProto);
    }
    auto readSounds = [&](const char* name, std::vector<std::string>& list)
    {
        for (TiXmlElement* p = pData->FirstChildElement(name); p; p = p->NextSiblingElement(name))
            if (p->GetText()) list.push_back(p->GetText());
    };
    readSounds("MagicHighSound", m_MagicHighSound);
    readSounds("MagicLowSound", m_MagicLowSound);
    readSounds("StrikeSound", m_StrikeSound);
    readSounds("JumpBackSound", m_JumpBackSound);
    ParseValueFromXmlElem(&m_CloseStrikeAnim, pData->FirstChildElement("CloseStrikeAnimation"));
    ParseValueFromXmlElem(&m_CloseStrikeFrame, pData->FirstChildElement("CloseStrikeFrame"));
    if (TiXmlElement* pElem = pData->FirstChildElement("CloseAttackOffset"))
    {
        pElem->Attribute("x", &m_CloseAttackOffset.x);
        pElem->Attribute("y", &m_CloseAttackOffset.y);
    }
    if (TiXmlElement* pElem = pData->FirstChildElement("CloseAttackSize"))
    {
        pElem->Attribute("width", &m_CloseAttackSize.x);
        pElem->Attribute("height", &m_CloseAttackSize.y);
    }
    m_Common = homeMode == "Guard" ? Common_Guard : homeMode == "Pirate" ? Common_Pirate :
               homeMode == "Hook" ? Common_Hook : homeMode == "Bear" ? Common_Bear :
               homeMode == "CutThroat" ? Common_CutThroat : homeMode == "Thief" ? Common_Thief :
               homeMode == "Siren" ? Common_Siren : homeMode == "Mercat" ? Common_Mercat : Common_None;
    ParseValueFromXmlElem(&m_SingSound, pData->FirstChildElement("SingSound"));
    ParseValueFromXmlElem(&m_NearLevel, pData->FirstChildElement("NearLevelRange"));
    ParseValueFromXmlElem(&m_StrikeTimeScale, pData->FirstChildElement("StrikeTimeScale"));
    ParseValueFromXmlElem(&m_HugStartSound, pData->FirstChildElement("HugStartSound"));
    for (TiXmlElement* p = pData->FirstChildElement("DodgeSpeechSound"); p; p = p->NextSiblingElement("DodgeSpeechSound"))
    {
        if (p->GetText()) m_DodgeSpeech.push_back(p->GetText());
    }
    ParseValueFromXmlElem(&m_DodgeChance, pData->FirstChildElement("DodgeChance"));
    m_DodgeChanceFull = m_DodgeChance;
    ParseValueFromXmlElem(&m_JumpBackAnim, pData->FirstChildElement("JumpBackAnimation"));
    ParseValueFromXmlElem(&m_HugSound, pData->FirstChildElement("HugSound"));
    m_Officer = homeMode == "Officer" || m_Soldier || m_Common != Common_None;
    ParseValueFromXmlElem(&m_FireAnim, pData->FirstChildElement("FireAnimation"));
    ParseValueFromXmlElem(&m_FireImageSet, pData->FirstChildElement("FireImageSet"));
    ParseValueFromXmlElem(&m_FireFrame, pData->FirstChildElement("FireFrame"));
    ParseValueFromXmlElem(&m_DuckFireAnim, pData->FirstChildElement("DuckFireAnimation"));
    ParseValueFromXmlElem(&m_DuckFireFrame, pData->FirstChildElement("DuckFireFrame"));
    ParseValueFromXmlElem(&m_DuckFireOffsetY, pData->FirstChildElement("DuckFireOffsetY"));
    ParseValueFromXmlElem(&m_FireDamage, pData->FirstChildElement("FireDamage"));
    ParseValueFromXmlElem(&m_FireCooldownMs, pData->FirstChildElement("FireCooldownMs"));
    ParseValueFromXmlElem(&m_FireSpeed, pData->FirstChildElement("FireSpeed"));
    ParseValueFromXmlElem(&m_ShootLevel, pData->FirstChildElement("ShootLevelRange"));
    if (TiXmlElement* pElem = pData->FirstChildElement("FireOffset"))
    {
        pElem->Attribute("x", &m_FireOffset.x);
        pElem->Attribute("y", &m_FireOffset.y);
    }
    ParseValueFromXmlElem(&m_PacingSpeed, pData->FirstChildElement("PacingSpeed"));
    ParseValueFromXmlElem(&m_PacingAnim, pData->FirstChildElement("PacingAnimation"));
    ParseValueFromXmlElem(&m_DuckStrikeAnim, pData->FirstChildElement("DuckStrikeAnimation"));
    ParseValueFromXmlElem(&m_DuckStrikeFrame, pData->FirstChildElement("DuckStrikeFrame"));
    if (TiXmlElement* pElem = pData->FirstChildElement("DuckAttackOffset"))
    {
        pElem->Attribute("x", &m_DuckAttackOffset.x);
        pElem->Attribute("y", &m_DuckAttackOffset.y);
    }
    if (TiXmlElement* pElem = pData->FirstChildElement("DuckAttackSize"))
    {
        pElem->Attribute("width", &m_DuckAttackSize.x);
        pElem->Attribute("height", &m_DuckAttackSize.y);
    }
    ParseValueFromXmlElem(&m_StrikeSpeechChance, pData->FirstChildElement("StrikeSpeechChance"));
    ParseValueFromXmlElem(&m_EdgeSpeechChance, pData->FirstChildElement("EdgeSpeechChance"));
    for (TiXmlElement* p = pData->FirstChildElement("IdleAnimation"); p; p = p->NextSiblingElement("IdleAnimation"))
        if (p->GetText()) m_IdleAnims.push_back(p->GetText());
    for (TiXmlElement* p = pData->FirstChildElement("StrikeSpeechSound"); p; p = p->NextSiblingElement("StrikeSpeechSound"))
        if (p->GetText()) m_StrikeSpeech.push_back(p->GetText());
    for (TiXmlElement* p = pData->FirstChildElement("EdgeSpeechSound"); p; p = p->NextSiblingElement("EdgeSpeechSound"))
        if (p->GetText()) m_EdgeSpeech.push_back(p->GetText());
    return true;
}

int RauxMovesAIStateComponent::GetLeftPatrolBorder()
{
    if (m_Marrow) return m_LedgeLeft;
    auto pPatrol = MakeStrongPtr(m_pOwner->GetComponent<PatrolEnemyAIStateComponent>(PatrolEnemyAIStateComponent::g_Name));
    if (!pPatrol) return 0;
    if (m_Officer && pPatrol->GetPresetLeftBorder() > 0 && pPatrol->GetPresetLeftBorder() < pPatrol->GetPresetRightBorder() &&
        pPatrol->GetPresetRightBorder() - pPatrol->GetPresetLeftBorder() < 5000)
        return pPatrol->GetPresetLeftBorder();
    return pPatrol->GetLeftPatrolBorder();
}

int RauxMovesAIStateComponent::GetRightPatrolBorder()
{
    if (m_Marrow) return m_LedgeRight;
    auto pPatrol = MakeStrongPtr(m_pOwner->GetComponent<PatrolEnemyAIStateComponent>(PatrolEnemyAIStateComponent::g_Name));
    if (!pPatrol) return 0;
    if (m_Officer && pPatrol->GetPresetLeftBorder() > 0 && pPatrol->GetPresetLeftBorder() < pPatrol->GetPresetRightBorder() &&
        pPatrol->GetPresetRightBorder() - pPatrol->GetPresetLeftBorder() < 5000)
        return pPatrol->GetPresetRightBorder();
    return pPatrol->GetRightPatrolBorder();
}

// CLAW.EXE (0x42c680, 0x4d5cf0) moves the objects in a rectangle 2.5 times its 640x480
// view, 800 px to each side and 600 up and down. The first officer of level 1 paces from
// the start of the level, before Claw climbs the ladder to him.
bool RauxMovesAIStateComponent::Awake()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw) return false;
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    return fabs(me.x - claw.x) <= 800.0 && fabs(me.y - claw.y) <= 600.0;
}

bool RauxMovesAIStateComponent::OnScreen()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw) return false;
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    return fabs(me.x - claw.x) < 600.0 && fabs(me.y - claw.y) < 400.0;
}

bool RauxMovesAIStateComponent::ClawDucking()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    return pCtrl && pCtrl->IsDucking();
}

// LS_HOME of the officers (0x465510): face Claw; Claw in any zone - a blow (a third of the
// times with a word), else LS_PACING
void RauxMovesAIStateComponent::OfficerHome(int zone, double dx)
{
    Face(dx);
    if (zone >= 0 && zone <= 4)
    {
        if (!m_StrikeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(m_StrikeSpeechChance, m_StrikeSpeech);
        Start(Act_Strike, dx);
        return;
    }
    StartPacing();
}

void RauxMovesAIStateComponent::KatherineHome(int zone, double dx)
{
    if (zone < 0)
    {
        m_Act = Act_Home;
        return;
    }
    Face(dx);
    if (zone == 4)
    {
        if (rand() % 100 < 50 && Start(Act_MoveBack, dx)) return;
        m_CloseStrike = true;
        Start(Act_Strike, dx);
        m_CloseStrike = false;
        return;
    }
    if (zone >= 1 && zone <= 3)
    {
        // [0x3ec]: rand % 1000 on the tick, nothing between ticks - she stands
        // (CLAW.EXE shows frame 200, the whip's first, between whips, 0.1-0.4 s: a whip
        // about every 0.7 s)
        if (m_Act != Act_Home)
        {
            m_Act = Act_Home;
            m_pAnimationComponent->SetAnimation(m_IdleAnim);   // (so the whip's frame 0 is drawn anew)
            m_pAnimationComponent->SetAnimation(m_StrikeAnim);
            m_pAnimationComponent->PauseAnimation();
        }
        if (!m_TickNow) return;
        const int r = rand() % 1000;
        if (r < 400)
        {
            if (!m_StrikeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(100, m_StrikeSpeech);
            Start(Act_Strike, dx);
            return;
        }
        if (r < 600)
        {
            if (auto pLeap = MakeStrongPtr(m_pOwner->GetComponent<LeapAIStateComponent>(LeapAIStateComponent::g_Name)))
            {
                if (pLeap->Request(true)) return;
            }
        }
        return;
    }
    if (zone == 5 || zone == 6) { StartPacing(); return; }
    BaseHome(zone);
}

// in sight for a shot (0x4ce620 between him and Claw, 50 px up / down, on the screen)
bool RauxMovesAIStateComponent::CanShoot()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw || !OnScreen()) return false;
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    if (fabs(claw.y - me.y) >= m_ShootLevel) return false;
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    return !pPhysics->VRayCast(Point(me.x, me.y - 20), Point(claw.x, me.y - 20), CollisionFlag_Solid).foundIntersection;
}

// The parrot carries him from ledge to ledge: his range is the one he stands on
void RauxMovesAIStateComponent::MarrowLedge()
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const SDL_Rect box = pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    const Point me = m_pPositionComponent->GetPosition();
    const double feet = box.y + box.h;
    if (box.h <= 0 || (m_LedgeLeft < m_LedgeRight && me.x > m_LedgeLeft - 40 && me.x < m_LedgeRight + 40)) return;
    auto reach = [&](double dir)
    {
        double d = 0.0;
        while (d < 400.0)
        {
            const double x = me.x + dir * (d + 2.0);
            if (!pPhysics->VRayCast(Point(x, feet - 6), Point(x, feet + 14), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection ||
                pPhysics->VRayCast(Point(me.x, me.y), Point(x, me.y), CollisionFlag_Solid).foundIntersection) break;
            d += 2.0;
        }
        return d;
    };
    const double left = reach(-1.0), right = reach(1.0);
    if (left + right < 40.0) return;      // (still in the air)
    m_LedgeLeft = (int)(me.x - left) + 15;   // (CLAW.EXE: 40995..41136 on the right one)
    m_LedgeRight = (int)(me.x + right) - 15;
    if (getenv("RECLAW_DBG_PATROL")) fprintf(stderr, "[ledge] Marrow %.0f: %d..%d\n", me.x, m_LedgeLeft, m_LedgeRight);
}

void RauxMovesAIStateComponent::MarrowHome(int zone, double dx)
{
    if (zone < 0) { Start(Act_Pause, dx); return; }
    Face(dx);
    const bool canShoot = CanShoot();
    if (canShoot && m_SinceFireMs >= m_FireCooldownMs)
    {
        m_FireCooldownMs = 1000 * (1 + rand() % 4);
        Start(Act_Fire, dx);
        return;
    }
    if (zone == 2 || zone == 3)
    {
        const int r = rand() % 121;
        if (r < m_StrikeChance) { Start(Act_Strike, dx); return; }
        if (r < m_StrikeChance + 20 && Start(Act_MoveAhead, dx)) return;
    }
    else if (zone == 4)
    {
        if (Start(rand() % 100 < 40 ? Act_MoveBack : Act_Strike, dx)) return;
    }
    if (canShoot || zone > 4)
    {
        if (canShoot) Wait();
        else StartPacing();
        return;
    }
    BaseHome(zone);
}

// LS_HOME of the soldiers (0x48e740)
void RauxMovesAIStateComponent::SoldierHome(int zone, double dx)
{
    Face(dx);
    if (zone == 3 || zone == 4)
    {
        Start(Act_Strike, dx);
        return;
    }
    const bool canShoot = CanShoot();
    if (zone >= 0 && zone <= 2)
    {
        if (!canShoot)
        {
            StartOfficerIdle(false);
            return;
        }
        if (!m_Spoke && !m_StrikeSpeech.empty())
        {
            m_Spoke = true;
            m_pEnemyAIComponent->TryPlaySpeechSound(100, m_StrikeSpeech);
        }
    }
    if (canShoot)
    {
        if (m_SinceFireMs >= m_FireCooldownMs) Start(Act_Fire, dx);
        else m_Act = Act_Home;   // (LS_HOME again next frame)
        return;
    }
    if (zone < 0) { StartOfficerIdle(false); return; }
    StartPacing();
}

// 0x4505a0: off to the right, or to the left from the right end of his range, 120 px/s
// CLAW.EXE's pacing never takes an officer off his floor (measured, level 1: one with no
// range of his own paced 8403-8551 between the edges; ReClaw walked him off and he fell)
bool RauxMovesAIStateComponent::PacingFloorAhead()
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    SDL_Rect box = pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    if (box.w <= 0 || box.h <= 0) return true;
    const double x = m_Dir > 0 ? box.x + box.w + 4 : box.x - 4;
    const double bottom = box.y + box.h;
    RaycastResult r = pPhysics->VRayCast(Point(x, bottom - 4), Point(x, bottom + 40),
                                         CollisionFlag_Solid | CollisionFlag_Ground);
    return r.foundIntersection;
}

void RauxMovesAIStateComponent::StartPacing()
{
    m_Act = Act_Pacing;
    m_PaceStuckMs = 0;
    m_PaceLastX = m_pPositionComponent->GetX();
    m_Dir = 1.0;
    if (RauxMovesAIStateComponent* pPatrol = this)
    {
        if (m_pPositionComponent->GetX() >= pPatrol->GetRightPatrolBorder()) m_Dir = -1.0;
    }
    m_pRenderComponent->SetMirrored(m_Dir > 0);
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    m_pAnimationComponent->SetAnimation(m_PacingAnim);
}

// 0x465600: at an end of his range - a third of the times a word, then LS_IDLE
void RauxMovesAIStateComponent::StartOfficerIdle(bool speech)
{
    if (speech && !m_EdgeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(m_EdgeSpeechChance, m_EdgeSpeech);
    m_Act = Act_Idle;
    m_IdleMs = 0;
    m_IdleAnimMs = 0;
    m_Idle2DelayMs = -1;
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    if (!m_IdleAnims.empty()) m_pAnimationComponent->SetAnimation(m_Marrow ? m_IdleAnims[rand() % m_IdleAnims.size()] : m_IdleAnims.front());
}

// The town guards' LS_IDLE (0x49b2c0) and LS_IDLE2 (0x49b360): IDLE1 once, up to 2 s still,
// IDLE2 once, then pacing. They do not look for Claw meanwhile (measured: 3 s with Claw at one's side).
void RauxMovesAIStateComponent::UpdateGuardIdle()
{
    auto length = [this]() -> int
    {
        auto pAnim = m_pAnimationComponent->GetCurrentAnimation();
        int ms = 0;
        if (pAnim) for (const AnimationFrame& frame : pAnim->GetAnimFrames()) ms += (int)frame.duration;
        return ms;
    };
    if (m_Idle2DelayMs < 0)
    {
        if (m_IdleMs < length()) return;
        m_IdleMs = 0;
        m_Idle2DelayMs = rand() % 2001;
        std::string idle2 = "idle2";
        if (m_pAnimationComponent->HasAnimation(idle2)) m_pAnimationComponent->SetAnimation(idle2);
        m_pAnimationComponent->ResetAnimation();
        m_pAnimationComponent->PauseAnimation();
        return;
    }
    if (m_IdleMs < m_Idle2DelayMs) return;
    m_pAnimationComponent->ResumeAnimation();
    if (m_IdleMs >= m_Idle2DelayMs + length())
    {
        StartPacing();
    }
}

// Claw's zone as CLAW.EXE's 0x43f480 marks it for Raux: 4 nearer than m_Near, 3 nearer
// than m_Mid, 2 nearer than m_Far, 1 nearer than 500, 0 farther or off his level;
// -1 no Claw to fight
int RauxMovesAIStateComponent::RawZone(double& dx)
{
    dx = 0.0;
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (!pClaw)
    {
        return -1;
    }
    if (auto pCtrl = MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)))
    {
        if (pCtrl->IsDying()) return -1;
    }
    const Point me = m_pPositionComponent->GetPosition();
    const Point claw = pClaw->GetPositionComponent()->GetPosition();
    dx = claw.x - me.x;
    double lo = -1e9, hi = 1e9;
    if (RauxMovesAIStateComponent* pPatrol = this)
    {
        // (soldiers have no MinX / MaxX in the level: CLAW.EXE's range is endless for them)
        const int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
        if (l < r && !m_Soldier && !m_Katherine && !m_Wolvington) { lo = l - m_ZonePad; hi = r + m_ZonePad; }
    }
    const int cx = (int)floor(claw.x), cy = (int)floor(claw.y), my = (int)me.y;
    auto inRect = [&](int halfW, int halfH)
    {
        const int left = (int)std::max<double>(me.x - halfW, lo), right = (int)std::min<double>(me.x + halfW, hi);
        return cx >= left && cx < right && cy >= my - halfH && cy < my + halfH;
    };
    if (inRect(m_Near, m_NearLevel >= 0 ? m_NearLevel : m_Level)) return 4;
    if (inRect(m_Mid, m_Level)) return 3;
    if (inRect(m_Far, m_Level)) return 2;
    if (inRect(m_Zone1Range >= 0 ? m_Zone1Range : m_Far, m_Zone1Level)) return 1;
    if (inRect(m_ZoneFar, m_Level)) return 0;
    return -2;
}

int RauxMovesAIStateComponent::Zone(double& dx)
{
    const int zone = RawZone(dx);
    if (zone != -2) return zone;
    return m_OutMs >= 500 ? 5 : m_LastZone;
}

void RauxMovesAIStateComponent::Face(double dx)
{
    if (dx != 0.0)
    {
        m_pRenderComponent->SetMirrored(dx > 0);
    }
}

// LS_HOME, LaRaux's own (0x481a60)
void RauxMovesAIStateComponent::Home()
{
    double dx;
    const int zone = Zone(dx);
    if (m_Soldier)
    {
        SoldierHome(zone, dx);
        return;
    }
    if (m_Katherine)
    {
        KatherineHome(zone, dx);
        return;
    }
    if (m_Wolvington)
    {
        WolvingtonHome(zone, dx);
        return;
    }
    if (m_Marrow)
    {
        MarrowHome(zone, dx);
        return;
    }
    if (m_Common != Common_None)
    {
        CommonHome(zone, dx);
        return;
    }
    if (m_Officer)
    {
        OfficerHome(zone, dx);
        return;
    }
    if (zone < 0)
    {
        Start(Act_Pause, dx);
        return;
    }
    if (zone == 5)
    {
        // Claw out of reach (high up): wait for him
        Start(Act_Idle, dx);
        return;
    }
    const int r = rand() % 121;
    switch (zone)
    {
        case 2:
            if (r < 20)
            {
                if (auto pLeap = MakeStrongPtr(m_pOwner->GetComponent<LeapAIStateComponent>(LeapAIStateComponent::g_Name)))
                {
                    if (pLeap->Request()) return;
                }
            }
            break;
        case 3:
            if (r < m_StrikeChance) { Start(Act_Strike, dx); return; }
            if (r < m_StrikeChance + 20 && Start(Act_MoveAhead, dx)) return;
            break;
        case 4:
            if (Start(rand() % 100 < 50 ? Act_MoveBack : Act_Strike, dx)) return;
            break;
        default:
            break;
    }
    BaseHome(zone);
}

void RauxMovesAIStateComponent::Wait()
{
    if (m_Act != Act_Home)
    {
        m_Act = Act_Home;
        m_pAnimationComponent->SetFrameTimeScale(1.0f);
        m_pAnimationComponent->SetAnimation(m_PauseAnim);
    }
}

void RauxMovesAIStateComponent::CommonStrike(double dx, int cooldownMs, bool closeOne)
{
    m_SinceStrikeMs = 0;
    m_StrikeCooldownMs = cooldownMs;
    m_CloseStrike = closeOne;
    Start(Act_Strike, dx);
    m_CloseStrike = false;
}

// Claw in sight (0x4ce620, 50 px up / down, on the screen) and the knife ready - a throw;
// within 75 px 99 times of 121 the stab. Farther and out of sight - LS_IDLE.
void RauxMovesAIStateComponent::CutThroatHome(int zone, double dx)
{
    if (zone < 0) { Start(Act_Pause, dx); return; }
    Face(dx);
    const bool sees = CanShoot();
    if (sees && !m_Spoke && !m_StrikeSpeech.empty())
    {
        m_Spoke = true;
        m_pEnemyAIComponent->TryPlaySpeechSound(100, m_StrikeSpeech);
    }
    if (sees && m_SinceFireMs >= m_FireCooldownMs) { Start(Act_Fire, dx); return; }
    const bool close = zone == 3 || zone == 4;
    if (close && rand() % 121 < m_StrikeChance) { Start(Act_Strike, dx); return; }
    if (sees) { Wait(); return; }
    if (close) { BaseHome(zone); return; }
    if (zone > 4) StartPacing();
    else StartOfficerIdle(true);
}

// Claw in sight - an arrow every 1.5 s; else LS_IDLE
void RauxMovesAIStateComponent::ThiefHome(int zone, double dx)
{
    if (zone < 0) { Start(Act_Pause, dx); return; }
    Face(dx);
    if (!CanShoot()) { StartOfficerIdle(true); return; }
    if (m_SinceFireMs >= m_FireCooldownMs) Start(Act_Fire, dx);
    else Wait();
}

void RauxMovesAIStateComponent::SirenHome(int zone, double dx)
{
    Face(dx);
    if (!m_bWaited || zone < 0)
    {
        // 0x48d460: 1-2 s and perhaps a word before every choice
        m_bWaited = true;
        m_Act = Act_Pause;
        m_TimeLeft = 1000 + rand() % 1001;
        m_pAnimationComponent->SetFrameTimeScale(1.0f);
        m_pAnimationComponent->SetAnimation(m_PauseAnim);
        if (!m_EdgeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(50, m_EdgeSpeech);
        return;
    }
    m_bWaited = false;
    if (zone > 4)
    {
        m_DodgeChance = m_DodgeChanceFull;
        StartPacing();
        return;
    }
    if (rand() % 101 < (zone == 0 ? 50 : zone == 1 ? 25 : 0))
    {
        if (!m_StrikeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(100, m_StrikeSpeech);
        Start(Act_Advance, dx);
        return;
    }
    if (m_SinceStrikeMs < 4000) { SirenHome(zone, dx); return; }
    m_Act = Act_Sing;
    m_bSingOn = false;
    m_SingShots = 0;
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    m_pAnimationComponent->SetAnimation(m_StrikeAnim);
    m_pAnimationComponent->ResetAnimation();
}

// 1-2 s in LS_HOME, then Claw in sight - the trident, however near he is; out of sight -
// a blow within 150 px, else after him
void RauxMovesAIStateComponent::MercatHome(int zone, double dx)
{
    Face(dx);
    if (!m_bWaited || zone < 0)
    {
        m_bWaited = true;
        m_Act = Act_Pause;
        m_TimeLeft = 1000 + rand() % 1001;
        m_pAnimationComponent->SetFrameTimeScale(1.0f);
        m_pAnimationComponent->SetAnimation(m_PauseAnim);
        return;
    }
    m_bWaited = false;
    if (zone > 4) m_DodgeChance = m_DodgeChanceFull;
    else if (zone <= 2 && !m_StrikeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(m_StrikeSpeechChance, m_StrikeSpeech);
    if (CanShoot())
    {
        // (his cooldown, 1 s on level 11 and 0.75 s on 12, is always over by now)
        Start(Act_Fire, dx);
        return;
    }
    if (zone > 4) StartPacing();
    else if (zone >= 3) Start(Act_Strike, dx);
    else BaseHome(zone);
}

void RauxMovesAIStateComponent::UpdateSinging(int msDiff)
{
    if (!m_bSingOn)
    {
        std::shared_ptr<Animation> pAnim = m_pAnimationComponent->GetCurrentAnimation();
        if (!pAnim || pAnim->GetName() != m_StrikeAnim) { Home(); return; }
        if ((int)pAnim->GetCurrentAnimationFrame()->idx < m_StrikeFrame) return;
        m_bSingOn = true;
        m_SinceStrikeMs = 0;
        m_SingShotMs = 0;
        m_SingLeftMs = 1700;
        if (!m_SingSound.empty())
        {
            Util::PlaySimpleSound(m_SingSound);
            const int length = (int)Util::GetSoundDurationMs(m_SingSound);
            if (length > 0) m_SingLeftMs = length;
        }
    }
    else
    {
        m_SingLeftMs -= msDiff;
        m_SingShotMs -= msDiff;
    }
    if (m_SingShots < 4 && m_SingShotMs <= 0 && m_FireProto != ActorPrototype_None)
    {
        m_SingShots++;
        m_SingShotMs = 300;
        const bool right = m_pRenderComponent->IsMirrored();
        const Point me = m_pPositionComponent->GetPosition();
        ActorTemplates::CreateActor_Projectile(m_FireProto, Point(me.x + (right ? -1.0 : 1.0) * m_FireOffset.x, me.y + m_FireOffset.y),
            right ? Direction_Right : Direction_Left, m_pOwner->GetGUID());
    }
    if (m_SingLeftMs <= 0) Home();
}

void RauxMovesAIStateComponent::CommonHome(int zone, double dx)
{
    if (m_Common == Common_CutThroat) { CutThroatHome(zone, dx); return; }
    if (m_Common == Common_Thief) { ThiefHome(zone, dx); return; }
    if (m_Common == Common_Siren) { SirenHome(zone, dx); return; }
    if (m_Common == Common_Mercat) { MercatHome(zone, dx); return; }
    if (zone < 0)
    {
        Start(Act_Pause, dx);
        return;
    }
    if (zone >= 5)
    {
        m_Spoke = false;
        StartPacing();
        return;
    }
    Face(dx);
    // a word when he first sees Claw
    if (!m_Spoke && !m_StrikeSpeech.empty() && CanShoot())
    {
        m_Spoke = true;
        m_pEnemyAIComponent->TryPlaySpeechSound(m_StrikeSpeechChance, m_StrikeSpeech);
    }

    const int r = rand() % 121;
    switch (m_Common)
    {
        case Common_Guard:
            if (zone == 3)
            {
                if (r < m_StrikeChance) { CommonStrike(dx, 0); return; }
                if (r < m_StrikeChance + 20 && Start(Act_MoveAhead, dx)) return;
            }
            else if (zone == 4)
            {
                if (rand() % 100 >= 50) { CommonStrike(dx, 0); return; }
                if (Start(Act_MoveBack, dx)) return;
            }
            BaseHome(zone);
            return;

        case Common_Pirate:
            if (zone == 0) { Start(Act_FastAdvance, dx); return; }
            if (zone <= 2)
            {
                if (StrikeReady() && r < 60) CommonStrike(dx, 2000);
                else Start(Act_Advance, dx);
                return;
            }
            if (zone == 3)
            {
                if (r < m_StrikeChance && StrikeReady()) { CommonStrike(dx, 250); return; }
                if (r < m_StrikeChance + 30 && Start(Act_MoveAhead, dx)) return;
            }
            else
            {
                if (rand() % 100 < 50) { if (Start(Act_MoveBack, dx)) return; }
                else if (StrikeReady()) { CommonStrike(dx, 250); return; }
            }
            Wait();
            return;

        case Common_Hook:
            if (zone == 0) { Start(Act_FastAdvance, dx); return; }
            if (zone <= 2)
            {
                if (StrikeReady() && r < 60) CommonStrike(dx, 1000);
                else Start(zone == 1 ? Act_FastAdvance : Act_Advance, dx);
                return;
            }
            if (StrikeReady() && (zone == 4 || r < m_StrikeChance)) { CommonStrike(dx, 1000, true); return; }
            Wait();
            return;

        default:
            if (zone == 4 && m_SinceHugMs >= 1000 && StartHug()) return;
            BaseHome(zone);
            return;
    }
}

// 0x40ad50: he grabs Claw
bool RauxMovesAIStateComponent::StartHug()
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    if (!pCtrl || !pCtrl->Grab())
    {
        return false;
    }
    m_bHugging = true;
    m_Act = Act_StartHug;
    m_HugMs = 0;
    m_HugDamageMs = 0;
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    m_pAnimationComponent->SetAnimation(m_HugStartAnim);
    m_pAnimationComponent->ResetAnimation();
    if (!m_HugStartSound.empty()) Util::PlaySimpleSound(m_HugStartSound);
    return true;
}

// LS_STARTHUG (0x40ade0), LS_HUG (0x40af50)
void RauxMovesAIStateComponent::UpdateHug(int msDiff)
{
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    if (!pCtrl || !pCtrl->IsGrabbed() || pCtrl->IsDying())
    {
        EndHug();
        Home();
        return;
    }

    m_HugMs += msDiff;
    if (m_Act == Act_StartHug)
    {
        if (m_HugMs < 350) return;
        m_Act = Act_Hug;
        m_HugMs = 0;
        m_pAnimationComponent->SetAnimation(m_HugAnim);
        m_pAnimationComponent->ResetAnimation();
        // 0x40ade0: Claw stands 30 px in front of him, facing him
        const bool right = m_pRenderComponent->IsMirrored();
        const Point me = m_pPositionComponent->GetPosition();
        pCtrl->StartHugged(Point(me.x + (right ? 30 : -30), me.y), right);
        if (!m_HugSound.empty()) Util::PlaySimpleSound(m_HugSound);
        return;
    }

    m_HugDamageMs += msDiff;
    if (m_HugDamageMs >= 100)
    {
        m_HugDamageMs -= 100;
        if (auto pHealth = MakeStrongPtr(pClaw->GetComponent<HealthComponent>(HealthComponent::g_Name)))
        {
            // (released first: a held Claw could not die)
            if (pHealth->GetHealth() <= 1) pCtrl->Release();
            pHealth->AddHealth(-1, DamageType_BearHug, pClaw->GetPositionComponent()->GetPosition(), m_pOwner->GetGUID());
        }
    }
    if (m_HugMs >= 3000 || pCtrl->GetInputPresses() >= 10)
    {
        EndHug();
        Home();
    }
}

void RauxMovesAIStateComponent::EndHug()
{
    if (!m_bHugging) return;
    m_bHugging = false;
    m_SinceHugMs = 0;
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    if (auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr)
    {
        pCtrl->Release();
    }
}

// LS_HOME of the common enemy class (0x44f210)
void RauxMovesAIStateComponent::BaseHome(int zone)
{
    double dx;
    Zone(dx);
    const int r = rand() % 421;
    if (zone <= 1) Start(Act_FastAdvance, dx);
    else if (zone == 2) Start(Act_Advance, dx);
    else if (r < m_StrikeChance) Start(Act_Strike, dx);
    else Start(Act_Pause, dx);
}

bool RauxMovesAIStateComponent::Start(Act act, double dx)
{
    const Act oldAct = m_Act;
    m_Act = act;
    double ddx;
    m_Zone = Zone(ddx);
    const double toward = dx < 0 ? -1.0 : 1.0;
    const double x = m_pPositionComponent->GetX();
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    switch (act)
    {
        case Act_Advance:
        case Act_FastAdvance:
            Face(dx);
            m_Dir = toward;
            m_TimeLeft = 3000;
            m_pAnimationComponent->SetAnimation(act == Act_Advance ? m_AdvanceAnim : m_FastAdvanceAnim);
            break;
        case Act_MoveAhead:
        case Act_MoveBack:
        {
            Face(dx);
            const bool ahead = act == Act_MoveAhead;
            const int lo = ahead ? m_AheadMin : m_BackMin, hi = ahead ? m_AheadMax : m_BackMax;
            m_Dir = ahead ? toward : -toward;
            const int d = lo + rand() % (std::max(0, hi - lo) + 1);
            // LS_MOVEAHEAD (0x440a70) walks to 40-80 px from Claw (his X + 40 + rand % 41
            // on Raux's side); LS_MOVEBACK (0x4407a0) 75-125 px away from where he is
            m_TargetX = ahead ? (x + dx) - toward * d : x + m_Dir * d;
            // CLAW.EXE gives the step up (and LS_HOME goes on) when the spot is out of
            // his range [0xa8..0xc0]; a step ahead that would lead away from Claw too
            bool fits = !(ahead && (m_TargetX - x) * toward <= 0.0);
            if (RauxMovesAIStateComponent* pPatrol = this)
            {
                const int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
                // (Marrow's range is endless there, only the floor counts, but he stops where it ends)
                const int over = m_Marrow ? 15 : 0;
                if (l < r && (m_TargetX < l - over || m_TargetX > r + over)) fits = false;
                else if (m_Marrow && l < r) m_TargetX = std::min(std::max(m_TargetX, (double)l), (double)r);
            }
            if (!fits)
            {
                m_Act = oldAct;
                return false;
            }
            m_TimeLeft = (int)(fabs(m_TargetX - x) / m_StepSpeed * 1000.0) + 300;
            m_pAnimationComponent->SetAnimation(m_AdvanceAnim);
            break;
        }
        case Act_Strike:
        case Act_Fire:
        {
            Face(dx);
            m_HitDone = false;
            m_LastFrame = 0;
            m_LastFrameMs = 0;
            m_TimeLeft = m_Officer ? 2000 : 1000;
            const bool low = !m_DuckStrikeAnim.empty() && ClawDucking();
            m_CurStrikeAnim = low ? m_DuckStrikeAnim : m_StrikeAnim;
            m_CurStrikeFrame = low ? m_DuckStrikeFrame : m_StrikeFrame;
            if (act == Act_Fire)
            {
                // 0x48eae0
                m_SinceFireMs = 0;
                m_TimeLeft = 3000;
                m_FireLow = !m_DuckFireAnim.empty() && ClawDucking();
                m_CurStrikeAnim = m_FireLow ? m_DuckFireAnim : m_FireAnim;
                m_CurStrikeFrame = m_FireLow ? m_DuckFireFrame : m_FireFrame;
            }
            m_CurAttackOffset = low ? m_DuckAttackOffset : m_AttackOffset;
            m_CurAttackSize = low ? m_DuckAttackSize : m_AttackSize;
            if (act == Act_Strike && m_CloseStrike && !m_CloseStrikeAnim.empty())
            {
                m_CurStrikeAnim = m_CloseStrikeAnim;
                m_CurStrikeFrame = m_CloseStrikeFrame;
                m_CurAttackOffset = m_CloseAttackOffset;
                m_CurAttackSize = m_CloseAttackSize;
            }
            m_pAnimationComponent->SetFrameTimeScale((float)m_StrikeTimeScale);
            m_pAnimationComponent->SetAnimation(m_CurStrikeAnim);
            m_pAnimationComponent->ResetAnimation();
            break;
        }
        case Act_Idle:
            if (m_Common != Common_None || m_Marrow) { StartOfficerIdle(false); break; }
            m_TimeLeft = m_IdleMinMs;
            m_pAnimationComponent->SetAnimation(m_IdleAnim);
            m_pAnimationComponent->ResetAnimation();
            break;
        case Act_Jump:
        case Act_JumpBack:
            StartFlight(act, dx);
            break;
        default:
            m_Act = Act_Pause;
            m_TimeLeft = 300 + rand() % 301;
            m_pAnimationComponent->SetAnimation(m_PauseAnim);
            break;
    }
    return true;
}


// LS_JUMP (0x4406c0): straight up at 600 px/s; LS_JUMPBACK (0x44fe20): 100 px away from
// Claw, the lowest jump that gets there - if there is floor there and no wall
void RauxMovesAIStateComponent::StartFlight(Act act, double dx)
{
    Face(dx);
    m_FlightStart = m_pPositionComponent->GetPosition();
    m_FlightTime = 0.0;
    if (act == Act_Jump)
    {
        m_Vx = 0.0;
        m_Vy = -m_JumpSpeed;
        m_FlightDuration = 2.0 * m_JumpSpeed / kRauxGravity;
        m_TargetX = m_FlightStart.x;
        m_pAnimationComponent->SetAnimation(m_JumpAnim);
    }
    else
    {
        const double away = dx < 0 ? 1.0 : -1.0;
        m_TargetX = m_FlightStart.x + away * m_JumpBackDistance;
        shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
        bool ok = !pPhysics->VRayCast(Point(m_FlightStart.x, m_FlightStart.y - 20), Point(m_TargetX, m_FlightStart.y - 20), CollisionFlag_Solid).foundIntersection &&
                  pPhysics->VRayCast(Point(m_TargetX, m_FlightStart.y), Point(m_TargetX, m_FlightStart.y + 120), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection;
        if (RauxMovesAIStateComponent* pPatrol = this)
        {
            const int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
            if (l < r && (m_TargetX < l || m_TargetX > r)) ok = false;
        }
        if (!ok)
        {
            m_Act = Act_Home;
            Home();
            return;
        }
        m_FlightDuration = sqrt(2.0 * m_JumpBackDistance / kRauxGravity);
        m_Vx = (m_TargetX - m_FlightStart.x) / m_FlightDuration;
        m_Vy = -0.5 * kRauxGravity * m_FlightDuration;
        m_pAnimationComponent->SetAnimation(m_JumpBackAnim);
    }
    m_pAnimationComponent->ResetAnimation();
}

// A new blow by Claw, facing LaRaux
bool RauxMovesAIStateComponent::ClawBlowStarts()
{
    bool attacking = false;
    StrongActorPtr pClaw = g_pApp->GetGameLogic()->GetClawActor();
    auto pCtrl = pClaw ? MakeStrongPtr(pClaw->GetComponent<ClawControllableComponent>(ClawControllableComponent::g_Name)) : nullptr;
    if (pCtrl && pCtrl->IsMeleeAttacking())
    {
        const bool bossRight = m_pPositionComponent->GetX() > pClaw->GetPositionComponent()->GetX();
        attacking = (pCtrl->GetFacing() == Direction_Right) == bossRight;
    }
    const bool starts = attacking && !m_ClawWasAttacking;
    m_ClawWasAttacking = attacking;
    return starts;
}

// Measured beside CLAW.EXE: 43373,5038 -> 43207 at 480 px/s, up 207 px and down to
// 42901,5211 1.07 s later (0x486720 aims the lowest jump at a point 142 px on, 205 px up)
void RauxMovesAIStateComponent::UpdateArrival(int msDiff)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const uint32 guid = m_pOwner->GetGUID();
    const double dt = msDiff / 1000.0;
    if (m_Arrival == Arrival_Run)
    {
        const Point me = m_pPositionComponent->GetPosition();
        if (me.x > m_ArrivalJumpX)
        {
            m_pRenderComponent->SetMirrored(false);
            m_pAnimationComponent->SetAnimation(m_AdvanceAnim);
            pPhysics->VSetPosition(guid, Point(me.x - 480.0 * dt, me.y));
            pPhysics->VSetLinearSpeed(guid, Point(0, 0));
            return;
        }
        m_Arrival = Arrival_Jump;
        m_FlightStart = me;
        m_FlightTime = 0.0;
        m_Vx = -285.0;
        m_Vy = -910.0;
        m_pAnimationComponent->SetAnimation(m_JumpAnim);
        m_pAnimationComponent->ResetAnimation();
    }
    const double before = m_FlightTime;
    m_FlightTime += dt;
    auto at = [this](double t) { return Point(m_FlightStart.x + m_Vx * t, m_FlightStart.y + m_Vy * t + 0.5 * kRauxGravity * t * t); };
    Point pos = at(m_FlightTime);
    bool landed = m_FlightTime > 3.0;
    if (pos.y > m_FlightStart.y + 60.0)
    {
        const SDL_Rect box = pPhysics->VGetAABB(guid, true);
        const double feet = box.h > 0 ? box.y + box.h - m_pPositionComponent->GetY() : 50.0;
        const Point prev = at(before);
        const RaycastResult ground = pPhysics->VRayCast(Point(pos.x, prev.y + feet - 4), Point(pos.x, pos.y + feet + 2),
            CollisionFlag_Solid | CollisionFlag_Ground);
        if (ground.foundIntersection)
        {
            pos.y = prev.y - 4 + ground.closestPixelDistance;
            landed = true;
        }
    }
    pPhysics->VSetPosition(guid, pos);
    pPhysics->VSetLinearSpeed(guid, Point(0, 0));
    if (landed)
    {
        m_Arrival = Arrival_None;
        if (m_IsActive) Home();
        else m_pEnemyAIComponent->EnterBestState(true);
    }
}

void RauxMovesAIStateComponent::VUpdate(uint32 msDiff)
{
    if (m_Arrival != Arrival_None && !m_pEnemyAIComponent->IsDead())
    {
        UpdateArrival((int)msDiff);
        return;
    }
    if (!m_IsActive)
    {
        // CLAW.EXE's 100 ms clock (0x53fa20) is the game's: it goes on while he reels from a hit
        if (AnswersOnTick()) m_TickMs = (m_TickMs + (int)msDiff) % 100;
        // (officers: the old patrol state must not keep him - take over again)
        if (m_Officer && m_Enabled && !m_pEnemyAIComponent->IsDead())
        {
            BaseEnemyAIStateComponent* pCur = m_pEnemyAIComponent->GetCurrentState();
            if (pCur && pCur->VGetStateType() == EnemyAIState_Patrolling) m_pEnemyAIComponent->EnterBestState(true);
        }
        return;
    }
    // (custom levels: a boss Claw has left behind stays where he is, too)
    if ((m_Officer || (g_pApp->GetGameLogic()->GetCurrentLevelData() && g_pApp->GetGameLogic()->GetCurrentLevelData()->IsCustomLevel())) && !Awake())
    {
        g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));
        m_IdleMs += (int)msDiff;
        return;
    }
    if (m_Marrow) MarrowLedge();
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const uint32 guid = m_pOwner->GetGUID();
    const Point vel = pPhysics->VGetVelocity(guid);
    m_TimeLeft -= (int)msDiff;
    m_SinceFireMs = std::min(m_SinceFireMs + (int)msDiff, 1000000);
    m_SinceStrikeMs = std::min(m_SinceStrikeMs + (int)msDiff, 1000000);
    m_SinceHugMs = std::min(m_SinceHugMs + (int)msDiff, 1000000);
    double dx;
    {
        const int raw = RawZone(dx);
        if (raw == -2) m_OutMs += (int)msDiff;
        else { m_OutMs = 0; if (raw >= 0) m_LastZone = raw; }
    }
    const int zone = Zone(dx);
    // CLAW.EXE's 100 ms tick: the frame the timer runs out (0x4b8a60)
    m_TickMs += (int)msDiff;
    const bool tick = m_TickMs >= 100;
    if (tick) m_TickMs = 0;
    m_TickNow = tick;

    if (m_Act == Act_StartHug || m_Act == Act_Hug)
    {
        pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
        UpdateHug((int)msDiff);
        return;
    }

    if (m_Act != Act_Pause) m_bWaited = false;

    // flying: LS_JUMP / LS_JUMPBACK
    if (m_Act == Act_Jump || m_Act == Act_JumpBack)
    {
        m_FlightTime = std::min(m_FlightDuration, m_FlightTime + msDiff / 1000.0);
        const Point pos(m_FlightStart.x + m_Vx * m_FlightTime,
                        m_FlightStart.y + m_Vy * m_FlightTime + 0.5 * kRauxGravity * m_FlightTime * m_FlightTime);
        pPhysics->VSetPosition(guid, pos);
        pPhysics->VSetLinearSpeed(guid, Point(0, 0));
        if (m_FlightTime >= m_FlightDuration)
        {
            pPhysics->VSetPosition(guid, Point(m_TargetX, m_FlightStart.y));
            Home();
        }
        ClawBlowStarts();
        return;
    }

    if (m_Wolvington)
    {
        WolvingtonUpdate(msDiff, zone, dx);
        return;
    }

    // 0x481600: Claw swings at him from within 150 px - on every CLAW.EXE's tick of the
    // swing (its [0x3ec] = rand % 1000, else none): < 100 LS_JUMPBACK, < 200 LS_JUMP,
    // < 500 LS_JUMPOVER. (It was only the frame the blow starts: 1 in 6 fell on a tick, so
    // he took a series of blows without a move)
    // 0x456060 (Katherine): Claw swings at her from the front within 100 px - on every tick
    // of the swing 20 % a flip over him (not while she strikes)
    if (m_Katherine && ClawSwingsAtMe() && (zone == 3 || zone == 4) && tick && m_Act != Act_Strike &&
        rand() % 1000 < 200)
    {
        if (auto pLeap = MakeStrongPtr(m_pOwner->GetComponent<LeapAIStateComponent>(LeapAIStateComponent::g_Name)))
        {
            if (pLeap->Request(true)) return;
        }
    }
    // 0x45b490 (Marrow), on every tick of the swing: < 200 LS_JUMPBACK, < 600 LS_JUMP, not in the middle of a blow
    if (m_Marrow && ClawSwingsAtMe() && (zone == 3 || zone == 4) && tick && m_Act != Act_Strike)
    {
        const int r = rand() % 1000;
        // (no room behind him for the jump back: goes on with what he was doing)
        if (r < 600 && (r >= 200 || JumpBackFits(dx)))
        {
            pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
            Start(r < 200 ? Act_JumpBack : Act_Jump, dx);
            return;
        }
    }
    if (IsRaux() && ClawSwingsAtMe() && (zone == 3 || zone == 4) && tick)
    {
        const int r = rand() % 1000;
        if (r < 100)
        {
            // (no room behind him: goes on with what he was doing)
            if (JumpBackFits(dx)) { pPhysics->VSetLinearSpeed(guid, Point(0, vel.y)); Start(Act_JumpBack, dx); return; }
        }
        else if (r < 200) { pPhysics->VSetLinearSpeed(guid, Point(0, vel.y)); Start(Act_Jump, dx); return; }
        else if (r < 500)
        {
            if (auto pLeap = MakeStrongPtr(m_pOwner->GetComponent<LeapAIStateComponent>(LeapAIStateComponent::g_Name)))
            {
                if (pLeap->Request(true)) return;
            }
        }
    }

    m_DodgeCooldownMs = std::max(0, m_DodgeCooldownMs - (int)msDiff);
    if (m_DodgeChance > 0)
    {
        ClawBlowStarts();
        if (m_ClawWasAttacking && (zone == 3 || zone == 4) && m_DodgeCooldownMs <= 0 &&
            m_Act != Act_Idle && rand() % 100 < m_DodgeChance)
        {
            // (CLAW.EXE uses the try up in the middle of his own blow too, only without the jump)
            m_DodgeChance -= 30;
            m_DodgeCooldownMs = 500;
            if (!m_DodgeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(100, m_DodgeSpeech);
            if (m_Act != Act_Strike && m_Act != Act_Fire)
            {
                pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
                Start(Act_JumpBack, dx);
                return;
            }
        }
    }

    if (m_Marrow && m_Act == Act_Idle)
    {
        // 0x45bb90
        pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
        m_IdleMs += (int)msDiff;
        if (CanShoot()) Home();
        else if (m_IdleMs >= 1000 && tick && rand() % 100 < 5) StartPacing();
        return;
    }

    if (m_Officer && m_Act == Act_Idle)
    {
        // LS_IDLE of the officers (0x4656c0)
        pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
        m_IdleMs += (int)msDiff;
        if (m_Common == Common_Guard) { UpdateGuardIdle(); return; }
        m_IdleAnimMs += (int)msDiff;
        if (m_IdleAnimMs >= 1000 && !m_IdleAnims.empty())
        {
            m_IdleAnimMs = 0;
            m_pAnimationComponent->SetAnimation(m_IdleAnims[rand() % m_IdleAnims.size()]);
        }
        if (m_Soldier)
        {
            // 0x48e9a0: in sight - LS_HOME; after 4 s 5 % on a tick - pacing
            if (CanShoot()) { Home(); return; }
            if (m_IdleMs >= 4000 && tick && rand() % 100 < 5) StartPacing();
            return;
        }
        if (SeesFirst() || m_Common == Common_Siren || m_Common == Common_Mercat)
        {
            // 0x439d40, 0x450a70. (CLAW.EXE goes to LS_HOME and back every frame while Claw is
            // in a zone but out of sight; here they just stand)
            const bool home = SeesFirst() ? CanShoot() || (m_Common == Common_CutThroat && (zone == 3 || zone == 4)) : zone >= 0 && zone <= 4;
            if (home) { Home(); return; }
            if (zone > 4 && (m_Common == Common_CutThroat ? m_IdleMs >= 4000 && rand() % 100 < 20 :
                             m_Common == Common_Mercat ? m_IdleMs >= 2000 && rand() % 100 < 20 :
                             m_IdleMs >= 2000 && rand() % 201 == 1))
            {
                // 0x462de0: he says a word as he sets off, not as he stops
                if (m_Common == Common_Mercat && !m_EdgeSpeech.empty()) m_pEnemyAIComponent->TryPlaySpeechSound(m_EdgeSpeechChance, m_EdgeSpeech);
                m_DodgeChance = m_DodgeChanceFull;
                StartPacing();
            }
            return;
        }
        // (the others go after Claw: at the end of their range they stand a while before trying again)
        if (zone >= (m_Common != Common_None && m_IdleMs < 1000 ? 3 : 0) && zone <= 4) { Home(); return; }
        if (m_IdleMs >= 4000 && rand() % 100 < 20) StartPacing();
        return;
    }

    if (m_Act == Act_Pacing)
    {
        // LS_PACING (0x450730): an end of his range - half the times LS_IDLE (0x465600),
        // else back the other way; Claw in a zone - LS_HOME
        const double x = m_pPositionComponent->GetX();
        int l = 0, r = 0;
        if (RauxMovesAIStateComponent* pPatrol = this)
        {
            l = pPatrol->GetLeftPatrolBorder(); r = pPatrol->GetRightPatrolBorder();
        }
        // held up (a wall / crate short of the range end) or no floor ahead: as at the end
        if (std::fabs(x - m_PaceLastX) < 0.25) m_PaceStuckMs += msDiff; else m_PaceStuckMs = 0;
        m_PaceLastX = x;
        const bool atEnd = (l < r && ((m_Dir < 0 && x <= l) || (m_Dir > 0 && x >= r)));
        if (atEnd || m_PaceStuckMs >= 150 || (!m_Marrow && !PacingFloorAhead()))
        {
            pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
            m_PaceStuckMs = 0;
            if (rand() % 100 < 50) { StartOfficerIdle(m_Common != Common_Mercat); return; }
            m_Dir = -m_Dir;
            m_pRenderComponent->SetMirrored(m_Dir > 0);
        }
        if (m_Marrow || SeesFirst() ? CanShoot() : ((zone >= 0 && zone <= 4) || (m_Soldier && CanShoot())))
        {
            pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
            Home();
            return;
        }
        double speed = m_PacingSpeed;
        if (l < r)
        {
            // stops at the very end (CLAW.EXE clamps him to it)
            const double left = m_Dir > 0 ? r - x : x - l;
            speed = std::min(speed, std::max(0.0, left) / std::max(0.001, msDiff / 1000.0));
        }
        pPhysics->VSetLinearSpeed(guid, Point(m_Dir * speed / 75.0, vel.y));
        return;
    }

    if (m_Act == Act_Idle)
    {
        // LS_IDLE (0x4819c0): Claw within 150 px - LS_HOME at once; else after 4 s,
        // 5 % on every tick
        pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
        if (zone == 3 || zone == 4 || (m_TimeLeft <= 0 && tick && rand() % 100 < m_IdleLeaveChance))
        {
            Home();
        }
        return;
    }

    if (m_Act == Act_Advance || m_Act == Act_FastAdvance || m_Act == Act_MoveAhead || m_Act == Act_MoveBack)
    {
        const double x = m_pPositionComponent->GetX();
        bool stop = zone < 0;
        if (m_Act == Act_Advance || m_Act == Act_FastAdvance)
        {
            // LS_ADVANCE (0x450230) goes on while Claw is 150-500 px away, runs when he is
            // farther; LS_FASTADVANCE (0x450450) slows down to LS_ADVANCE at 300 px; both
            // go back to LS_HOME at 150 px
            Face(dx);
            m_Dir = dx < 0 ? -1.0 : 1.0;
            if (zone == 5 && m_Common != Common_None) { Home(); return; }
            if (zone == 5) { pPhysics->VSetLinearSpeed(guid, Point(0, vel.y)); Start(Act_Idle, dx); return; }
            if (zone >= 3) stop = true;
            else if (m_Act == Act_Advance && zone == 0) { Start(Act_FastAdvance, dx); return; }
            else if (m_Act == Act_FastAdvance && zone == 2) { Start(Act_Advance, dx); return; }
        }
        else
        {
            stop = stop || m_TimeLeft <= 0 || (m_Dir > 0 && x >= m_TargetX) || (m_Dir < 0 && x <= m_TargetX);
        }
        // no floor ahead, a wall, or the end of his own range: stop there
        const double ahead = x + m_Dir * 30.0;
        const Point me = m_pPositionComponent->GetPosition();
        bool edge = false;
        if (RauxMovesAIStateComponent* pPatrol = this)
        {
            const int l = pPatrol->GetLeftPatrolBorder(), r = pPatrol->GetRightPatrolBorder();
            if (l < r && ((m_Dir < 0 && x <= l) || (m_Dir > 0 && x >= r))) edge = true;
        }
        if (pPhysics->VRayCast(Point(me.x, me.y - 20), Point(ahead, me.y - 20), CollisionFlag_Solid).foundIntersection ||
            !pPhysics->VRayCast(Point(ahead, me.y), Point(ahead, me.y + 120), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection)
        {
            edge = true;
        }
        if (edge || stop)
        {
            pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
            // a walk at the end of his range: LS_IDLE (0x481920), a step: LS_HOME
            if (edge && (m_Act == Act_Advance || m_Act == Act_FastAdvance)) Start(Act_Idle, dx);
            else Home();
            return;
        }
        const double speed = m_Act == Act_Advance ? m_AdvanceSpeed : m_Act == Act_FastAdvance ? m_FastAdvanceSpeed : m_StepSpeed;
        pPhysics->VSetLinearSpeed(guid, Point(m_Dir * speed / 75.0, vel.y));
        return;
    }

    pPhysics->VSetLinearSpeed(guid, Point(0, vel.y));
    // waiting in LS_HOME: decided again every frame (not when a blow's animation wraps)
    if (m_Act == Act_Home)
    {
        Home();
        return;
    }
    if (m_Act == Act_Sing)
    {
        UpdateSinging((int)msDiff);
        return;
    }
    if (m_Act == Act_Pause)
    {
        if (m_Common == Common_Siren || m_Common == Common_Mercat) Face(dx);
        // 0x44e880: Claw gone from all his zones and out of sight - LS_IDLE at once
        if (m_Common == Common_Mercat && zone > 4 && !CanShoot()) { StartOfficerIdle(false); return; }
        if (m_TimeLeft <= 0) Home();
        return;
    }

    // a blow: its frame, then the end of the animation
    std::shared_ptr<Animation> pAnim = m_pAnimationComponent->GetCurrentAnimation();
    if (!pAnim || pAnim->GetName() != m_CurStrikeAnim)
    {
        Home();
        return;
    }
    const int frame = (int)pAnim->GetCurrentAnimationFrame()->idx;
    if (!m_HitDone && frame >= m_CurStrikeFrame)
    {
        m_HitDone = true;
        const bool facingRight = m_pRenderComponent->IsMirrored();
        const double side = facingRight ? -1.0 : 1.0;
        const Point me = m_pPositionComponent->GetPosition();
        if (m_Act == Act_Fire)
        {
            // LS_FIRING (0x48ec70): a musket ball at 500 px/s from (65, -38) in front of him
            const Point muzzle(me.x + side * m_FireOffset.x, me.y + (m_FireLow ? m_DuckFireOffsetY : m_FireOffset.y));
            if (m_FireProto != ActorPrototype_None)
                ActorTemplates::CreateActor_Projectile(m_FireProto, muzzle, facingRight ? Direction_Right : Direction_Left, guid);
            else ActorTemplates::CreateProjectile(m_FireImageSet, m_FireDamage, DamageType_Bullet,
                facingRight ? Direction_Right : Direction_Left,
                muzzle,
                CollisionFlag_EnemyAIProjectile,
                (CollisionFlag_Controller | CollisionFlag_Solid | CollisionFlag_InvisibleController), guid, m_FireSpeed);
            Util::PlayRandomSoundFromList(m_pEnemyAIComponent->GetRangedAttackSounds());
            // 0x463400: back to LS_HOME as soon as the trident is off
            if (m_Common == Common_Mercat) { Home(); return; }
        }
        else
        {
            ActorTemplates::CreateAreaDamage(Point(me.x + side * m_CurAttackOffset.x, me.y + m_CurAttackOffset.y), m_CurAttackSize,
                m_Damage, CollisionFlag_EnemyAIAttack, "Rectangle", DamageType_MeleeAttack,
                facingRight ? Direction_Right : Direction_Left, guid);
            Util::PlayRandomSoundFromList(m_pEnemyAIComponent->GetMeleeAttackSounds());
        }
    }
    // the last frame shows its full time (CLAW.EXE: 33+50+100+100+150 ms, the blow lands
    // when frame 304 - the last one - comes up, 283 ms in)
    if (m_HitDone && pAnim->IsAtLastAnimFrame()) m_LastFrameMs += (int)msDiff;
    else m_LastFrameMs = 0;
    const bool ended = (m_HitDone && frame < m_LastFrame) || m_TimeLeft <= 0 ||
        (m_HitDone && pAnim->IsAtLastAnimFrame() && m_LastFrameMs >= (int)(pAnim->GetCurrentAnimationFrame()->duration * m_StrikeTimeScale));
    m_LastFrame = frame;
    if (ended)
    {
        Home();
    }
}

void RauxMovesAIStateComponent::VOnStateEnter(BaseEnemyAIStateComponent* pPreviousState)
{
    m_IsActive = true;
    if (!AnswersOnTick()) m_TickMs = 0;
    // back from a hit: LS_HITHIGH / LS_HITLOW end with a blow (0x481ec0)
    if (m_Officer && (!pPreviousState || pPreviousState->VGetStateType() == EnemyAIState_Patrolling) && !m_bStarted)
    {
        // the level starts him in LS_IDLE
        m_bStarted = true;
        StartOfficerIdle(false);
        return;
    }
    if (m_Wolvington && pPreviousState && pPreviousState->VGetStateType() == EnemyAIState_TakingDamage)
    {
        // 0x4a4380: out of LS_HITHIGH / LS_HITLOW straight into the run and uppercut
        double dx;
        if (Zone(dx) >= 0)
        {
            StartRun(dx);
            return;
        }
    }
    if (IsRaux() && pPreviousState && pPreviousState->VGetStateType() == EnemyAIState_TakingDamage)
    {
        double dx;
        if (Zone(dx) >= 0)
        {
            Start(Act_Strike, dx);
            return;
        }
    }
    Home();
}

void RauxMovesAIStateComponent::VOnStateLeave(BaseEnemyAIStateComponent* pNextState)
{
    if (m_IsActive)
    {
        g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));
        m_pAnimationComponent->SetFrameTimeScale(1.0f);
        if ((m_Act == Act_Jump || m_Act == Act_JumpBack) && !m_pEnemyAIComponent->IsDead())
        {
            // hit in the middle of a jump: down to the floor he left (he hung in the air)
            g_pApp->GetGameLogic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(),
                Point(m_pPositionComponent->GetX(), m_FlightStart.y));
            m_Act = Act_Home;
        }
    }
    EndHug();
    m_bWaited = false;       // hit while he waited: the wait starts anew
    m_IsActive = false;
}

//---------------------------------------------------------------------------------------------------------------------
// Wolvington (CLAW.EXE 0x4a36c0, class 0x4a3830)
//---------------------------------------------------------------------------------------------------------------------

// LS_HOME (0x4a44d0)
void RauxMovesAIStateComponent::WolvingtonHome(int zone, double dx)
{
    if (m_Act != Act_Home)
    {
        m_Act = Act_Home;
        m_pAnimationComponent->SetFrameTimeScale(1.0f);
        m_pAnimationComponent->SetAnimation(m_PauseAnim);   // (one frame, 200: the last of his blows)
    }
    if (zone < 0) return;
    Face(dx);
    const int r = m_TickNow ? rand() % 1000 : -1;
    if (zone <= 2)
    {
        if (r < 0) return;
        if (r < m_MagicChance) StartMagic(dx);
        else if (r < m_MagicChance + m_RunChance) StartRun(dx);
        else Start(Act_Advance, dx);
        return;
    }
    if (zone <= 4)
    {
        if (r >= 0 && r < m_BlowChance)
        {
            Start(Act_Strike, dx);
            // (the uppercut has its sound from the start, the sword none: 0x4a4a70 / 0x4a4ba0)
            if (m_CurStrikeAnim == m_StrikeAnim) Util::PlayRandomSoundFromList(m_StrikeSound);
            return;
        }
        Start(Act_MoveBack, dx);   // (no room behind him: LS_HOME again next frame)
        return;
    }
    StartPacing();
}

// 0x4a4600 / 0x4a4650: k = rand & 3 anew for every shot; an odd one is low, 3 is the last
void RauxMovesAIStateComponent::StartMagic(double dx)
{
    m_Act = Act_Magic;
    Face(dx);
    m_MagicK = rand() % 4;
    const bool low = (m_MagicK & 1) != 0;
    m_MagicRight = dx > 0;
    m_HitDone = false;
    m_LastFrame = 0;
    m_LastFrameMs = 0;
    m_TimeLeft = 2000;
    m_CurStrikeAnim = low ? m_MagicLowAnim : m_MagicHighAnim;
    m_pAnimationComponent->SetFrameTimeScale(1.0f);
    m_pAnimationComponent->SetAnimation(m_CurStrikeAnim);
    m_pAnimationComponent->ResetAnimation();
    Util::PlayRandomSoundFromList(low ? m_MagicLowSound : m_MagicHighSound);
}

// 0x4a4c80
void RauxMovesAIStateComponent::StartRun(double dx)
{
    m_Act = Act_Run;
    Face(dx);
    m_pAnimationComponent->SetAnimation(m_FastAdvanceAnim);
    m_pAnimationComponent->SetFrameTimeScale(0.25f);
}

// no way on that way: a wall, or no floor
bool RauxMovesAIStateComponent::FloorOrWallAhead(double dir)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const Point me = m_pPositionComponent->GetPosition();
    const double ahead = me.x + dir * 30.0;
    return pPhysics->VRayCast(Point(me.x, me.y - 20), Point(ahead, me.y - 20), CollisionFlag_Solid).foundIntersection ||
           !pPhysics->VRayCast(Point(ahead, me.y), Point(ahead, me.y + 120), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection;
}

// 0x44fe20 does nothing when there is no floor 100 px behind him (or a wall in the way)
bool RauxMovesAIStateComponent::JumpBackFits(double dx)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const Point me = m_pPositionComponent->GetPosition();
    const double x = me.x + (dx < 0 ? 1.0 : -1.0) * m_JumpBackDistance;
    if (pPhysics->VRayCast(Point(me.x, me.y - 20), Point(x, me.y - 20), CollisionFlag_Solid).foundIntersection ||
        !pPhysics->VRayCast(Point(x, me.y), Point(x, me.y + 120), CollisionFlag_Solid | CollisionFlag_Ground).foundIntersection)
    {
        return false;
    }
    // (StartFlight keeps him in his range)
    const int l = GetLeftPatrolBorder(), r = GetRightPatrolBorder();
    return !(l < r && (x < l || x > r));
}

bool RauxMovesAIStateComponent::ClawSwingsAtMe()
{
    ClawBlowStarts();
    return m_ClawWasAttacking;
}

void RauxMovesAIStateComponent::WolvingtonUpdate(uint32 msDiff, int zone, double dx)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const uint32 guid = m_pOwner->GetGUID();
    const Point vel = pPhysics->VGetVelocity(guid);
    auto stand = [&]() { pPhysics->VSetLinearSpeed(guid, Point(0, vel.y)); };
    auto walk = [&](double speed) { pPhysics->VSetLinearSpeed(guid, Point(m_Dir * speed / 75.0, vel.y)); };

    // 0x4a42e0: in any of his moves (every frame Claw swings)
    if (ClawSwingsAtMe() && (zone == 3 || zone == 4) && rand() % 100 < m_JumpBackChance && JumpBackFits(dx))
    {
        stand();
        Start(Act_JumpBack, dx);
        Util::PlayRandomSoundFromList(m_JumpBackSound);
        return;
    }

    // 0x44e880: Claw gone from all his zones for 0.5 s - LS_IDLE, once
    const bool out = zone == 5;
    if (out && !m_WasOut)
    {
        m_WasOut = true;
        stand();
        Start(Act_Idle, dx);
        return;
    }
    m_WasOut = out;

    switch (m_Act)
    {
        case Act_Idle:
            // 0x450a70: Claw back in a zone - LS_HOME; else after 2 s 1 in 201 a frame - pacing
            stand();
            if (zone >= 0 && zone <= 4) Home();
            else if (m_TimeLeft <= 0 && rand() % 201 == 1) StartPacing();
            return;

        case Act_Pacing:
        {
            // 0x450730: at an end of his way half the times LS_IDLE, else back
            if (zone >= 0 && zone <= 4) { stand(); Home(); return; }
            const double x = m_pPositionComponent->GetX();
            const int l = GetLeftPatrolBorder(), r = GetRightPatrolBorder();
            const bool atEnd = l < r && ((m_Dir < 0 && x <= l) || (m_Dir > 0 && x >= r));
            if (atEnd || FloorOrWallAhead(m_Dir))
            {
                if (rand() % 100 < 50) { stand(); Start(Act_Idle, dx); return; }
                m_Dir = -m_Dir;
                m_pRenderComponent->SetMirrored(m_Dir > 0);
            }
            walk(m_PacingSpeed);
            return;
        }

        case Act_Advance:
        case Act_FastAdvance:
        {
            // 0x4a4e20 / 0x450450
            if (zone < 0) { stand(); Home(); return; }
            Face(dx);
            m_Dir = dx < 0 ? -1.0 : 1.0;
            if (m_Act == Act_Advance)
            {
                if (zone == 0) { Start(Act_FastAdvance, dx); return; }
                if (zone >= 3) { stand(); Home(); return; }
                const int r = m_TickNow ? rand() % 1000 : -1;
                if (r >= 0 && r < 10) { stand(); StartMagic(dx); return; }
                if (r >= 10 && r < 20) { StartRun(dx); return; }
            }
            else
            {
                if (zone == 2) { Start(Act_Advance, dx); return; }
                if (zone == 3 || zone == 4) { stand(); Home(); return; }
            }
            if (FloorOrWallAhead(m_Dir)) { stand(); Home(); return; }   // (LS_IDLE, and LS_HOME a frame later)
            walk(m_Act == Act_Advance ? m_AdvanceSpeed : m_FastAdvanceSpeed);
            return;
        }

        case Act_MoveBack:
        {
            const double x = m_pPositionComponent->GetX();
            if (m_TimeLeft <= 0 || (m_Dir > 0 && x >= m_TargetX) || (m_Dir < 0 && x <= m_TargetX) || FloorOrWallAhead(m_Dir))
            {
                stand();
                Home();
                return;
            }
            walk(m_StepSpeed);
            return;
        }

        case Act_Run:
            // 0x4a4cc0
            if (zone < 0) { stand(); Home(); return; }
            if (zone == 3 || zone == 4)
            {
                stand();
                m_pAnimationComponent->SetFrameTimeScale(1.0f);
                Face(dx);
                const std::string duck = m_DuckStrikeAnim;   // always the uppercut
                m_DuckStrikeAnim.clear();
                Start(Act_Strike, dx);
                m_DuckStrikeAnim = duck;
                Util::PlayRandomSoundFromList(m_StrikeSound);
                return;
            }
            Face(dx);
            m_Dir = dx < 0 ? -1.0 : 1.0;
            if (FloorOrWallAhead(m_Dir)) stand();
            else walk(m_RunSpeed);
            return;

        case Act_Strike:
        case Act_Magic:
            break;

        default:
            stand();
            Home();
            return;
    }

    // a blow or a shot: its frame, then the end of the animation
    stand();
    if (m_Act == Act_Magic && zone >= 0) Face(dx);
    std::shared_ptr<Animation> pAnim = m_pAnimationComponent->GetCurrentAnimation();
    if (!pAnim || pAnim->GetName() != m_CurStrikeAnim)
    {
        Home();
        return;
    }
    const int frame = (int)pAnim->GetCurrentAnimationFrame()->idx;
    const Point me = m_pPositionComponent->GetPosition();
    if (!m_HitDone && frame >= (m_Act == Act_Magic ? m_MagicFrame : m_CurStrikeFrame))
    {
        m_HitDone = true;
        if (m_Act == Act_Magic)
        {
            // 0x4a48a0: 65 px in front of where he faced at the start, 10 px below his middle
            // (low) or 20 above it (high)
            if (m_MagicProto != ActorPrototype_None)
            {
                ActorTemplates::CreateActor_Projectile(m_MagicProto,
                    Point(me.x + (m_MagicRight ? 65 : -65), me.y + ((m_MagicK & 1) ? 10 : -20)),
                    m_MagicRight ? Direction_Right : Direction_Left, guid);
            }
        }
        else
        {
            const bool facingRight = m_pRenderComponent->IsMirrored();
            ActorTemplates::CreateAreaDamage(
                Point(me.x + (facingRight ? -1.0 : 1.0) * m_CurAttackOffset.x, me.y + m_CurAttackOffset.y), m_CurAttackSize,
                m_Damage, CollisionFlag_EnemyAIAttack, "Rectangle", DamageType_MeleeAttack,
                facingRight ? Direction_Right : Direction_Left, guid);
        }
    }
    if (m_HitDone && pAnim->IsAtLastAnimFrame()) m_LastFrameMs += (int)msDiff;
    else m_LastFrameMs = 0;
    const bool ended = (m_HitDone && frame < m_LastFrame) || m_TimeLeft <= 0 ||
        (m_HitDone && pAnim->IsAtLastAnimFrame() && m_LastFrameMs >= (int)pAnim->GetCurrentAnimationFrame()->duration);
    m_LastFrame = frame;
    if (!ended) return;
    if (m_Act == Act_Magic && m_MagicK != 3)
    {
        StartMagic(dx);
        return;
    }
    Home();
}
