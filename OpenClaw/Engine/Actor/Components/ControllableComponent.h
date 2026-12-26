#ifndef CONTROLLABLECOMPONENT_H_
#define CONTROLLABLECOMPONENT_H_

#include "../../SharedDefines.h"
#include "../ActorComponent.h"
#include "AnimationComponent.h"
#include "ControllerComponents/HealthComponent.h"
#include "../../Util/PrimeSearch.h"

// Goal is to not hard bind claw to be the only controllable character
// It is solved by accessing this partially interface class
// and let concrete classes implement all the details
class ControllableComponent : public ActorComponent
{
public:
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;

    ControllableComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInit(TiXmlElement* data) override;
    virtual bool VInitDelegate(TiXmlElement* pData) { return true; }
    virtual TiXmlElement* VGenerateXml() override;
    virtual void VPostInit() override;

    bool IsActive() const { return m_Active; }
    void SetActive(bool active) { m_Active = active; }

    // Interface for subclasses
    virtual void VOnStartFalling() = 0;
    virtual void VOnLandOnGround(float fromHeight) = 0;
    virtual void VOnStartJumping() = 0;
    virtual bool VOnDirectionChange(Direction direction) = 0;
    virtual void VOnStopMoving() = 0;
    virtual void VOnRun() = 0;
    virtual void VOnClimb(bool bIsClimbingUp, bool bIsOnTopEdge) = 0;
    virtual void VOnStopClimbing() = 0;
    // Climbed past the top of a ladder (now on the ladder's top)
    virtual void VOnClimbFinished() { }
    virtual void OnAttack() = 0;
    virtual void OnFire(bool outOfAmmo = false) = 0;
    virtual void OnFireEnded() = 0;
    virtual void OnDuck() = 0;
    virtual void OnStand() = 0;
    virtual void VOnAttachedToRope() = 0;
    virtual void VDetachFromRope() = 0;
    virtual bool VIsAttachedToRope() = 0;

    virtual bool CanMove() = 0;
    virtual bool IsActorFrozen() = 0;
    virtual bool IsDucking() = 0;

    virtual bool IsDying() = 0;
    virtual bool InPhysicsCapableState() = 0;

    virtual bool IsClimbing() = 0;

    virtual void SetFrozen(bool frozen) { m_bFrozen = frozen; }

    void SetMaxJumpHeight(int maxJumpHeight) { m_MaxJumpHeight = maxJumpHeight; }
    int GetMaxJumpHeight() { return m_MaxJumpHeight; }

    void SetLookingUpTime(int32 msTime) { m_LookingUpTime = msTime; }
    void AddLookingUpTime(int32 msTime) { m_LookingUpTime += msTime; }

    void SetFrozenTime(int32 msTime) { m_FrozenTime = msTime; }
    void AddFrozenTime(int32 msTime) { m_FrozenTime += msTime; }

    void SetDuckingTime(int32 msTime) { m_DuckingTime = msTime; }
    void AddDuckingTime(int32 msTime) { m_DuckingTime += msTime; }

protected:
    bool m_Active;
    bool m_bFrozen;

    int m_DuckingTime;
    int m_LookingUpTime;
    int m_FrozenTime;

    int m_MaxJumpHeight;
};

enum ClawState
{
    ClawState_None,
    ClawState_Standing,
    ClawState_Walking,
    ClawState_Jumping,
    ClawState_Falling,
    ClawState_Climbing,
    ClawState_Ducking,
    ClawState_Shooting,
    ClawState_DuckShooting,
    ClawState_JumpShooting,
    ClawState_Attacking,
    ClawState_DuckAttacking,
    ClawState_JumpAttacking,
    ClawState_TakingDamage,
    ClawState_Dying,
    ClawState_HoldingRope,
    ClawState_Frozen,
    ClawState_Idle
};

