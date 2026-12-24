#ifndef __STACKED_CRATE_COMPONENT_H__
#define __STACKED_CRATE_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "ControllerComponents/HealthComponent.h"

// CLAW.EXE "Crate" (0x434ac0): one crate of FrontStackedCrates / BackStackedCrates.
// It hangs where the level put it (the floor under it does not matter) and moves
// only when a crate below it breaks: it falls until it is 40 px above the next one
// left, or where the bottom crate stood, and bounces once.
class StackedCrateComponent : public ActorComponent, public HealthObserver
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    StackedCrateComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VPostInit() override;
    virtual TiXmlElement* VGenerateXml() override { return NULL; }

    virtual void VUpdate(uint32 msDiff) override;

    virtual void VOnHealthBelowZero(DamageType damageType, int sourceActorId) override;

private:
    bool IsSameStack(const StackedCrateComponent& other) const { return other.m_StackId == m_StackId && &other != this; }
    std::vector<shared_ptr<StackedCrateComponent>> FindStack() const;
    double GetY() const;

    int m_StackId;
    int m_Index;        // 0 = the bottom one
    int m_BottomY;      // where the bottom one stands

    bool m_IsBroken;
    bool m_IsFalling;
    double m_SpeedY;    // px/s
};

#endif
