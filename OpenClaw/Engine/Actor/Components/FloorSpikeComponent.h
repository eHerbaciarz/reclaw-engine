#ifndef __FLOOR_SPIKE_COMPONENT_H__
#define __FLOOR_SPIKE_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "AnimationComponent.h"
#include "AuraComponents/AuraComponent.h"

// CLAW.EXE 0x4a2010, 0x4a2050: spikes and saws go by a common clock - up while
// (time - delay) % (on + off) <= on
class TrapClock
{
public:
    void Init(int delay, int on, int off) { m_On = on; m_Period = on + off; m_Ms = 4 * m_Period - delay % m_Period; }
    void Update(int msDiff) { m_Ms = (m_Ms + msDiff) % m_Period; }
    bool IsOn() const { return m_Ms % m_Period <= m_On; }
    int m_Ms = 0;
private:
    int m_On = 0, m_Period = 1;
};

class DamageAuraComponent;
class FloorSpikeComponent : public ActorComponent, public AnimationObserver
{
public:
    FloorSpikeComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override;
    virtual void VPostInit() override;
    virtual void VUpdate(uint32 msDiff) override;
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    virtual TiXmlElement* VGenerateXml() override { assert(false && "Unimplemented"); return NULL; }

    void VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame) override;

private:
    // XML Data
    int m_ActiveFrameIdx;
    int m_StartDelay;
    int m_TimeOn;
    int m_TimeOff;
    std::string m_ActivateSound;
    std::string m_DeactivateSound;

    // Internal state
    DamageAuraComponent* m_pDamageAuraComponent;

    // CLAW.EXE 0x463db0 (the goo vents, without on / off times, just play their animation)
    enum Phase { Phase_Off, Phase_Up, Phase_On, Phase_Down };
    void PlaySpikeSound(const std::string& path);
    bool m_bClocked = false;
    TrapClock m_Clock;
    int m_Phase = Phase_Off;
    int m_PhaseMs = 0;
    int m_StepMs = 100;                 // GAME_FORWARD100 / GAME_BACKWARD100
    AnimationComponent* m_pAnimationComponent = nullptr;
};

#endif