#ifndef __POWDER_KEG_COMPONENT_H__
#define __POWDER_KEG_COMPONENT_H__

// Powder kegs Claw can lift, carry over his head and throw (the original
// game's "lift" action). A thrown or dropped keg explodes when it lands
// (CLAW.EXE: not on a wall or an enemy); the explosion itself is done by the keg's
// HealthComponent / ExplodeableComponent / DestroyableComponent, exactly as
// when a keg is shot.

#include "../../SharedDefines.h"
#include "../ActorComponent.h"

class PowderKegComponent : public ActorComponent
{
public:
    enum KegState
    {
        KegState_Idle,
        KegState_Carried,
        KegState_Thrown,
        KegState_Dropped    // let go (Claw hurt ...): falls and explodes on the floor
    };

    PowderKegComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* pData) override { return true; }
    virtual void VUpdate(uint32 msDiff) override;

    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;
    virtual void VOnStateRestored() override;

    bool CanBeLifted() const;

    // After the physics step: every carried keg goes to its carrier's new
    // position (from its own update it followed the position of the step
    // before - the keg shook against Claw's hands as he walked).
    static void FollowCarriersAfterPhysics();
    bool IsCarried() const { return m_State == KegState_Carried; }

    // Claw picked the keg up: it is taken out of the physics world and
    // follows the carrier.
    void OnLifted(uint32 carrierId);
    // Thrown from `position` with `velocity` (Box2D units, like projectiles).
    // gravityScale < 0: the default flight gravity.
    void Throw(const Point& position, const Point& velocity, float gravityScale = -1.0f);
    // Let go at `position` (carrier got hurt, climbed...): it falls from there
    // and explodes on the floor (CLAW.EXE LS_DROPPED, 0x471810 / 0x4717d0).
    void Drop(const Point& position);
    // it has flown: the lower box of the lying keg
    bool HasLowBox() const { return m_bLowBox; }

    // Offset of the keg from the carrier's position while carried above his
    // head (CLAW.EXE, measured on a recording: on its side, 60 px up and
    // 10 px behind his middle).
    static Point GetCarryOffset() { return Point(0, -60); }
    // Where the throw starts (x: forward): CLAW.EXE throws it from where he
    // holds it winding up, 14 px behind his middle (0x41c8a9, 0x441970).
    static Point GetThrowOffset() { return Point(-14, -58); }

private:
    // crouch: the first frame of the lift (frame042) - the keg upright in
    // front of his chest instead of on its side above his head
    void FollowCarrier(bool crouch);
    bool CarrierCrouches();
    void Explode();
    void LetFly(const Point& position, const Point& velocity, float gravityScale);
    void MoveTo(const Point& position);

    // CLAW.EXE LEVEL_POWDERKEG LIFTED / LIFTED2 / THROWN: upright while
    // being lifted, on its side above Claw's head, spinning in flight.
    void ShowFrame(int imageId);
    int m_ShownFrame = 0;
    KegState m_State;
    uint32 m_CarrierId;
    int m_FlightTime;
    Point m_LastVelocity;
    Point m_PrevVelocity;      // the velocity before the last step
    int m_CeilingBounces = 0;
    bool m_bLowBox = false;
    Point m_ThrowVelocity;
};

#endif
