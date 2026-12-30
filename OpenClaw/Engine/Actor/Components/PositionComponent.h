#ifndef POSITIONCOMPONENT_H_
#define POSITIONCOMPONENT_H_

#include "../../SharedDefines.h"
#include "../ActorComponent.h"

class PositionComponent : public ActorComponent
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* data) override;
    virtual TiXmlElement* VGenerateXml() override;

    // API
    inline Point GetPosition() const { return &m_Position; } 
    inline PointCoord GetX() const { return m_Position.x; }
    inline PointCoord GetY() const { return m_Position.y; }
    inline void SetPosition(PointCoord x, PointCoord y) { m_Position.Set(x, y); }
    inline void SetPosition(const Point &newPos) { m_Position = newPos; }
    inline void SetX(PointCoord x) { m_Position.x = x; }
    inline void SetY(PointCoord y) { m_Position.y = y; }

private:
    Point m_Position;
};

#endif