class PositionComponent;
class PhysicsComponent;
class ActorRenderComponent;
class AnimationComponent;
class AmmoComponent;
class PowerupComponent;
class HealthComponent;
class FollowableComponent;
class ClawControllableComponent : 
    public ControllableComponent, 
    public AnimationObserver, 
    public HealthObserver
{
public:
    int GetClawStateId() const { return (int)m_State; }   // Autoplay (desktop test runs)
    // Save states (SaveState/ComponentStates.cpp)
    virtual void VSerializeState(StateArchive& ar) override;
    bool IsInBossFight() const { return m_bIsInBossFight; }

    // CLAW.EXE 0x420fc0 / 0x421160: a bear sailor holds him, nothing he does works until
    // he is let go. Pressing buttons frees him (CountInputPress: called for each press).
    bool Grab();
    void StartHugged(const Point& position, bool mirrored);
    void Release();
    // (a blow of another enemy frees him)
    bool IsGrabbed() const { return m_bGrabbed && m_bFrozen; }
    int GetInputPresses() const { return m_InputPresses; }
    void CountInputPress() { ++m_InputPresses; }

    // Lifting and throwing powder kegs: press to lift a keg in front of
    // Claw, press again and release to throw it (hold longer = farther).
    bool OnLiftPressed();
    void OnLiftReleased();
    bool IsCarrying();
    bool IsWindingUpThrow() const { return m_bLiftHeld; }

    ClawControllableComponent();
    virtual ~ClawControllableComponent();

    static const char* g_Name;
    virtual const char* VGetName() const override { return g_Name; }

    virtual bool VInitDelegate(TiXmlElement* data) override;
    virtual void VPostInit() override; 
    virtual void VPostPostInit() override;
    virtual void VUpdate(uint32 msDiff) override;

    // Interface for subclasses
    virtual void VOnStartFalling() override;
    virtual void VOnLandOnGround(float fromHeight) override;
    virtual void VOnStartJumping() override;
    virtual bool VOnDirectionChange(Direction direction) override;
    virtual void VOnStopMoving() override;
    virtual void VOnRun() override;
    virtual void VOnClimb(bool bIsClimbingUp, bool bIsOnTopEdge) override;
    virtual void VOnStopClimbing() override;
    virtual void VOnClimbFinished() override;
    virtual void OnAttack() override;
    virtual void OnFire(bool outOfAmmo = false) override;
    virtual void OnFireEnded() override;
    virtual void OnDuck() override;

    virtual void VOnAttachedToRope() override;
    virtual void VDetachFromRope() override;
    virtual bool VIsAttachedToRope() override { return m_State == ClawState_HoldingRope; }

    virtual bool CanMove() override;
    virtual bool IsActorFrozen() override;
    virtual bool IsDucking() override;
    virtual void OnStand() override;

    virtual bool IsDying() override { return m_State == ClawState_Dying; }
    virtual bool InPhysicsCapableState() override { return (m_State != ClawState_Dying && m_State != ClawState_TakingDamage); }

    // Feels abit hacky
    virtual bool IsClimbing() override;

    bool IsHoldingRope() { return m_State == ClawState_HoldingRope; }
    bool IsStandingStill() const { return m_State == ClawState_Standing || m_State == ClawState_Idle; }

    // A sword swing in progress (defeated enemies can be hit again)
    bool IsMeleeAttacking() const
    {
        return m_State == ClawState_Attacking || m_State == ClawState_DuckAttacking || m_State == ClawState_JumpAttacking;
    }
    Direction GetFacing() const { return m_Direction; }

    void OnClawKilledEnemy(DamageType killDamageType, Actor* pKilledEnemyActor);

    // AnimationObserver API
    virtual void VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame) override;
    virtual void VOnAnimationLooped(Animation* pAnimation) override;

    // HealthObserver API
    virtual void VOnHealthBelowZero(DamageType damageType, int sourceActorId) override;
    virtual void VOnHealthChanged(int32 oldHealth, int32 newHealth, DamageType damageType, Point impactPoint, int sourceActorId) override;

private:
    bool m_bGrabbed = false;
    int m_InputPresses = 0;
    void BossFightStartedDelegate(IEventDataPtr pEvent);
    void BossFightEndedDelegate(IEventDataPtr pEvent);

    void SetCurrentPhysicsState();
    bool IsAttackingOrShooting();

    // Sets Claw's animation; while he carries a keg, regular animations are
    // swapped for their carrying variants.
    bool SetClawAnimation(const std::string& animName);
    std::string FindAnimation(std::initializer_list<const char*> candidates);
    bool PlayOneShotAnimation(const std::string& animName);
    class PowderKegComponent* GetCarriedKeg();
    class EnemyAIComponent* GetCarriedEnemy();
    void ReleaseCarried(const Point& start, const Point& velocityPxPerSec, float kegGravityScale);
    void DropKeg();
    Point GetCarriedStart();    // where a thrown / dropped keg or enemy leaves from
    void ThrowKeg();

    uint32 m_CarriedKegId;
    bool m_bLiftHeld;
    int m_LiftChargeMs;

    // Death as in the original: Claw drops off the bottom of the screen
    // (the camera stays), then the circle closes on where he died.
    bool m_bLastClimbUp = false;   // (the last climbing step went up)
    bool m_bDeathFall = false;
    bool m_bDeathFinished = false;
    double m_DeathFallSpeed = 0.0;
    int m_DeathFallTime = 0;
    Point m_DeathPosition;
    void UpdateDeathFall(uint32 msDiff);
    void FinishDeath(Animation* pAnimation);
    int m_OneShotAnimLeftMs;
    bool ShouldTeeter(Direction& outGapDir);
    std::string m_AnimLift;
    std::string m_AnimDuckLift;
    std::string m_AnimThrow;
    std::string m_AnimWindup;   // frame044, made in VPostInit
    std::string m_AnimCarryStand;
    std::string m_AnimCarryWalk;
    std::string m_AnimCarryJump;
    std::string m_AnimCarryFall;

    bool m_bIsInBossFight;

    int m_TakeDamageDuration;
    int m_TakeDamageTimeLeftMs;
    int m_AttackEndLeftMs = 0;          // the last frame of a blow still showing (CLAW.EXE)
    int m_KnockbackLeftMs = 0;          // CLAW.EXE: a hit slides Claw away from the attacker
    double m_KnockbackDir = 0.0;
public:
    // horizontal speed (m/s) of the slide after a hit, 0 when none
    double GetKnockbackSpeed() const { return m_KnockbackLeftMs > 0 ? m_KnockbackDir * 180.0 / 75.0 : 0.0; }
private:

    int m_ThrowingTime;

    ClawState m_State;
    ClawState m_LastState;

    std::vector<std::string> m_TakeDamageSoundList;
    std::vector<std::string> m_IdleQuoteSoundList;
    uint32 m_IdleTime;

    unique_ptr<PrimeSearch> m_pIdleQuotesSequence;

    Direction m_Direction;
    PhysicsComponent* m_pPhysicsComponent;
    AnimationComponent* m_pClawAnimationComponent;
    ActorRenderComponent* m_pRenderComponent;
    PositionComponent* m_pPositionComponent;
    AmmoComponent* m_pAmmoComponent;
    PowerupComponent* m_pPowerupComponent;
    HealthComponent* m_pHealthComponent;
    FollowableComponent* m_pExclamationMark;
};

#endif
