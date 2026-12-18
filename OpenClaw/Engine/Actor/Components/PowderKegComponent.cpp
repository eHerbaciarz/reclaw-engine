#include <algorithm>
#include "PowderKegComponent.h"
#include "PositionComponent.h"
#include "RenderComponent.h"
#include "AnimationComponent.h"
#include "ControllerComponents/HealthComponent.h"
#include "EnemyAI/EnemyAIComponent.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../Events/Events.h"
#include "../../Events/EventMgr.h"

const char* PowderKegComponent::g_Name = "PowderKegComponent";

namespace
{
    // Gravity of a flying keg (the keg lying on the ground uses its XML value).
    // Measured on the original (La Roca): the keg goes ~100 px above Claw's
    // hands and lands ~180 px away after ~0.8 s - a high, short arc.
    const float kThrownGravityScale = 2.2f;
    // Minimum flight time before hitting something counts (the keg starts
    // right next to Claw and may touch the floor he stands on).
    const int kArmTimeMs = 60;
    // A sudden change of velocity this big (relative to the throw speed)
    // means the keg hit something solid.
    const double kImpactFactor = 0.45;
    const int kMaxFlightTimeMs = 5000;
}

PowderKegComponent::PowderKegComponent()
    :
    m_State(KegState_Idle),
    m_CarrierId(0),
    m_FlightTime(0)
{
}

// the kegs being carried (by actor id: an actor may go away between steps)
static std::vector<uint32> s_CarriedKegs;

void PowderKegComponent::FollowCarriersAfterPhysics()
{
    if (s_CarriedKegs.empty() || !g_pApp->GetGameLogic()) return;
    for (size_t i = 0; i < s_CarriedKegs.size();)
    {
        StrongActorPtr pActor = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(s_CarriedKegs[i]));
        shared_ptr<PowderKegComponent> pKeg = pActor ? MakeStrongPtr(pActor->GetComponent<PowderKegComponent>(PowderKegComponent::g_Name)) : nullptr;
        if (!pKeg || pKeg->m_State != KegState_Carried)
        {
            s_CarriedKegs.erase(s_CarriedKegs.begin() + i);
            continue;
        }
        pKeg->FollowCarrier(pKeg->CarrierCrouches());
        ++i;
    }
}

bool PowderKegComponent::CanBeLifted() const
{
    if (m_State != KegState_Idle)
    {
        return false;
    }
    shared_ptr<HealthComponent> pHealth = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name));
    return !pHealth || pHealth->GetCurrentHealth() > 0;
}

void PowderKegComponent::MoveTo(const Point& position)
{
    g_pApp->GetGameLogic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(), position);
    m_pOwner->GetPositionComponent()->SetPosition(position);
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(m_pOwner->GetGUID(), position)));
}

void PowderKegComponent::ShowFrame(int imageId)
{
    if (m_ShownFrame == imageId)
    {
        return;
    }
    m_ShownFrame = imageId;
    if (auto pRender = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>()))
    {
        char name[16];
        snprintf(name, sizeof(name), "frame%03d", imageId);
        pRender->SetImage(name);
    }
}

void PowderKegComponent::OnLifted(uint32 carrierId)
{
    ShowFrame(1);
    m_State = KegState_Carried;
    m_CarrierId = carrierId;
    g_pApp->GetGameLogic()->VGetGamePhysics()->VDeactivate(m_pOwner->GetGUID());
    if (std::find(s_CarriedKegs.begin(), s_CarriedKegs.end(), m_pOwner->GetGUID()) == s_CarriedKegs.end())
        s_CarriedKegs.push_back(m_pOwner->GetGUID());
    FollowCarrier(true);
}

void PowderKegComponent::Throw(const Point& position, const Point& velocity, float gravityScale)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    MoveTo(position);
    pPhysics->VActivate(m_pOwner->GetGUID());
    // In flight the keg tumbles mostly on its side (frames 14-17): its box
    // is the lying keg's, 44 x 40, not the standing keg's 44 x 59 - that
    // one reached ~15 px above the picture and caught ceilings the keg in
    // CLAW.EXE flies under (MK's recording 07.12, level 1).
    pPhysics->VSetBoxSize(m_pOwner->GetGUID(), Point(44, 40));
    pPhysics->VSetGravityScale(m_pOwner->GetGUID(), gravityScale >= 0.0f ? gravityScale : kThrownGravityScale);
    pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), velocity);

    m_State = KegState_Thrown;
    m_FlightTime = 0;
    m_ThrowVelocity = velocity;
    m_LastVelocity = velocity;
    m_CeilingBounces = 0;
    // (turned to the way it flies, as it was in his hands)
    if (auto pRender = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>()))
    {
        if (fabs(velocity.x) > 0.001) pRender->SetMirrored(velocity.x < 0);
    }
}

void PowderKegComponent::Drop(const Point& position)
{
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    MoveTo(position);
    pPhysics->VActivate(m_pOwner->GetGUID());
    pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));

    m_State = KegState_Idle;
    m_CarrierId = 0;
    ShowFrame(1);
}

bool PowderKegComponent::CarrierCrouches()
{
    StrongActorPtr pCarrier = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(m_CarrierId));
    auto pAnim = pCarrier ? MakeStrongPtr(pCarrier->GetComponent<AnimationComponent>(AnimationComponent::g_Name)) : nullptr;
    if (!pAnim || !pAnim->GetCurrentAnimation())
    {
        return false;
    }
    const std::string anim = pAnim->GetCurrentAnimationName();
    return (anim == "lift" || anim == "ducklift") && pAnim->GetCurrentAnimation()->GetCurrentAnimationFrame()->idx == 0;
}

