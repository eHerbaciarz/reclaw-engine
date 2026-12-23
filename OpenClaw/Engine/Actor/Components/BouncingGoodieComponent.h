#ifndef __BOUNCING_GOODIE_COMPONENT_H__
#define __BOUNCING_GOODIE_COMPONENT_H__

#include "../../SharedDefines.h"
#include "../ActorComponent.h"

// CLAW.EXE "BouncingGoodie" (0x40ebb0): treasure thrown out of a crate, statue or
// enemy. Each landing halves its speed and plays a sound, the fourth one ends
// the flight. Sideways it keeps its speed, a wall turns it back at half speed.
// Works on speed changes only, so it is the same with Box2D and the tiles physics.
class BouncingGoodieComponent : public ActorComponent
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    BouncingGoodieComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override { return true; }
    virtual TiXmlElement* VGenerateXml() override { return NULL; }

    virtual void VUpdate(uint32 msDiff) override;

private:
    double m_LastSpeedX;    // px/s, after the last update
    double m_LastSpeedY;
    int m_LandingCount;
};

#endif
