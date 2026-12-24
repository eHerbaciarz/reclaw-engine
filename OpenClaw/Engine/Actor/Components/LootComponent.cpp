#include "LootComponent.h"
#include "../ActorTemplates.h"
#include "PositionComponent.h"
#include "PhysicsComponent.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../Physics/ClawPhysics.h"
#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

const char* LootComponent::g_Name = "LootComponent";

LootComponent::LootComponent()
    : 
    m_LootSoundChance(0),
    m_ThrowStyle(ThrowStyle_Default)
{

}

bool LootComponent::VInit(TiXmlElement* pData)
{
    assert(pData != NULL);

    for (TiXmlElement* pElem = pData->FirstChildElement("Item");
        pElem; pElem = pElem->NextSiblingElement("Item"))
    {
        PickupType loot = PickupType(std::stoi(pElem->GetText()));
        
        if (!(loot >= PickupType_Default && loot < PickupType_Max))
        {
            // (custom levels: only this item is left out, not the whole level)
            LOG_ERROR("Conflicting pickup: " + ToStr((int)loot));
            continue;
        }

        m_Loot.push_back(loot);
    }

    ParseValueFromXmlElem(&m_LootSoundChance, pData->FirstChildElement("LootSoundChance"));

    std::string throwStyle;
    ParseValueFromXmlElem(&throwStyle, pData->FirstChildElement("ThrowStyle"));
    if (throwStyle == "Crate") { m_ThrowStyle = ThrowStyle_Crate; }
    else if (throwStyle == "Statue") { m_ThrowStyle = ThrowStyle_Statue; }

    return true;
}

void LootComponent::VPostInit()
{
    shared_ptr<HealthComponent> pHealthComponent = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name));
    if (pHealthComponent)
    {
        pHealthComponent->AddObserver(this);
    }
    else
    {
        assert(false && "Loot component without health component. Is this intentional ?");
    }
}

TiXmlElement* LootComponent::VGenerateXml()
{
    TiXmlElement* baseElement = new TiXmlElement(VGetName());

    //

    return baseElement;
}

Point LootComponent::GetThrowSpeed(int itemIdx, int itemCount) const
{
    if (m_ThrowStyle == ThrowStyle_Crate)
    {
        return Point(0, -300);
    }

    // Several items: a fan, 25 px/s apart. A single one: any direction (a statue: nearly straight up)
    int speedX = (itemCount * -25) / 2 + itemIdx * 25;
    if (itemCount == 1 && m_ThrowStyle == ThrowStyle_Default)
    {
        speedX = Util::GetRandomNumber(-200, 200);
    }

    return Point(speedX, -Util::GetRandomNumber(200, 500));
}

void LootComponent::VOnHealthBelowZero(DamageType damageType, int sourceActorId)
{
    const int itemCount = (int)m_Loot.size();
    for (int itemIdx = 0; itemIdx < itemCount; ++itemIdx)
    {
        const PickupType item = m_Loot[itemIdx];
        shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
        assert(pPositionComponent);

        Point position = pPositionComponent->GetPosition();
        if (m_ThrowStyle != ThrowStyle_Default)
        {
            position.y -= 24;       // CLAW.EXE 0x473370
        }

        StrongActorPtr pLoot = ActorTemplates::CreateActorPickup(item, position, false);
        if (!pLoot) { continue; }   // (nothing ReClaw can make: a curse)
        const Point speed = GetThrowSpeed(itemIdx, itemCount);
        g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(pLoot->GetGUID(),
            Point(speed.x / METERS_TO_PIXELS, speed.y / METERS_TO_PIXELS));
    }

    int randChance = Util::GetRandomNumber(1, 100);
    if (!m_Loot.empty() && randChance <= m_LootSoundChance)
    {
        SoundInfo sound(SOUND_GAME_TREASURE_RARE_SPAWNED);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(sound)));
    }

    m_Loot.clear();
};