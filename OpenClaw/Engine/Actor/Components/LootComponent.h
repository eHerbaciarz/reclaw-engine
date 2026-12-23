#ifndef __LOOT_COMPONENT_H__
#define __LOOT_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "ControllerComponents/HealthComponent.h"

class LootComponent : public ActorComponent, public HealthObserver
{
public:
    LootComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }
    virtual void VPostInit() override;

    virtual bool VInit(TiXmlElement* pData) override;
    virtual TiXmlElement* VGenerateXml() override;

    virtual void VOnHealthBelowZero(DamageType damageType, int sourceActorId) override;

    const std::vector<PickupType>* const GetLoot() { return &m_Loot; }

private:
    // CLAW.EXE throws the content differently depending on what broke
    enum ThrowStyle
    {
        ThrowStyle_Default,     // enemies, stacked crates (0x42fc10)
        ThrowStyle_Crate,       // FrontCrate, BehindCrate (0x4751a0)
        ThrowStyle_Statue       // FrontStatue, BehindStatue (0x40faa0)
    };

    Point GetThrowSpeed(int itemIdx, int itemCount) const;     // px/s

    std::vector<PickupType> m_Loot;
    int m_LootSoundChance;
    ThrowStyle m_ThrowStyle;
};

#endif