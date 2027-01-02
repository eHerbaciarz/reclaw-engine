#ifndef PHYSICSCOMPONENT_H_
#define PHYSICSCOMPONENT_H_

#include <memory>
#include <Box2D/Box2D.h>
#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "../Actor.h"

class ControllableComponent;
class PhysicsComponent : public ActorComponent
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    PhysicsComponent();
    virtual ~PhysicsComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* data) override;
    virtual TiXmlElement* VGenerateXml() override;
    virtual void VPostInit() override;
    virtual void VPostPostInit() override;

    static bool UsesFootProbes(const std::string& actorName);
    static RaycastResult ProbeFeet(IGamePhysics& physics, const Point& from, const Point& to);

    virtual void VUpdate(uint32 msDiff) override;

    void Destroy() { m_pPhysics->VRemoveActor(m_pOwner->GetGUID()); }

    void SetControllableComponent(ControllableComponent* pComp);

    Direction GetDirection() { return m_Direction; }
    void SetDirection(Direction newDirection);

    bool CanBounce() const { return m_CanBounce; }
    void SetCanBounce(bool canBounce) { m_CanBounce = canBounce; }

    bool CanJump() const { return m_CanJump; }
    void SetCanJump(bool canJump) { m_CanJump = canJump; }

    int32 GetMaxJumpHeight() const { return m_MaxJumpHeight; }
    void SetMaxJumpHeight(int32 maxJumpHeight);

    void SetGravityScale(float gravityScale) { m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), gravityScale); }
    float GetGravityScale() { return m_GravityScale; }
    void RestoreGravityScale() { m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale); }
    float GetFriction() { return m_Friction; }
    float GetDensity() { return m_Density; }

    Point GetBodySize() const { return m_pActorBodyDef ? m_pActorBodyDef->size : m_MadeBodySize; }
    bool IsCrate() const { return m_IsCrate; }
    double GetBodyWidth() const { return GetBodySize().x; }
    double GetBodyHeight() const { return GetBodySize().y; }

    void SetCurrentSpeed(Point speed) { m_CurrentSpeed = speed; }
    void SetConstantSpeed(Point speed) { m_ConstantSpeed = speed; }
    bool HasConstantSpeed() { return m_HasConstantSpeed; }
    void StopMovement() { m_CurrentSpeed = 0; m_ConstantSpeed = 0; }

    void RequestClimb(Point climbMovement);

    void OnBeginFootContact();
    void OnEndFootContact();
    void OnStartFalling();
    void OnStartJumping();

    void OnAttachedToRope();
    void OnDetachedFromRope();

    int32 GetNumFootContacts() { return m_NumFootContacts; }
    bool IsOnGround() { return m_NumFootContacts > 0; }
    bool IsInAir() { return m_IsFalling || m_IsJumping; }
    bool IsFalling() { return m_IsFalling; }
    bool IsJumping() { return m_IsJumping; }
    bool IsClimbing() { return m_IsClimbing; }
    int GetRunMs() const { return (int)m_RunMs * (m_RunDir < 0 ? -1 : 1); }   // (tester) run build-up, < 0: to the left
    bool IsOnLadder() { return m_OverlappingLaddersList.size() > 0; }
    Point GetClimbingSpeed() { return m_ClimbingSpeed; }

    void SetFalling(bool falling);
    void SetJumping(bool jumping);

    void AddJumpHeight(float deltaHeight) { m_HeightInAir += deltaHeight; }
    float GetHeightInAir() { return m_HeightInAir; }
    void SetHeightInAir(float heightInAir) { m_HeightInAir = heightInAir; }

    void AddFallHeight(float deltaFallHeight) { m_FallHeight += deltaFallHeight; }
    void SetFallHeight(float fallHeight) { m_FallHeight = fallHeight; }
    float GetFallHeight() { return m_FallHeight; }

    void SetForceFall();

    bool AttachToLadder();

    bool CheckOverlap(FixtureType withWhatFixture);

    void SetExternalSourceSpeed(const Point& externalSpeed) { m_ExternalSourceSpeed = externalSpeed; }
    void SetMovingPlatformContact(b2Contact* pContact) { m_pMovingPlatformContact = pContact; }
    bool IsOnMovingPlatform() const { return m_pMovingPlatformContact != NULL; }

    // Communication with IGamePhysics
    Point GetVelocity() { return m_pPhysics->VGetVelocity(m_pOwner->GetGUID()); }
    void SetVelocity(Point velocity) { m_pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), velocity); }
    
    void ApplyLinearImpulse(Point impulse) { m_pPhysics->VApplyLinearImpulse(m_pOwner->GetGUID(), impulse); }
    void ApplyForce(Point force) { m_pPhysics->VApplyForce(m_pOwner->GetGUID(), force); }

    bool IsAwake() { return m_pPhysics->VIsAwake(m_pOwner->GetGUID()); }

    void SetIsForcedUp(bool isForcedUp, int forcedUpHeight);
    bool GetIsForcedUp() { return m_bIsForcedUp; }

    void AddOverlappingLadder(const b2Fixture* ladder) { m_OverlappingLaddersList.push_back(ladder); }
    void RemoveOverlappingLadder(const b2Fixture* ladder);

    void AddOverlappingGround(const b2Fixture* pGround);
    void RemoveOverlappingGround(const b2Fixture* pGround);
    // Standing on an actor's platform (a peg, an elevator...) rather than on tiles
    bool IsStandingOnActor() const;

    void AddOverlappingKinematicBody(const b2Body* pBody);
    void RemoveOverlappingKinematicBody(const b2Body* pBody);

    void SetTopLadderContact(b2Contact* pContact) { m_pTopLadderContact = pContact; }
    b2Contact* GetTopLadderContact() { return m_pTopLadderContact; }

    void SetExternalConveyorBeltSpeed(const Point& extSpeed) { m_ExternalConveyorBeltSpeed = extSpeed; }