void PowderKegComponent::FollowCarrier(bool crouch)
{
    StrongActorPtr pCarrier = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(m_CarrierId));
    if (!pCarrier || !pCarrier->GetPositionComponent())
    {
        Drop(m_pOwner->GetPositionComponent()->GetPosition());
        return;
    }
    // CLAW.EXE (recording 07.12, both games side by side): while Claw
    // crouches to lift it the keg stands upright in front of his chest,
    // 31 px forward and 25 px up; once his arms are up it lies on its side
    // above his head, 10 px behind his middle.
    double facing = 1.0;
    if (auto pRender = MakeStrongPtr(pCarrier->GetComponent<ActorRenderComponent>()))
    {
        facing = pRender->IsMirrored() ? -1.0 : 1.0;
    }
    // Winding up (frame044, leaning back): his hands are ~5 px further back
    // and 1.5 px lower than in frame043 (the PIDs' offsets in CLAW.REZ).
    bool windup = false;
    if (auto pAnim = MakeStrongPtr(pCarrier->GetComponent<AnimationComponent>(AnimationComponent::g_Name)))
    {
        windup = pAnim->GetCurrentAnimation() && pAnim->GetCurrentAnimationName() == "reclaw_liftwindup";
    }
    const Point offset = crouch ? Point(31.0 * facing, -25.0)
                       : windup ? Point(-15.0 * facing, GetCarryOffset().y + 1.5)
                                : Point(-10.0 * facing, GetCarryOffset().y);
    MoveTo(pCarrier->GetPositionComponent()->GetPosition() + offset);
    ShowFrame(crouch ? 1 : 14);
    // CLAW.EXE turns the keg with Claw (it lies the other way round when he
    // faces left)
    if (auto pKegRender = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>()))
    {
        pKegRender->SetMirrored(facing < 0);
    }
}

void PowderKegComponent::Explode()
{
    m_State = KegState_Idle;
    shared_ptr<HealthComponent> pHealth = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name));
    if (pHealth && pHealth->GetCurrentHealth() > 0)
    {
        pHealth->AddHealth(-(pHealth->GetCurrentHealth() + 1000), DamageType_Explosion,
            m_pOwner->GetPositionComponent()->GetPosition(), m_CarrierId);
    }
    m_CarrierId = 0;
}

void PowderKegComponent::VUpdate(uint32 msDiff)
{
    if (m_State == KegState_Carried)
    {
        FollowCarrier(CarrierCrouches());
        return;
    }
    if (m_State == KegState_Thrown)
    {
        // spins: 14, 16, 15, 17, 150 ms each
        static const int kSpin[] = { 14, 16, 15, 17 };
        ShowFrame(kSpin[(m_FlightTime / 150) % 4]);
    }
    if (m_State != KegState_Thrown)
    {
        return;
    }

    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    m_FlightTime += msDiff;

    Point velocity = pPhysics->VGetVelocity(m_pOwner->GetGUID());
    Point change(velocity.x - m_LastVelocity.x, velocity.y - m_LastVelocity.y);
    m_PrevVelocity = m_LastVelocity;
    m_LastVelocity = velocity;

    if (m_FlightTime < kArmTimeMs)
    {
        return;
    }

    double throwSpeed = std::max(1.0, (double)m_ThrowVelocity.Length());
    // A ceiling: it was going up and now does not, its sideways speed kept.
    // CLAW.EXE bounces the keg off it (it flies on, downwards) - it blows up
    // on the floor, a wall or an enemy (MK's recording 07.12).
    if (m_PrevVelocity.y < -0.05 * throwSpeed && velocity.y > m_PrevVelocity.y + kImpactFactor * throwSpeed * 0.5 &&
        fabs(velocity.x - m_PrevVelocity.x) < 0.25 * std::max(0.05 * throwSpeed, fabs(m_PrevVelocity.x)) &&
        m_CeilingBounces < 3)
    {
        ++m_CeilingBounces;
        const Point bounced(m_PrevVelocity.x, -0.5 * m_PrevVelocity.y);
        pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), bounced);
        m_LastVelocity = bounced;
        return;
    }
    if (change.Length() > kImpactFactor * throwSpeed ||
        velocity.Length() < 0.05 * throwSpeed ||
        m_FlightTime > kMaxFlightTimeMs)
    {
        Explode();
        return;
    }

    // Enemies do not collide with kegs in the physics world, so check them here.
    SDL_Rect keg = pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    for (const auto& kv : g_pApp->GetGameLogic()->GetActorMap())
    {
        const StrongActorPtr& pActor = kv.second;
        if (!pActor || pActor.get() == m_pOwner.get())
        {
            continue;
        }
        shared_ptr<EnemyAIComponent> pEnemy = MakeStrongPtr(pActor->GetComponent<EnemyAIComponent>(EnemyAIComponent::g_Name));
        if (!pEnemy || pEnemy->IsDead())
        {
            continue;
        }
        SDL_Rect enemy = pPhysics->VGetAABB(pActor->GetGUID(), true);
        if (SDL_HasIntersection(&keg, &enemy))
        {
            Explode();
            return;
        }
    }
}

void PowderKegComponent::VOnStateRestored()
{
    if (m_State == KegState_Carried)
    {
        g_pApp->GetGameLogic()->VGetGamePhysics()->VDeactivate(m_pOwner->GetGUID());
        FollowCarrier(CarrierCrouches());
    }
}
