#include "ExplodeableComponent.h"
#include "../../Scene/SceneNodes.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../GameApp/HapticFeedback.h"
#include "PositionComponent.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

#include "../ActorTemplates.h"

#include <algorithm>
#include <vector>

namespace
{
    std::vector<ExplodeableComponent*> g_PendingExplosionQueue;
}

const char* ExplodeableComponent::g_Name = "ExplodeableComponent";

ExplodeableComponent::ExplodeableComponent()
    :
    m_ExplosionSize(Point(0, 0)),
    m_ExplodingTime(50),
    m_Damage(50),
    m_ExplosionTimeLeft(0),
    m_bExplosionPending(false)
{ }

ExplodeableComponent::~ExplodeableComponent()
{
    auto it = std::find(g_PendingExplosionQueue.begin(), g_PendingExplosionQueue.end(), this);
    if (it != g_PendingExplosionQueue.end()) g_PendingExplosionQueue.erase(it);
}

bool ExplodeableComponent::VInit(TiXmlElement* pData)
{
    assert(pData != NULL);

    if (TiXmlElement* pElem = pData->FirstChildElement("ExplosionSize"))
    {
        pElem->Attribute("width", &m_ExplosionSize.x);
        pElem->Attribute("height", &m_ExplosionSize.y);
    }
    if (TiXmlElement* pElem = pData->FirstChildElement("ExplodingTime"))
    {
        m_ExplodingTime = std::stoi(pElem->GetText());
    }
    if (TiXmlElement* pElem = pData->FirstChildElement("Damage"))
    {
        m_Damage = std::stoi(pElem->GetText());
    }

    assert(m_ExplodingTime > 0);
    assert(!m_ExplosionSize.IsZero());

    return true;
}

void ExplodeableComponent::VPostInit()
{
    shared_ptr<HealthComponent> pHealthComponent =
        MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name));
    // If there is no health component then the object cannot explode
    assert(pHealthComponent);
    if (pHealthComponent)
    {
        pHealthComponent->AddObserver(this);
    }
}

TiXmlElement* ExplodeableComponent::VGenerateXml()
{
    TiXmlElement* baseElement = new TiXmlElement(VGetName());

    return baseElement;
}

void ExplodeableComponent::VUpdate(uint32 msDiff)
{
    if (!m_bExplosionPending || g_PendingExplosionQueue.empty() || g_PendingExplosionQueue.front() != this) return;

    if (msDiff < static_cast<uint32>(m_ExplosionTimeLeft))
    {
        m_ExplosionTimeLeft -= static_cast<int32>(msDiff);
        return;
    }

    m_ExplosionTimeLeft = 0;
    Explode();
}

void ExplodeableComponent::VOnHealthBelowZero(DamageType damageType, int sourceActorId)
{
    if (m_bExplosionPending) return;
    m_bExplosionPending = true;
    m_ExplosionTimeLeft = m_ExplodingTime;
    g_PendingExplosionQueue.push_back(this);
}

void ExplodeableComponent::Explode()
{
    auto pending = std::find(g_PendingExplosionQueue.begin(), g_PendingExplosionQueue.end(), this);
    if (pending != g_PendingExplosionQueue.end()) g_PendingExplosionQueue.erase(pending);
    m_bExplosionPending = false;
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    assert(pPositionComponent);

    // Haptic feedback for explosion
    HapticFeedback::Trigger(HapticPreset::Explosion);
    // CLAW.EXE 0x471680: an exploding powder keg shakes the screen for 0.5 s
    CameraNode::Shake(500);

    ActorTemplates::CreateAreaDamage(
        pPositionComponent->GetPosition(),
        m_ExplosionSize,
        m_Damage,
        CollisionFlag_Explosion,
        "Circle",
        DamageType_Explosion,
        Direction_None,
        m_pOwner->GetGUID(),
        Point(0, 40));
}