private:
    // Configurable data read from XML
    bool m_CanClimb;
    bool m_CanBounce;
    bool m_CanJump;
    int32 m_MaxJumpHeight;
    float m_GravityScale;
    float m_Friction;
    float m_Density;

    Point m_BodySize;
    int32 m_NumFootContacts;

    bool m_IsClimbing;
    // Claw climbed out over the top of a ladder and Up is still held: Up does not take
    // him onto the ladder again (CLAW.EXE: he stands there; ReClaw sank a few px, which
    // took him below the "on top" tolerance and onto the ladder for a moment)
    bool m_UpHeldSinceLadderTop = false;
    float m_LastLadderTopY = 0.0f;        // top of the ladder last climbed (for the step off it)
    bool m_IsStopped;
    bool m_IsRunning;
    Direction m_Direction;

    bool m_IsFalling;
    bool m_IsJumping;
    float m_HeightInAir;

    float m_FallHeight;

    bool m_HasConstantSpeed;
    Point m_ConstantSpeed;

    Point m_CurrentSpeed;
    Point m_ExternalSourceSpeed;
    Point m_ExternalConveyorBeltSpeed;

    Point m_ClimbingSpeed;

    // Hackerino to prevent loop jumping with space pressed
    bool m_IgnoreJump;

    ControllableComponent* m_pControllableComponent;

    shared_ptr<IGamePhysics> m_pPhysics;

    int m_DoNothingTimeout;

    // Actor body definition for physics body creation
    std::unique_ptr<ActorBodyDef> m_pActorBodyDef{ new ActorBodyDef() };
    Point m_MadeBodySize;           // (small consoles: all that is kept of it once the body exists)
    bool m_bClampToGround;
    bool m_IsCrate = false;

    // Spring caused us to go up
    bool m_bIsForcedUp;
    int m_ForcedUpHeight;

    b2Contact* m_pTopLadderContact;
    b2Contact* m_pMovingPlatformContact;

    std::vector<const b2Body*> m_OverlappingKinematicBodiesList;
    std::vector<const b2Fixture*> m_OverlappingLaddersList;
    std::vector<const b2Fixture*> m_OverlappingGroundsList;

    float LadderTopY();
    float FootOffset();
    bool LadderTopReached(float tolerance);
    void LeaveLadderTopEdge();

    // Original (CLAW.EXE) movement, GlobalOptions::originalMovement:
    // run build-up and the held jump (see VUpdate).
    int m_RunMs = 0;               // running on the ground in one direction
    int m_RunDir = 0;              // -1 / 1
    bool m_OrigJump = false;       // rising part of a jump
    int m_OrigJumpHoldMs = 0;      // how long the button was held (max 250)
    float m_OrigJumpRate = 0.58f;  // px of height per ms held
    float m_OrigJumpTarget = 0;    // height the jump will reach (px)
    float m_OrigJumpLastHeight = 0;
    double m_OrigJumpStartY = 0;   // Claw's y when the jump began
    int m_OrigJumpFrames = 0;
    bool m_OrigJumpLedge = false;   // the rise was already stretched onto a ledge just above
    float OrigJumpLedgeLift();       // px from Claw's feet up to a floor top just above them (0: none)
};

#endif
