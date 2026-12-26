#ifndef __SAW_BLADE_COMPONENT_H__
#define __SAW_BLADE_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"

#include "AnimationComponent.h"
#include "FloorSpikeComponent.h"

class DamageAuraComponent;
class SawBladeComponent : public ActorComponent, public AnimationObserver
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    SawBladeComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VPostInit() override;
    virtual void VPostPostInit() override;
    virtual void VUpdate(uint32 msDiff) override;

    virtual void VOnAnimationLooped(Animation* pAnimation) override;
    virtual void VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame) override;

private:
    // XML Data
    std::string m_UpAnimName;
    std::string m_DownAnimName;
    std::string m_SpinAnimName;
    int m_ActiveFrameIdx;
    int m_DeactivateFrameIdx;
    int m_TimeOff;
    int m_StartDelay;

    // State
    AnimationComponent* m_pAnimationComponent;
    DamageAuraComponent* m_pDamageAuraComponent;
    void PlaySawSound(const std::string& path);
    enum Phase { Phase_Off, Phase_Up, Phase_On, Phase_Down };
    int m_TimeOn = 1500;
    std::string m_UpSound, m_DownSound;
    TrapClock m_Clock;                  // CLAW.EXE 0x4640a0: the clock of the floor spikes
    int m_Phase = Phase_Off;
};

#endif