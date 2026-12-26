#include "ExplodeableComponent.h"
#include "../../Scene/SceneNodes.h"
#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../GameApp/HapticFeedback.h"
#include "PositionComponent.h"
#include "PowderKegComponent.h"
#include "RenderComponent.h"
#include "AreaDamageComponent.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

#include "../ActorTemplates.h"

const char* ExplodeableComponent::g_Name = "ExplodeableComponent";

ExplodeableComponent::ExplodeableComponent()
    :
    m_ExplosionSize(Point(0, 0)),
    m_ExplodingTime(50),
    m_Damage(50),
    m_EnemyDamage(0),
    m_ExplosionTimeLeft(0),
    m_bExplosionPending(false)
{ }

ExplodeableComponent::~ExplodeableComponent()
{ }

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
    if (TiXmlElement* pElem = pData->FirstChildElement("EnemyDamage"))
    {
        m_EnemyDamage = std::stoi(pElem->GetText());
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
    // CLAW.EXE: every keg has its own fuse from the moment it is hit - a row
    // shot in the middle goes off both ways at once.
    if (!m_bExplosionPending) return;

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
}

void ExplodeableComponent::Explode()
{
    m_bExplosionPending = false;
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    assert(pPositionComponent);

    // Haptic feedback for explosion
    HapticFeedback::Trigger(HapticPreset::Explosion);
    // CLAW.EXE 0x471680: an exploding powder keg shakes the screen for 0.5 s
    CameraNode::Shake(500);

    Point center = pPositionComponent->GetPosition();
    if (auto pKeg = MakeStrongPtr(m_pOwner->GetComponent<PowderKegComponent>(PowderKegComponent::g_Name)))
    {
        // CLAW.EXE: the rectangle of the explosion's third picture, from 99 px
        // above the floor to 8 px below it, 41 px to one side and 50 to the
        // other (a keg that flew has a lower box: its middle is lower)
        auto pRender = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>());
        center += Point(pRender && pRender->IsMirrored() ? -4.5 : 4.5, pKeg->HasLowBox() ? -25.5 : -21.5);
    }

    StrongActorPtr pArea = ActorTemplates::CreateAreaDamage(
        center,
        m_ExplosionSize,
        m_Damage,
        CollisionFlag_Explosion,
        "Rectangle",
        DamageType_Explosion,
        Direction_None,
        m_pOwner->GetGUID());
    if (m_EnemyDamage > 0 && pArea)
    {
        if (auto pDamage = MakeStrongPtr(pArea->GetComponent<AreaDamageComponent>(AreaDamageComponent::g_Name)))
        {
            pDamage->SetEnemyDamage(m_EnemyDamage);
        }
    }
}