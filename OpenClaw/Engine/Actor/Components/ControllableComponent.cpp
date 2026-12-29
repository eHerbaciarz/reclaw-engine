#include "ControllableComponent.h"
#include "../../Events/Events.h"
#include "../../Events/EventMgr.h"
#include "AnimationComponent.h"
#include "PhysicsComponent.h"
#include "RenderComponent.h"
#include "PositionComponent.h"
#include "../ActorTemplates.h"
#include "ControllerComponents/AmmoComponent.h"
#include "ControllerComponents/PowerupComponent.h"
#include "ControllerComponents/HealthComponent.h"
#include "ControllerComponents/LifeComponent.h"
#include "FollowableComponent.h"

#include "../../GameApp/BaseGameApp.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../GameApp/HapticFeedback.h"
#include "../../UserInterface/HumanView.h"
#include "../../Scene/SceneNodes.h"
#include "../../Race/Race.h"

#include "../../Util/ClawLevelUtil.h"
#include "PowderKegComponent.h"
#include "StackedCrateComponent.h"
#include "EnemyAI/EnemyAIComponent.h"
#include "../../GameApp/BaseGameLogic.h"

const char* ControllableComponent::g_Name = "ControllableComponent";
const char* ClawControllableComponent::g_Name = "ClawControllableComponent";

ControllableComponent::ControllableComponent()
    :
    m_Active(false),
    m_DuckingTime(0),
    m_LookingUpTime(0),
    m_FrozenTime(0),
    m_bFrozen(false),
    m_MaxJumpHeight(0)
{ }

bool ControllableComponent::VInit(TiXmlElement* data)
{
    assert(data != NULL);

    if (TiXmlElement* isActiveElement = data->FirstChildElement("IsActive"))
    {
        m_Active = std::string(isActiveElement->GetText()) == "true";
    }
    else
    {
        m_Active = false;
    }

    return VInitDelegate(data);
}

void ControllableComponent::VPostInit()
{
    shared_ptr<PhysicsComponent> pPhysicsComponent = m_pOwner->GetPhysicsComponent();
    if (pPhysicsComponent)
    {
        pPhysicsComponent->SetControllableComponent(this);
    }

    if (m_Active)
    {
        shared_ptr<EventData_Attach_Actor> pEvent(new EventData_Attach_Actor(m_pOwner->GetGUID()));
        IEventMgr::Get()->VTriggerEvent(pEvent);
    }
}

TiXmlElement* ControllableComponent::VGenerateXml()
{
    TiXmlElement* baseElement = new TiXmlElement(VGetName());

    //

    return baseElement;
}

//=====================================================================================================================

ClawControllableComponent::ClawControllableComponent()
{
    m_pClawAnimationComponent = NULL;
    m_pRenderComponent = NULL;
    m_State = ClawState_None;
    m_LastState = ClawState_None;
    m_Direction = Direction_Right;
    m_IdleTime = 0;
    m_TakeDamageDuration = 500; // TODO: Data drive
    m_TakeDamageTimeLeftMs = 0;
    m_bIsInBossFight = false;
    m_ThrowingTime = 0;
    m_CarriedKegId = 0;
    m_bLiftHeld = false;
    m_LiftChargeMs = 0;
    m_OneShotAnimLeftMs = 0;

    IEventMgr::Get()->VAddListener(MakeDelegate(this, &ClawControllableComponent::BossFightStartedDelegate), EventData_Boss_Fight_Started::sk_EventType);
    IEventMgr::Get()->VAddListener(MakeDelegate(this, &ClawControllableComponent::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);
}

ClawControllableComponent::~ClawControllableComponent()
{
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &ClawControllableComponent::BossFightStartedDelegate), EventData_Boss_Fight_Started::sk_EventType);
    IEventMgr::Get()->VRemoveListener(MakeDelegate(this, &ClawControllableComponent::BossFightEndedDelegate), EventData_Boss_Fight_Ended::sk_EventType);
}

bool ClawControllableComponent::VInitDelegate(TiXmlElement* data)
{
    return true;
}

void ClawControllableComponent::VPostInit()
{
    ControllableComponent::VPostInit();

    m_pRenderComponent = MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name)).get();
    m_pClawAnimationComponent = MakeStrongPtr(m_pOwner->GetComponent<AnimationComponent>(AnimationComponent::g_Name)).get();
    m_pPositionComponent = m_pOwner->GetPositionComponent().get();
    m_pAmmoComponent = MakeStrongPtr(m_pOwner->GetComponent<AmmoComponent>(AmmoComponent::g_Name)).get();
    m_pPowerupComponent = MakeStrongPtr(m_pOwner->GetComponent<PowerupComponent>(PowerupComponent::g_Name)).get();
    m_pHealthComponent = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name)).get();

    // Keg animations. The names are looked up among Claw's animations from
    // the REZ; whatever is missing falls back to the regular animation.
    m_AnimLift = FindAnimation({ "lift", "pickup", "liftup", "lift1" });
    m_AnimThrow = FindAnimation({ "throw", "liftthrow", "throwkeg", "throw1" });
    m_AnimCarryStand = FindAnimation({ "liftstand", "carrystand", "lift2", "liftidle", "carry", "holdkeg" });
    m_AnimCarryWalk = FindAnimation({ "liftwalk", "carrywalk", "walklift", "walkcarry", "carrying" });
    // The game has no jump / fall animation with a keg: the holding pose
    // (lift2) is kept in the air.
    m_AnimCarryJump = FindAnimation({ "liftjump", "carryjump", "jumplift", "lift2" });
    m_AnimCarryFall = FindAnimation({ "liftfall", "carryfall", "falllift", "lift2" });
    m_AnimDuckLift = FindAnimation({ "ducklift" });
    // Winding up a throw (the button held): CLAW.EXE leans Claw back with the
    // keg, frame044 - between holding it up (043) and the throw (045). The
    // REZ has no animation with it, so it is made here from that frame.
    if (m_pClawAnimationComponent && !m_AnimCarryStand.empty())
    {
        std::string windup = "reclaw_liftwindup";
        if (!m_pClawAnimationComponent->HasAnimation(windup))
        {
            std::shared_ptr<Animation> pStand = m_pClawAnimationComponent->FindAnimation(m_AnimCarryStand);
            if (pStand && !pStand->GetAnimFrames().empty())
            {
                AnimationFrame frame = pStand->GetAnimFrames()[0];
                frame.imageId = 44;
                frame.imageName = "frame044";
                frame.duration = 100;
                frame.hasEvent = false;
                frame.eventName = "";
                std::vector<AnimationFrame> frames(1, frame);
                std::shared_ptr<Animation> pWindup = Animation::CreateAnimation(frames, windup.c_str(), m_pClawAnimationComponent);
                if (pWindup && m_pClawAnimationComponent->AddAnimation(windup, pWindup))
                {
                    m_AnimWindup = windup;
                }
            }
        }
        else
        {
            m_AnimWindup = windup;
        }
    }
    LOG("Keg animations: lift='" + m_AnimLift + "' throw='" + m_AnimThrow + "' stand='" + m_AnimCarryStand +
        "' walk='" + m_AnimCarryWalk + "' jump='" + m_AnimCarryJump + "' fall='" + m_AnimCarryFall + "'");
    m_pExclamationMark = MakeStrongPtr(m_pOwner->GetComponent<FollowableComponent>()).get();
    assert(m_pClawAnimationComponent);
    assert(m_pRenderComponent);
    assert(m_pPositionComponent);
    assert(m_pAmmoComponent);
    assert(m_pPowerupComponent);
    assert(m_pHealthComponent);
    assert(m_pExclamationMark);
    m_pClawAnimationComponent->AddObserver(this);

    auto pHealthComponent = MakeStrongPtr(m_pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name));
    pHealthComponent->AddObserver(this);

    m_pPhysicsComponent = m_pOwner->GetPhysicsComponent().get();

    // Sounds that play when claw takes some damage
    m_TakeDamageSoundList.push_back(SOUND_CLAW_TAKE_DAMAGE1);
    m_TakeDamageSoundList.push_back(SOUND_CLAW_TAKE_DAMAGE2);
    m_TakeDamageSoundList.push_back(SOUND_CLAW_TAKE_DAMAGE3);
    m_TakeDamageSoundList.push_back(SOUND_CLAW_TAKE_DAMAGE4);

    // Sounds that play when claw is idle for some time
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE1);
    //m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE2);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE3);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE4);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE5);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE6);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE7);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE8);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE9);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE10);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE11);
    m_IdleQuoteSoundList.push_back(SOUND_CLAW_IDLE12);

    m_pIdleQuotesSequence.reset(new PrimeSearch(m_IdleQuoteSoundList.size()));

    // No existing animation for the top-ladder climb...
    {
        std::vector<AnimationFrame> climbAnimFrames;
        climbAnimFrames.reserve(389 - 383 + 1);
        for (int i = 0, climbImageId = 383; climbImageId <= 389; climbImageId++, i++)
        {
            AnimationFrame frame;
            frame.idx = i;
            frame.imageId = climbImageId;
            frame.imageName = "frame" + ToStr(climbImageId);
            frame.duration = 55;
            climbAnimFrames.push_back(frame);
        }
        std::shared_ptr<Animation> pClimbAnim = Animation::CreateAnimation(climbAnimFrames, "topclimb", m_pClawAnimationComponent);
        assert(pClimbAnim);
        DO_AND_CHECK(m_pClawAnimationComponent->AddAnimation("topclimb", pClimbAnim));
    }

    {
        std::vector<AnimationFrame> climbAnimFrames;
        climbAnimFrames.reserve(389 - 383 + 1);
        for (int i = 0, climbImageId = 389; climbImageId >= 383; climbImageId--, i++)
        {
            AnimationFrame frame;
            frame.idx = i;
            frame.imageId = climbImageId;
            frame.imageName = "frame" + ToStr(climbImageId);
            frame.duration = 55;
            climbAnimFrames.push_back(frame);
        }
        std::shared_ptr<Animation> pClimbAnim = Animation::CreateAnimation(climbAnimFrames, "topclimbdown", m_pClawAnimationComponent);
        assert(pClimbAnim);
        DO_AND_CHECK(m_pClawAnimationComponent->AddAnimation("topclimbdown", pClimbAnim));
    }

    {
        AnimationFrame frame;
        frame.idx = 0;
        frame.imageId = 100;
        frame.imageName = "frame100";
        frame.duration = 500;
        std::vector<AnimationFrame> freezeAnimFrames = {frame};

        std::shared_ptr<Animation> pFreezeAnim = Animation::CreateAnimation(freezeAnimFrames, "freeze", m_pClawAnimationComponent);
        assert(pFreezeAnim);
        DO_AND_CHECK(m_pClawAnimationComponent->AddAnimation("freeze", pFreezeAnim));
    }

    {
        // CLAW.EXE 0x40af50: follows the bear's frames 304, 303, 302, 303
        const int images[] = { 452, 451, 450, 451 };
        const int durations[] = { 140, 120, 150, 110 };
        std::vector<AnimationFrame> hugAnimFrames;
        for (int i = 0; i < 4; ++i)
        {
            AnimationFrame frame;
            frame.idx = i;
            frame.imageId = images[i];
            frame.imageName = "frame" + ToStr(images[i]);
            frame.duration = durations[i];
            hugAnimFrames.push_back(frame);
        }

        std::shared_ptr<Animation> pHugAnim = Animation::CreateAnimation(hugAnimFrames, "hug", m_pClawAnimationComponent);
        assert(pHugAnim);
        DO_AND_CHECK(m_pClawAnimationComponent->AddAnimation("hug", pHugAnim));
    }

    {
        AnimationFrame frame;
        frame.idx = 0;
        frame.imageId = 401;
        frame.imageName = "frame401";
        frame.duration = 2000;
        std::vector<AnimationFrame> highFallAnimFrames = {frame};

        std::shared_ptr<Animation> pHighFallAnim = Animation::CreateAnimation(highFallAnimFrames, "highfall", m_pClawAnimationComponent);
        assert(pHighFallAnim);
        DO_AND_CHECK(m_pClawAnimationComponent->AddAnimation("highfall", pHighFallAnim));
    }
}

void ClawControllableComponent::VPostPostInit()
{
    // So that Claw can attach to rope
    ActorFixtureDef fixtureDef;
    fixtureDef.collisionShape = "Rectangle";
    fixtureDef.fixtureType = FixtureType_RopeSensor;
    fixtureDef.size = Point(25, 25);
    fixtureDef.collisionMask = CollisionFlag_Rope;
    fixtureDef.collisionFlag = CollisionFlag_RopeSensor;
    fixtureDef.isSensor = true;

    g_pApp->GetGameLogic()->VGetGamePhysics()->VAddActorFixtureToBody(m_pOwner->GetGUID(), &fixtureDef);
}

void ClawControllableComponent::VUpdate(uint32 msDiff)
{
    if (m_bDeathFall)
    {
        UpdateDeathFall(msDiff);
        return;
    }

    if (m_State == ClawState_Standing ||
        m_State == ClawState_Idle)
    {
        m_IdleTime += msDiff;
        if (m_IdleTime > g_pApp->GetGlobalOptions()->idleSoundQuoteIntervalMs)
        {
            // This is to prevent the same sound to play multiple times in a row
            int idleQuoteSoundIdx = m_pIdleQuotesSequence->GetNext();
            if (idleQuoteSoundIdx == -1)
            {
                idleQuoteSoundIdx = m_pIdleQuotesSequence->GetNext(true);
            }

            SoundInfo soundInfo(m_IdleQuoteSoundList[idleQuoteSoundIdx]);
            IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                new EventData_Request_Play_Sound(soundInfo)));

            m_pExclamationMark->Activate(2000);

            SetClawAnimation("idle");

            m_State = ClawState_Idle;
            m_IdleTime = 0;
        }
    }
    else
    {
        m_IdleTime = 0;
    }

    // the last frame of a blow shown to its end (see VOnAnimationFrameChanged)
    if (m_AttackEndLeftMs > 0)
    {
        m_AttackEndLeftMs -= (int)msDiff;
        if (m_AttackEndLeftMs <= 0)
        {
            m_AttackEndLeftMs = 0;
            if (m_State == ClawState_Attacking || m_State == ClawState_DuckAttacking || m_State == ClawState_JumpAttacking)
            {
                SetCurrentPhysicsState();
            }
        }
    }

    if (m_KnockbackLeftMs > 0)
    {
        m_KnockbackLeftMs -= msDiff;
        if (m_KnockbackLeftMs < 0 || m_State != ClawState_TakingDamage) m_KnockbackLeftMs = 0;
    }

    // "godhits": back to full health once the hit is over (as CrazyHook's -GOD; not while
    // he is still in the hit - a health change there left him stuck in it)
    if (g_pApp->GetGameCheats()->clawGodHits && m_State != ClawState_TakingDamage && m_State != ClawState_Dying &&
        m_pHealthComponent->GetHealth() < m_pHealthComponent->GetMaxHealth())
    {
        m_pHealthComponent->SetMaxHealth();
    }

    // Check if invulnerability caused by previously taking damage is gone
    if (m_TakeDamageTimeLeftMs > 0)
    {
        m_TakeDamageTimeLeftMs -= msDiff;
        if (m_TakeDamageTimeLeftMs <= 0)
        {
            if (!m_pPowerupComponent->HasPowerup(PowerupType_Invulnerability))
            {
                m_pHealthComponent->SetInvulnerable(false);
            }
            m_TakeDamageTimeLeftMs = 0;
        }
    }

    assert(g_pApp->GetHumanView() && g_pApp->GetHumanView()->GetCamera());
    shared_ptr<CameraNode> pCamera = g_pApp->GetHumanView()->GetCameraForActor(m_pOwner->GetGUID());

    // A jump (or a fall) begun just as he starts to look up ends the looking: with Up still held
    // CanMove() would stay false and Claw hang in the air until Up is let go
    if (m_State == ClawState_Jumping || m_State == ClawState_Falling)
    {
        m_LookingUpTime = 0;
    }

    if (m_DuckingTime > g_pApp->GetGlobalOptions()->startLookUpOrDownTime)
    {
        if (pCamera->GetCameraOffsetY() < g_pApp->GetGlobalOptions()->maxLookUpOrDownDistance)
        {
            // Pixels per milisecond
            double cameraOffsetSpeed = g_pApp->GetGlobalOptions()->lookUpOrDownSpeed / 1000.0;
            pCamera->AddCameraOffsetY(cameraOffsetSpeed * msDiff);
        }
    }
    else if (m_LookingUpTime > g_pApp->GetGlobalOptions()->startLookUpOrDownTime)
    {
        if (pCamera->GetCameraOffsetY() > -1.0 * g_pApp->GetGlobalOptions()->maxLookUpOrDownDistance)
        {
            // Pixels per milisecond
            double cameraOffsetSpeed = -1.0 * (g_pApp->GetGlobalOptions()->lookUpOrDownSpeed / 1000.0);
            pCamera->AddCameraOffsetY(cameraOffsetSpeed * msDiff);
        }
        SetClawAnimation("lookup");
    }
    else
    {
        if (m_State != ClawState_Ducking)
        {
            m_DuckingTime = 0;
        }
        if (m_State != ClawState_Standing)
        {
            m_LookingUpTime = 0;
        }

        if (fabs(pCamera->GetCameraOffsetY()) > DBL_EPSILON)
        {
            double cameraOffsetSpeed = ((double)g_pApp->GetGlobalOptions()->lookUpOrDownSpeed * 2.0) / 1000.0;
            if (pCamera->GetCameraOffsetY() > DBL_EPSILON)
            {
                // Camera should move back up
                double cameraMovePx = -1.0 * cameraOffsetSpeed * msDiff;
                pCamera->AddCameraOffsetY(cameraMovePx);
                if (pCamera->GetCameraOffsetY() < DBL_EPSILON)
                {
                    pCamera->SetCameraOffsetY(0.0);
                }
            }
            else if (pCamera->GetCameraOffsetY() < (-1.0 * DBL_EPSILON))
            {
                // Camera should move back down
                double cameraMovePx = cameraOffsetSpeed * msDiff;
                pCamera->AddCameraOffsetY(cameraMovePx);
                if (pCamera->GetCameraOffsetY() > DBL_EPSILON)
                {
                    pCamera->SetCameraOffsetY(0.0);
                }
            }
        }
    }

    // (a hit while frozen - a boss already at him during the intro, as in CLAW.EXE - plays
    // its damage animation; forcing "stand" over it left him stuck in TakingDamage)
    if (m_bFrozen && m_State != ClawState_TakingDamage)
    {
        if (!m_bGrabbed || m_pClawAnimationComponent->GetCurrentAnimationName() != "hug") SetClawAnimation("stand");
        m_IdleTime = 0;
        m_LookingUpTime = 0;
        m_DuckingTime = 0;
    }

    if (m_State == ClawState_HoldingRope)
    {
        m_IdleTime = 0;
        m_LookingUpTime = 0;
        m_DuckingTime = 0;
    }

    if (m_pPhysicsComponent->IsFalling() && 
        m_pClawAnimationComponent->GetCurrentAnimationName() == "fall" &&
        m_pPhysicsComponent->GetFallHeight() > g_pApp->GetGlobalOptions()->clawMinFallHeight)
    {
        SetClawAnimation("highfall");
    }

    if (m_pClawAnimationComponent->GetCurrentAnimationName().find("predynamite") != std::string::npos ||
        m_pClawAnimationComponent->GetCurrentAnimationName().find("postdynamite") != std::string::npos)
    {
        if (m_pClawAnimationComponent->GetCurrentAnimationName().find("predynamite") != std::string::npos)
        {
            m_ThrowingTime += msDiff;
            if (m_ThrowingTime >= 2000)
            {
                if (IsDucking())
                {
                    SetClawAnimation("duckpostdynamite");
                }
                else
                {
                    SetClawAnimation("postdynamite");
                }
            }
        }
    }
    else
    {
        m_ThrowingTime = 0;
    }

    // Powder keg
    if (m_OneShotAnimLeftMs > 0)
    {
        m_OneShotAnimLeftMs -= msDiff;
        if (m_OneShotAnimLeftMs <= 0)
        {
            m_OneShotAnimLeftMs = 0;
            if (m_State == ClawState_Standing || m_State == ClawState_Idle)
            {
                SetClawAnimation("stand");
            }
        }
    }
    if (m_CarriedKegId != 0)
    {
        if (!IsCarrying())
        {
            m_CarriedKegId = 0;
            m_bLiftHeld = false;
        }
        else if (m_State == ClawState_TakingDamage ||
            m_State == ClawState_Dying ||
            m_State == ClawState_Frozen ||
            m_State == ClawState_HoldingRope ||
            m_State == ClawState_Climbing ||
            IsClimbing())
        {
            DropKeg();
        }
        else if (g_pApp->GetGlobalOptions()->originalMovement &&
                 m_pPhysicsComponent->IsFalling() && !m_pPhysicsComponent->IsJumping())
        {
            // CLAW.EXE: stepping off a ledge with a keg lets it go - it
            // flies on at walking speed (225 px/s) and Claw falls.
            double vx = m_pPhysicsComponent->GetVelocity().x;
            double dir = vx < -0.01 ? -1.0 : (vx > 0.01 ? 1.0 : 0.0);
            m_bLiftHeld = false;
            m_LiftChargeMs = 0;
            Point start = GetCarriedStart();
            ReleaseCarried(start, Point(dir * 225.0, 0), (float)(2000.0 / (9.8 * 75.0)));
        }
        else if (m_bLiftHeld && m_LiftChargeMs + (int)msDiff >= 3000)
        {
            // CLAW.EXE: held to full strength (3 s), he throws by himself
            // (MK 07.12: ReClaw let him hold it for ever)
            m_LiftChargeMs = 3000;
            OnLiftReleased();
        }
        else if (m_bLiftHeld)
        {
            m_LiftChargeMs += msDiff;
            // leaning back with the keg while the throw is held (standing)
            if (!m_AnimWindup.empty() && m_OneShotAnimLeftMs <= 0 &&
                (m_State == ClawState_Standing || m_State == ClawState_Idle) &&
                m_pClawAnimationComponent->GetCurrentAnimationName() != m_AnimWindup)
            {
                m_pClawAnimationComponent->SetAnimation(m_AnimWindup);
            }
        }
    }

    //LOG("State: " + ToStr((int)m_State));

    m_LastState = m_State;
}

//-----------------------------------------------------------------------------
// Powder kegs
//-----------------------------------------------------------------------------

std::string ClawControllableComponent::FindAnimation(std::initializer_list<const char*> candidates)
{
    for (const char* candidate : candidates)
    {
        std::string name(candidate);
        if (m_pClawAnimationComponent && m_pClawAnimationComponent->HasAnimation(name))
        {
            return name;
        }
    }
    return std::string();
}

bool ClawControllableComponent::SetClawAnimation(const std::string& animName)
{
    static const char* kInterruptible[] = { "stand", "walk", "idle", "lookup", "land" };
    if (m_OneShotAnimLeftMs > 0)
    {
        for (const char* name : kInterruptible)
        {
            if (animName == name) return true;
        }
    }

    if (m_CarriedKegId != 0)
    {
        const std::string* pReplacement = nullptr;
        if (animName == "stand" || animName == "idle" || animName == "lookup" || animName == "land")
            pReplacement = (m_bLiftHeld && !m_AnimWindup.empty()) ? &m_AnimWindup : &m_AnimCarryStand;
        else if (animName == "walk") pReplacement = &m_AnimCarryWalk;
        else if (animName == "jump") pReplacement = &m_AnimCarryJump;
        else if (animName == "fall" || animName == "highfall") pReplacement = &m_AnimCarryFall;
        if (pReplacement && !pReplacement->empty())
        {
            return m_pClawAnimationComponent->SetAnimation(*pReplacement);
        }
    }

    return m_pClawAnimationComponent->SetAnimation(animName);
}

bool ClawControllableComponent::PlayOneShotAnimation(const std::string& animName)
{
    if (animName.empty() || !m_pClawAnimationComponent->SetAnimation(animName))
    {
        return false;
    }
    int duration = 0;
    for (const AnimationFrame& frame : m_pClawAnimationComponent->GetCurrentAnimation()->GetAnimFrames())
    {
        duration += frame.duration;
    }
    m_OneShotAnimLeftMs = std::max(1, duration);
    return true;
}

PowderKegComponent* ClawControllableComponent::GetCarriedKeg()
{
    if (m_CarriedKegId == 0)
    {
        return nullptr;
    }
    StrongActorPtr pKeg = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(m_CarriedKegId));
    if (!pKeg)
    {
        return nullptr;
    }
    PowderKegComponent* pKegComponent = MakeStrongPtr(pKeg->GetComponent<PowderKegComponent>(PowderKegComponent::g_Name)).get();
    return (pKegComponent && pKegComponent->IsCarried()) ? pKegComponent : nullptr;
}

EnemyAIComponent* ClawControllableComponent::GetCarriedEnemy()
{
    if (m_CarriedKegId == 0)
    {
        return nullptr;
    }
    StrongActorPtr pActor = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(m_CarriedKegId));
    if (!pActor)
    {
        return nullptr;
    }
    EnemyAIComponent* pEnemy = MakeStrongPtr(pActor->GetComponent<EnemyAIComponent>(EnemyAIComponent::g_Name)).get();
    return (pEnemy && pEnemy->IsCarried() && !pEnemy->IsDead()) ? pEnemy : nullptr;
}

bool ClawControllableComponent::IsCarrying()
{
    return GetCarriedKeg() != nullptr || GetCarriedEnemy() != nullptr;
}

void ClawControllableComponent::ReleaseCarried(const Point& start, const Point& velocityPxPerSec, float kegGravityScale)
{
    PowderKegComponent* pKeg = GetCarriedKeg();
    EnemyAIComponent* pEnemy = GetCarriedEnemy();
    m_CarriedKegId = 0;
    if (pKeg)
    {
        pKeg->Throw(start, Point(velocityPxPerSec.x / 75.0, velocityPxPerSec.y / 75.0), kegGravityScale);
    }
    else if (pEnemy)
    {
        pEnemy->Throw(start, velocityPxPerSec);
    }
}

bool ClawControllableComponent::OnLiftPressed()
{
    if (m_bFrozen ||
        m_State == ClawState_Dying ||
        m_State == ClawState_TakingDamage ||
        m_State == ClawState_Frozen ||
        m_State == ClawState_HoldingRope ||
        m_State == ClawState_Climbing ||
        IsAttackingOrShooting())
    {
        return false;
    }

    if (IsCarrying())
    {
        // Second press: start winding up, the keg flies when released.
        m_bLiftHeld = true;
        m_LiftChargeMs = 0;
        return true;
    }

    if (m_pPhysicsComponent->IsFalling() || m_pPhysicsComponent->IsJumping())
    {
        return false;
    }

    // The nearest keg in front of Claw, within arm's reach.
    const Point clawPos = m_pPositionComponent->GetPosition();
    const double facing = (m_Direction == Direction_Left) ? -1.0 : 1.0;
    PowderKegComponent* pBest = nullptr;
    uint32 bestId = 0;
    double bestDistance = 1e9;
    for (const auto& kv : g_pApp->GetGameLogic()->GetActorMap())
    {
        const StrongActorPtr& pActor = kv.second;
        if (!pActor || !pActor->GetPositionComponent())
        {
            continue;
        }
        PowderKegComponent* pKeg = MakeStrongPtr(pActor->GetComponent<PowderKegComponent>(PowderKegComponent::g_Name)).get();
        if (!pKeg || !pKeg->CanBeLifted())
        {
            continue;
        }
        Point kegPos = pActor->GetPositionComponent()->GetPosition();
        double forward = (kegPos.x - clawPos.x) * facing;
        double dy = kegPos.y - clawPos.y;
        if (forward < -25 || forward > 80 || fabs(dy) > 70)
        {
            continue;
        }
        double distance = fabs(forward) + fabs(dy);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            pBest = pKeg;
            bestId = pActor->GetGUID();
        }
    }
    // CLAW.EXE: ordinary enemies can be lifted too - in front within 64 px
    // (20 px behind), feet level within 21 px
    EnemyAIComponent* pBestEnemy = nullptr;
    for (const auto& kv : g_pApp->GetGameLogic()->GetActorMap())
    {
        const StrongActorPtr& pActor = kv.second;
        if (!pActor || !pActor->GetPositionComponent())
        {
            continue;
        }
        EnemyAIComponent* pEnemy = MakeStrongPtr(pActor->GetComponent<EnemyAIComponent>(EnemyAIComponent::g_Name)).get();
        if (!pEnemy)
        {
            continue;
        }
        Point enemyPos = pActor->GetPositionComponent()->GetPosition();
        double forward = (enemyPos.x - clawPos.x) * facing;
        double dy = enemyPos.y - clawPos.y;
        if (forward < -20 || forward > 64 || fabs(dy) > 21 || !pEnemy->CanBeLifted())
        {
            continue;
        }
        double distance = fabs(forward) + fabs(dy);
        if (distance < bestDistance)
        {
            bestDistance = distance;
            pBest = nullptr;
            pBestEnemy = pEnemy;
            bestId = pActor->GetGUID();
        }
    }

    if (!pBest && !pBestEnemy)
    {
        return false;
    }

    if (pBest)
        pBest->OnLifted(m_pOwner->GetGUID());
    else
        pBestEnemy->OnLifted(m_pOwner->GetGUID());
    m_CarriedKegId = bestId;
    m_bLiftHeld = false;
    m_LiftChargeMs = 0;
    m_IdleTime = 0;
    m_LookingUpTime = 0;
    m_DuckingTime = 0;
    const bool fromDuck = IsDucking();
    if (fromDuck)
    {
        m_State = ClawState_Standing;
    }
    if (!PlayOneShotAnimation(fromDuck && !m_AnimDuckLift.empty() ? m_AnimDuckLift : m_AnimLift))
    {
        SetClawAnimation(m_State == ClawState_Walking ? "walk" : "stand");
    }
    return true;
}

void ClawControllableComponent::OnLiftReleased()
{
    if (m_bLiftHeld && IsCarrying())
    {
        ThrowKeg();
    }
    m_bLiftHeld = false;
    m_LiftChargeMs = 0;
}

void ClawControllableComponent::ThrowKeg()
{
    if (!IsCarrying())
    {
        return;
    }

    double facing = (m_Direction == Direction_Left) ? -1.0 : 1.0;
    Point start = GetCarriedStart();
    Point velocity;
    float gravityScale = -1.0f;
    if (g_pApp->GetGlobalOptions()->originalMovement)
    {
        // CLAW.EXE: holding the button winds up for up to 3 s (power
        // 0..100); the keg flies at 200 + 3*power px/s forward and
        // 600 + 2*power px/s up, under the objects' gravity of 2000 px/s².
        // A tap lands ~120 px away, a full wind-up ~400 px.
        double power = std::min(100.0, m_LiftChargeMs * 100.0 / 3000.0);
        velocity = Point(facing * (200.0 + 3.0 * power) / 75.0, -(600.0 + 2.0 * power) / 75.0);
        gravityScale = (float)(2000.0 / (9.8 * 75.0));
    }
    else
    {
        // Holding the button up to ~0.8 s throws farther.
        double power = std::min(1.0, (double)m_LiftChargeMs / 800.0);
        // (m/s; 75 px per metre) ~150 px away from a tap, ~370 px held
        velocity = Point(facing * (2.6 + 3.4 * power), -(7.2 + 0.8 * power));
    }

    // (velocity in m/s here, 75 px per metre)
    ReleaseCarried(start, Point(velocity.x * 75.0, velocity.y * 75.0), gravityScale);

    if (!PlayOneShotAnimation(m_AnimThrow))
    {
        SetClawAnimation(m_State == ClawState_Walking ? "walk" : "stand");
    }
}

Point ClawControllableComponent::GetCarriedStart()
{
    // CLAW.EXE: thrown and dropped things leave from where Claw holds them,
    // above his head and a little behind his middle
    const double facing = (m_Direction == Direction_Left) ? -1.0 : 1.0;
    const Point offset = GetCarriedEnemy() ? EnemyAIComponent::GetCarryOffset() : PowderKegComponent::GetThrowOffset();
    const Point claw = m_pPositionComponent->GetPosition();
    Point start(claw.x + facing * offset.x, claw.y + offset.y);
    // (his back to a wall: not inside it)
    RaycastResult wall = g_pApp->GetGameLogic()->VGetGamePhysics()->VRayCast(
        Point(claw.x, start.y), Point(start.x - facing * 24.0, start.y), CollisionFlag_Solid);
    if (wall.foundIntersection) start.x = claw.x;
    return start;
}

void ClawControllableComponent::DropKeg()
{
    const Point start = GetCarriedStart();
    PowderKegComponent* pKeg = GetCarriedKeg();
    EnemyAIComponent* pEnemy = GetCarriedEnemy();
    m_CarriedKegId = 0;
    if (pEnemy)
    {
        pEnemy->DropFromCarrier(start);
    }
    m_bLiftHeld = false;
    m_LiftChargeMs = 0;
    if (pKeg)
    {
        pKeg->Drop(start);
    }
}

// Interface for subclasses
void ClawControllableComponent::VOnStartFalling()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (m_State == ClawState_JumpShooting ||
        m_State == ClawState_JumpAttacking)
    {
        return;
    }

    SetClawAnimation("fall");
    m_State = ClawState_Falling;
}

void ClawControllableComponent::VOnLandOnGround(float fromHeight)
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (fromHeight > g_pApp->GetGlobalOptions()->clawMinFallHeight)
    {
        // High fall — Claw crouches on landing. Strong feedback.
        SetClawAnimation("land");
        HapticFeedback::Trigger(HapticPreset::Heavy);
    }
    else
    {
        SetClawAnimation("stand");

        SoundInfo soundInfo(SOUND_CLAW_LAND_SHORT);
        soundInfo.soundVolume = 150;
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));

        // Regular landing — noticeably firmer than a footstep.
        HapticFeedback::Trigger(HapticPreset::Medium);
    }

    m_State = ClawState_Standing;
}

void ClawControllableComponent::VOnStartJumping()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (m_State == ClawState_JumpShooting ||
        m_State == ClawState_JumpAttacking ||
        m_bFrozen)
    {
        return;
    }

    SetClawAnimation("jump");
    m_State = ClawState_Jumping;
    // No takeoff haptic — feedback fires on landing (VOnLandOnGround), scaled
    // Light/Medium by fall height.
}

bool ClawControllableComponent::VOnDirectionChange(Direction direction)
{
    if (m_bFrozen/* || (IsAttackingOrShooting() && fabs(m_pPhysicsComponent->GetVelocity().x) < DBL_EPSILON)*/)
    {
        return false;
    }

    m_pRenderComponent->SetMirrored(direction == Direction_Left);
    m_Direction = direction;

    return true;
}

void ClawControllableComponent::VOnStopMoving()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (m_State == ClawState_Shooting ||
        m_State == ClawState_Idle ||
        IsDucking())
    {
        return;
    }

    if (m_pClawAnimationComponent->GetCurrentAnimationName() != "land")
    {
        // CLAW.EXE: standing with nothing under the middle of his feet,
        // Claw teeters (CLAW_TEETER, looped), facing the drop, and with a
        // 45% chance says CLAW_1021.
        Direction teeterDir = Direction_Right;
        if (!IsCarrying() && m_OneShotAnimLeftMs <= 0 && ShouldTeeter(teeterDir) &&
            !FindAnimation({"teeter"}).empty())
        {
            if (m_pClawAnimationComponent->GetCurrentAnimationName() != "teeter")
            {
                m_pPhysicsComponent->SetDirection(teeterDir);
                SetClawAnimation("teeter");
                if (rand() % 100 < 45)
                {
                    static std::string s_TeeterSound("/CLAW/SOUNDS/1021.WAV");
                    SoundInfo soundInfo(s_TeeterSound);
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                        new EventData_Request_Play_Sound(soundInfo)));
                }
            }
        }
        else
        {
            SetClawAnimation("stand");
        }
    }
    
    m_State = ClawState_Standing;
}

bool ClawControllableComponent::ShouldTeeter(Direction& outGapDir)
{
    IGamePhysics* pPhysics = g_pApp->GetGameLogic() ? g_pApp->GetGameLogic()->VGetGamePhysics().get() : nullptr;
    // (design doc: "doesn't happen on pegs/elevators"; CLAW.EXE 0x417a79 checks only
    // tiles, and on any object's top - flag 0x10 - never teeters)
    if (!pPhysics || !m_pPhysicsComponent->IsOnGround() || m_pPhysicsComponent->IsOnMovingPlatform() ||
        m_pPhysicsComponent->IsStandingOnActor()) return false;

    SDL_Rect aabb = pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    if (aabb.w <= 0 || aabb.h <= 0) return false;

    const double footY = aabb.y + aabb.h;
    const double centerX = aabb.x + aabb.w / 2.0;
    const uint32 mask = CollisionFlag_Solid | CollisionFlag_Ground;
    auto groundAt = [&](double x) -> bool
    {
        RaycastResult r = pPhysics->VRayCast(Point(x, footY - 4), Point(x, footY + 6), mask);
        return r.foundIntersection;
    };

    if (groundAt(centerX)) return false;

    const double side = aabb.w / 2.0 - 1.0;
    const bool left = groundAt(centerX - side);
    const bool right = groundAt(centerX + side);
    if (left == right) return false;   // both: tiny hole; neither: standing on something else

    outGapDir = left ? Direction_Right : Direction_Left;
    return true;
}

void ClawControllableComponent::VOnRun()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (m_State == ClawState_Shooting ||
        m_pClawAnimationComponent->GetCurrentAnimationName() == "land")
    {
        return;
    }
    SetClawAnimation("walk");
    m_LookingUpTime = 0;
    m_DuckingTime = 0;
    m_State = ClawState_Walking;
}

void ClawControllableComponent::VOnClimb(bool bIsClimbingUp, bool bIsOnTopEdge)
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    // TODO: Decide whether to keep it
    static bool useAlternativeClimbAnim = true;
    m_bLastClimbUp = bIsClimbingUp;
    if (bIsOnTopEdge && useAlternativeClimbAnim)
    {
        if (!bIsClimbingUp)
        {
            SetClawAnimation("topclimbdown");
        }
        else
        {
            SetClawAnimation("topclimb");
        }
    }
    else
    {
        if (!bIsClimbingUp)
        {
            SetClawAnimation("climbdown");
        }
        else
        {
            SetClawAnimation("climb");
        }
    }
    
    m_pClawAnimationComponent->ResumeAnimation();
    m_State = ClawState_Climbing;
}

// As in the original: over the top of the ladder Claw stands up on it
// (he stayed crouched in the last frame of the climb-over animation)
void ClawControllableComponent::VOnClimbFinished()
{
    if (m_State == ClawState_Climbing && m_bLastClimbUp)
    {
        m_State = ClawState_Standing;
        m_pClawAnimationComponent->ResumeAnimation();
        SetClawAnimation("stand");
    }
}

void ClawControllableComponent::VOnStopClimbing()
{
    m_pClawAnimationComponent->PauseAnimation();
}

namespace
{
    // CLAW.EXE 0x41f270. Coordinates are relative to Claw's origin, not his feet.
    SDL_Rect MeleeBounds(const Point& origin, Direction direction, const std::string& animation)
    {
        int nearX = 30, farX = 112, top = -2, bottom = 19;
        if (animation == "duckswipe")
        {
            farX = 105;
            top = 19;
            bottom = 37;
        }
        else if (animation == "kick" || animation == "uppercut" || animation == "punch")
        {
            nearX = 0;
            farX = 56;
            if (animation == "uppercut") top = -19;
        }
        return { (int)lround(origin.x) + (direction == Direction_Left ? -farX : nearX),
                 (int)lround(origin.y) + top, farX - nearX + 1, bottom - top + 1 };
    }

    // 0x434c30: a member of a stack has a fixed hit box. 0x473149:
    // a standalone crate uses the picture, even when sunk into the floor.
    SDL_Rect CrateBounds(Actor& actor, const Point& pos)
    {
        if (actor.GetComponent<StackedCrateComponent>().expired())
        {
            auto render = MakeStrongPtr(actor.GetComponent<ActorRenderComponent>());
            if (render) return render->VGetPositionRect();
        }
        return { (int)lround(pos.x) - 20, (int)lround(pos.y) - 20, 41, 41 };
    }

    // 0x41eb30 / 0x41ec30: use a thrust at range. A close attack must not
    // be picked at random when it cannot reach the object in front of Claw.
    const char* StandingAttack(const Point& origin, Direction direction)
    {
        const int facing = direction == Direction_Left ? -1 : 1;
        double nearest = 150;
        bool crateTarget = false;
        for (const auto& entry : g_pApp->GetGameLogic()->GetActorMap())
        {
            const auto& actor = entry.second;
            if (!actor || !actor->GetPositionComponent() || !actor->GetPhysicsComponent()) continue;
            const Point pos = actor->GetPositionComponent()->GetPosition();
            const double forward = (pos.x - origin.x) * facing;
            if (fabs(pos.y - origin.y) >= 100 || forward < -40 || forward > 240) continue;
            const bool crate = actor->GetPhysicsComponent()->IsCrate();
            if (!crate)
            {
                auto enemy = MakeStrongPtr(actor->GetComponent<EnemyAIComponent>());
                if (!enemy || enemy->IsDead() || enemy->IsCarried()) continue;
            }
            auto health = MakeStrongPtr(actor->GetComponent<HealthComponent>());
            if (!health || health->GetHealth() <= 0) continue;
            double edge = forward - actor->GetPhysicsComponent()->GetBodyWidth() / 2;
            if (crate)
            {
                const SDL_Rect box = CrateBounds(*actor, pos);
                if (!box.w || !box.h) continue;
                edge = facing > 0 ? box.x - origin.x : origin.x - (box.x + box.w - 1);
                // Crates use the non-grabbable target adjustment in 0x41eb30.
                edge += 48;
            }
            if (crate ? edge <= 0 : forward <= 0) continue;
            // Compare against the facing edge of Claw's standing hit box.
            const double distance = edge - (facing > 0 ? 15 : 16);
            if (distance >= nearest) continue;
            nearest = distance;
            crateTarget = crate;
        }
        if (crateTarget || (nearest >= 32 && nearest < 150)) return "swipe";
        static const char* attacks[] = { "swipe", "uppercut", "punch", "kick" };
        if (nearest < 32) return attacks[1 + rand() % 3];
        int choice = rand() % 4;
        if (choice == 0 || choice == 3) choice = rand() % 4;
        return attacks[choice];
    }

    void StrikeCrates(const SDL_Rect& attack, int damage, int source)
    {
        // Take one snapshot. A broken crate can spawn loot and start moving
        // its neighbours, so do not mutate the actor map during traversal.
        std::vector<std::pair<shared_ptr<HealthComponent>, Point>> hits;
        for (const auto& entry : g_pApp->GetGameLogic()->GetActorMap())
        {
            const auto& actor = entry.second;
            if (!actor || !actor->GetPhysicsComponent() || !actor->GetPhysicsComponent()->IsCrate() ||
                !actor->GetPositionComponent()) continue;
            const Point pos = actor->GetPositionComponent()->GetPosition();
            if (fabs(pos.x - attack.x) > attack.w + 100 || fabs(pos.y - attack.y) > attack.h + 100) continue;
            const SDL_Rect box = CrateBounds(*actor, pos);
            SDL_Rect overlap;
            if (!SDL_IntersectRect(&attack, &box, &overlap)) continue;
            auto health = MakeStrongPtr(actor->GetComponent<HealthComponent>());
            if (health && health->GetHealth() > 0)
                hits.emplace_back(health, Point(overlap.x + overlap.w / 2, overlap.y + overlap.h / 2));
        }
        for (const auto& hit : hits)
            hit.first->AddHealth(-damage, DamageType_MeleeAttack, hit.second, source);
    }
}

void ClawControllableComponent::OnAttack()
{
    if (m_CarriedKegId != 0 ||
        IsAttackingOrShooting() ||
        m_State == ClawState_Climbing ||
        m_State == ClawState_TakingDamage ||
        m_State == ClawState_Frozen ||
        m_State == ClawState_Dying ||
        m_State == ClawState_HoldingRope ||
        m_bFrozen)
    {
        return;
    }

    if (m_State == ClawState_Falling ||
        m_State == ClawState_Jumping)
    {
        SetClawAnimation("jumpswipe");
        m_State = ClawState_JumpAttacking;
        m_AttackEndLeftMs = 0;
    }
    else if (IsDucking())
    {
        SetClawAnimation("duckswipe");
        m_State = ClawState_DuckAttacking;
        m_AttackEndLeftMs = 0;
    }
    else
    {
        // Elemental swords always use the swipe animation.
        if (m_pPowerupComponent->HasPowerup(PowerupType_FireSword) ||
            m_pPowerupComponent->HasPowerup(PowerupType_FrostSword) ||
            m_pPowerupComponent->HasPowerup(PowerupType_LightningSword))
        {
            SetClawAnimation("swipe");
        }
        else
        {
            std::string attack = StandingAttack(m_pPositionComponent->GetPosition(), m_Direction);
            SetClawAnimation(m_pClawAnimationComponent->HasAnimation(attack) ? attack : "swipe");
        }
        
        m_State = ClawState_Attacking;
        m_AttackEndLeftMs = 0;
    }

    // If its one of the magic swords, play its corresponding sound

    if (m_pPowerupComponent->HasPowerup(PowerupType_FireSword))
    {
        SoundInfo soundInfo(SOUND_CLAW_FIRE_SWORD);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }
    else if (m_pPowerupComponent->HasPowerup(PowerupType_FrostSword))
    {
        SoundInfo soundInfo(SOUND_CLAW_FROST_SWORD);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }
    else if (m_pPowerupComponent->HasPowerup(PowerupType_LightningSword))
    {
        SoundInfo soundInfo(SOUND_CLAW_LIGHTNING_SWORD);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }
}

void ClawControllableComponent::OnFire(bool outOfAmmo)
{
    if (m_CarriedKegId != 0 ||
        IsAttackingOrShooting() ||
        m_State == ClawState_Climbing ||
        m_State == ClawState_Dying || 
        m_State == ClawState_TakingDamage ||
        m_State == ClawState_Frozen ||
        m_State == ClawState_HoldingRope ||
        m_bFrozen)
    {
        return;
    }

    AmmoType activeAmmoType = m_pAmmoComponent->GetActiveAmmoType();
    if (m_State == ClawState_Falling ||
        m_State == ClawState_Jumping)
    {
        if (activeAmmoType == AmmoType_Pistol)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("jumppistol");
            }
            else
            {
                SetClawAnimation("emptyjumppistol");
            }
        }
        else if (activeAmmoType == AmmoType_Magic)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("jumpmagic");
            }
            else
            {
                SetClawAnimation("emptyjumpmagic");
            }
        }
        else if (activeAmmoType == AmmoType_Dynamite)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("jumpdynamite");
            }
            else
            {
                SetClawAnimation("emptyjumpdynamite");
            }
        }
        m_State = ClawState_JumpShooting;
    }
    else if (IsDucking())
    {
        if (activeAmmoType == AmmoType_Pistol)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("duckpistol");
            }
            else
            {
                SetClawAnimation("duckemptypistol");
            }
        }
        else if (activeAmmoType == AmmoType_Magic)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("duckmagic");
            }
            else
            {
                SetClawAnimation("duckemptymagic");
            }
        }
        else if (activeAmmoType == AmmoType_Dynamite)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("duckpredynamite");
            }
            else
            {
                SetClawAnimation("duckemptydynamite");
            }
        }
        m_State = ClawState_DuckAttacking;
        m_AttackEndLeftMs = 0;
    }
    else
    {
        if (activeAmmoType == AmmoType_Pistol)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("pistol");
            }
            else
            {
                SetClawAnimation("emptypistol");
            }
        }
        else if (activeAmmoType == AmmoType_Magic)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("magic");
            }
            else
            {
                SetClawAnimation("emptymagic");
            }
        }
        else if (activeAmmoType == AmmoType_Dynamite)
        {
            if (m_pAmmoComponent->CanFire())
            {
                SetClawAnimation("predynamite");
            }
            else
            {
                SetClawAnimation("emptydynamite");
            }
        }
        m_State = ClawState_Shooting;
    }
}

void ClawControllableComponent::OnFireEnded()
{
    if (m_pClawAnimationComponent->GetCurrentAnimationName().find("predynamite") != std::string::npos)
    {
        if (IsDucking())
        {
            SetClawAnimation("duckpostdynamite");
        }
        else
        {
            SetClawAnimation("postdynamite");
        }
    }
}

bool ClawControllableComponent::CanMove()
{
    if ((m_State == ClawState_Shooting && m_pClawAnimationComponent->GetCurrentAnimationName() != "predynamite") ||
        m_State == ClawState_Attacking ||
        m_State == ClawState_Dying ||
        m_State == ClawState_DuckAttacking ||
        m_State == ClawState_DuckShooting ||
        m_State == ClawState_TakingDamage ||
        m_State == ClawState_Frozen ||
        m_pClawAnimationComponent->GetCurrentAnimationName() == "land" ||
        (m_LookingUpTime > g_pApp->GetGlobalOptions()->startLookUpOrDownTime) ||
        m_bFrozen)
    {
        return false;
    }

    return true;
}

bool ClawControllableComponent::Grab()
{
    if (m_bFrozen || IsDying() || !m_pPhysicsComponent->IsOnGround() || IsHoldingRope() || IsClimbing())
    {
        return false;
    }
    m_bGrabbed = true;
    m_bFrozen = true;
    m_InputPresses = 0;
    m_State = ClawState_Standing;
    g_pApp->GetGameLogic()->VGetGamePhysics()->VSetLinearSpeed(m_pOwner->GetGUID(), Point(0, 0));
    SetClawAnimation("stand");
    return true;
}

void ClawControllableComponent::StartHugged(const Point& position, bool mirrored)
{
    if (!IsGrabbed())
    {
        return;
    }
    shared_ptr<IGamePhysics> pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    const Point me = m_pPositionComponent->GetPosition();
    if (!pPhysics->VRayCast(me, Point(position.x + (position.x > me.x ? 20 : -20), me.y), CollisionFlag_Solid).foundIntersection)
    {
        pPhysics->VSetPosition(m_pOwner->GetGUID(), Point(position.x, me.y));
    }
    m_pRenderComponent->SetMirrored(mirrored);
    SetClawAnimation("hug");
}

void ClawControllableComponent::Release()
{
    if (!m_bGrabbed)
    {
        return;
    }
    m_bGrabbed = false;
    if (!m_bFrozen)
    {
        return;     // hit by somebody else meanwhile
    }
    m_bFrozen = false;
    if (!IsDying())
    {
        m_State = ClawState_Standing;
        SetClawAnimation("stand");
    }
}

bool ClawControllableComponent::IsActorFrozen()
{
    if (m_FrozenTime && m_FrozenTime < g_pApp->GetGlobalOptions()->freezeTime)
    {
        return true;
    }

    if (m_State == ClawState_Frozen)
    {
        m_State = ClawState_None;
    }

    return false;
}

void ClawControllableComponent::SetCurrentPhysicsState()
{
    if (m_pPhysicsComponent->IsFalling())
    {
        SetClawAnimation("fall");
        m_State = ClawState_Falling;
    }
    else if (m_pPhysicsComponent->IsJumping())
    {
        SetClawAnimation("jump");
        m_State = ClawState_Jumping;
    }
    else if (IsDucking())
    {
        SetClawAnimation("duck");
        m_State = ClawState_Ducking;
    }
    else if (m_pPhysicsComponent->IsOnGround())
    {
        SetClawAnimation("stand");
        m_State = ClawState_Standing;
    }
    else if (m_State == ClawState_HoldingRope)
    {
        SetClawAnimation("swing");
        m_pPhysicsComponent->SetGravityScale(0.0f);
        return;
    }
    else
    {
        SetClawAnimation("fall");
        m_State = ClawState_Standing;
        //LOG_ERROR("Unknown physics state. Assume falling");
    }

    m_pPhysicsComponent->RestoreGravityScale();
}

void ClawControllableComponent::VOnAnimationFrameChanged(Animation* pAnimation, AnimationFrame* pLastFrame, AnimationFrame* pNewFrame)
{
    const std::string animName = pAnimation->GetName();

    // Footstep feedback: a tiny buzz at the two foot-plant frames of the walk
    // cycle (~1/4 and ~3/4 through), computed from the frame count so it works
    // regardless of how many frames the walk animation has. Makes movement feel
    // alive without a constant rumble.
    if (animName == "walk")
    {
        uint32 total = pAnimation->GetAnimFramesSize();
        if (total >= 4)
        {
            uint32 idx = pNewFrame->idx;
            if (idx == total / 4 || idx == (total * 3) / 4)
            {
                HapticFeedback::Trigger(HapticPreset::Step);
            }
        }
    }

    if (animName.find("predynamite") != std::string::npos && pAnimation->IsAtLastAnimFrame())
    {
        pAnimation->Pause();
        return;
    }

    // Shooting, only magic and pistol supported at the moment
    if (((animName.find("pistol") != std::string::npos) && pNewFrame->hasEvent) ||
        ((animName.find("magic") != std::string::npos) && pNewFrame->hasEvent) ||
        ((animName.find("dynamite") != std::string::npos) && pNewFrame->hasEvent))
    {
        if (m_pAmmoComponent->CanFire())
        {
            AmmoType projectileType = m_pAmmoComponent->GetActiveAmmoType();
            int32 offsetX = 50;
            if (m_Direction == Direction_Left) { offsetX *= -1; }
            int32 offsetY = -20;
            if (IsDucking()) { offsetY += 40; }

            // Dynamite hacks
            Point initialImpulse(0, 0);
            if (animName.find("postdynamite") != std::string::npos)
            {
                initialImpulse.Set(10, -10);
                float factor = (float)m_ThrowingTime / (float)2000.0f;
                initialImpulse.x *= factor;
                initialImpulse.y *= factor;
            }
            else if (animName == "jumpdynamite")
            {
                initialImpulse.Set(3.2, 0);
            }

            const Point projectilePosition(m_pPositionComponent->GetX() + offsetX,
                                           m_pPositionComponent->GetY() + offsetY);
            const bool duelPlayer = Race::IsDuel() && Race::PlayerIndexOf(m_pOwner->GetGUID()) >= 0;
            if (Race::IsNetwork() && Race::IsBattle() && projectileType == AmmoType_Pistol)
                Race::OnPlayerFired(m_pOwner->GetGUID(), projectilePosition, m_Direction == Direction_Left);
            if (duelPlayer)
            {
                if (projectileType == AmmoType_Pistol)
                {
                    Race::OnPlayerFired(m_pOwner->GetGUID(), projectilePosition, m_Direction == Direction_Left);
                }
            }
            else
            {
                ActorTemplates::CreateClawProjectile(projectileType, m_Direction, projectilePosition,
                    m_pOwner->GetGUID(), initialImpulse);
            }

            int soundPlayChance = 33;
            if (!m_pExclamationMark->IsActive() && 
                Util::RollDice(soundPlayChance) &&
                animName.find("duck") == std::string::npos &&
                animName.find("jump") == std::string::npos)
            {
                if (projectileType == AmmoType_Pistol)
                {
                    SoundInfo soundInfo(SOUND_CLAW_KILL_PISTOL1);
                    soundInfo.soundVolume = 200;
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                        new EventData_Request_Play_Sound(soundInfo)));
                    m_pExclamationMark->Activate(Util::GetSoundDurationMs(SOUND_CLAW_KILL_PISTOL1));
                }
                else if ((projectileType == AmmoType_Dynamite) && Util::RollDice(soundPlayChance))
                {
                    SoundInfo soundInfo(SOUND_CLAW_SCREW_ALL_THIS);
                    soundInfo.soundVolume = 200;
                    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                        new EventData_Request_Play_Sound(soundInfo)));
                    m_pExclamationMark->Activate(Util::GetSoundDurationMs(SOUND_CLAW_SCREW_ALL_THIS));
                }
            }

            if (IsDucking())
            {
                SetCurrentPhysicsState();
            }

            if (!g_pApp->GetGameCheats()->clawInfiniteAmmo)
            {
                // TODO: Better name of this method ? 
                m_pAmmoComponent->OnFired();
            }
        }
    }

    if (((animName.find("pistol") != std::string::npos) || 
        (animName.find("magic") != std::string::npos) || 
        (animName.find("dynamite") != std::string::npos))
        && pAnimation->IsAtLastAnimFrame())
    {
        SetCurrentPhysicsState();
    }
    else if ((animName == "swipe" ||
            animName == "kick" ||
            animName == "punch" ||
            animName == "uppercut" ||
            animName == "jumpswipe" ||
            animName == "duckswipe"))
    {
        // ANI sound events can precede contact. Keep a fallback for custom
        // animations without any contact marker.
        const auto& frames = pAnimation->GetAnimFrames();
        if (pNewFrame->meleeContact ||
            ((animName == "swipe" ? pNewFrame->idx == 3 : pNewFrame->hasEvent) &&
             std::none_of(frames.begin(), frames.end(), [](const AnimationFrame& f) { return f.meleeContact; })))
        {
            Point position = m_pPositionComponent->GetPosition();
            Point positionOffset(60, 20);
            if (animName == "jumpswipe")
            {
                positionOffset.y -= 10;
                positionOffset.x += 5;
            }
            if (m_Direction == Direction_Left)
            {
                positionOffset = Point(-1.0 * positionOffset.x, positionOffset.y);
            }
            position += positionOffset;

            if (m_pPowerupComponent->HasPowerup(PowerupType_FireSword))
            {
                ActorTemplates::CreateActor_Projectile(
                    ActorPrototype_FireSwordProjectile,
                    position,
                    m_Direction,
                    m_pOwner->GetGUID());
            }
            else if (m_pPowerupComponent->HasPowerup(PowerupType_FrostSword))
            {
                ActorTemplates::CreateActor_Projectile(
                    ActorPrototype_FrostSwordProjectile,
                    position,
                    m_Direction,
                    m_pOwner->GetGUID());
            }
            else if (m_pPowerupComponent->HasPowerup(PowerupType_LightningSword))
            {
                ActorTemplates::CreateActor_Projectile(
                    ActorPrototype_LightningSwordProjectile,
                    position,
                    m_Direction,
                    m_pOwner->GetGUID());
            }
            else
            {
                int damage = 10;

                // When Claw is ducking he deals 1/2 damage
                if (IsDucking())
                {
                    damage = 5;
                }
                if (m_pPowerupComponent->HasPowerup(PowerupType_Catnip))
                {
                    // CLAW.EXE: catnip doubles the sword damage (5 -> 10,
                    // ducking 2 -> 4) instead of killing with one hit.
                    damage = g_pApp->GetGlobalOptions()->originalMovement ? damage * 2 : 100;
                }

                const SDL_Rect attack = MeleeBounds(m_pPositionComponent->GetPosition(), m_Direction, animName);
                StrikeCrates(attack, damage, m_pOwner->GetGUID());
                ActorTemplates::CreateAreaDamage(
                    Point(attack.x + attack.w / 2, attack.y + attack.h / 2),
                    Point(attack.w, attack.h),
                    damage,
                    CollisionFlag_ClawAttack,
                    "Rectangle",
                    DamageType_MeleeAttack,
                    m_Direction,
                    m_pOwner->GetGUID());
            }
        }
        if (pAnimation->IsAtLastAnimFrame())
        {
            // CLAW.EXE: Claw stays in the blow until its last frame has been shown
            // for its whole time (a walk resumes ~100-150 ms later than at the start
            // of the last frame); a last frame with no time ends it at once
            const int lastMs = pNewFrame ? (int)pNewFrame->duration : 0;
            if (lastMs > 0 && g_pApp->GetGlobalOptions()->originalMovement)
            {
                m_AttackEndLeftMs = lastMs;
            }
            else
            {
                SetCurrentPhysicsState();
            }
        }
    }

    if (animName == "lookup" && pAnimation->IsAtLastAnimFrame())
    {
        pAnimation->Pause();
    }
}

// Claw's falling death: a small hop, then down past the bottom of the
// screen with the camera standing still (as in the original game).
void ClawControllableComponent::UpdateDeathFall(uint32 msDiff)
{
    if (!m_bDeathFall) return;

    m_DeathFallTime += msDiff;
    const double dt = msDiff / 1000.0;
    m_DeathFallSpeed += 2250.0 * dt;
    Point pos = m_pPositionComponent->GetPosition();
    pos.y += m_DeathFallSpeed * dt;
    m_pPositionComponent->SetPosition(pos);
    if (g_pApp->GetGameLogic() && g_pApp->GetGameLogic()->VGetGamePhysics())
    {
        g_pApp->GetGameLogic()->VGetGamePhysics()->VSetPosition(m_pOwner->GetGUID(), pos);
    }
    IEventMgr::Get()->VTriggerEvent(IEventDataPtr(new EventData_Move_Actor(m_pOwner->GetGUID(), pos)));

    // Off the screen (or, in any case, after 2.5 s): the circle closes
    bool offScreen = false;
    if (HumanView* pHumanView = g_pApp->GetHumanView())
    {
        if (shared_ptr<CameraNode> pCamera = pHumanView->GetCamera())
        {
            SDL_Rect cam = pCamera->GetCameraRect();
            SDL_Rect body = m_pRenderComponent->VGetPositionRect();
            offScreen = body.y > cam.y + cam.h;
        }
    }
    // CLAW.EXE ends the falling death after 800 px
    const bool fallenFar = pos.y - m_DeathPosition.y > 800.0;
    if (offScreen || fallenFar || m_DeathFallTime > 2500)
    {
        Animation* pAnimation = m_pClawAnimationComponent->GetCurrentAnimation().get();
        if (pAnimation) FinishDeath(pAnimation);
        else m_bDeathFall = false;
    }
}

void ClawControllableComponent::FinishDeath(Animation* pAnimation)
{
    shared_ptr<LifeComponent> pClawLifeComponent = MakeStrongPtr(m_pOwner->GetComponent<LifeComponent>());
    assert(pClawLifeComponent != nullptr);

    int remainingLives = pClawLifeComponent->GetLives() - 1;

    // A falling death: the circle closes where Claw died, not where he
    // left the screen; the camera follows him again.
    const bool fell = m_bDeathFall;
    m_bDeathFall = false;
    if (fell)
    {
        if (HumanView* pHumanView = g_pApp->GetHumanView())
        {
            if (shared_ptr<CameraNode> pCamera = pHumanView->GetCamera()) pCamera->SetHold(false);
        }
        if (g_pApp->GetGameLogic() && g_pApp->GetGameLogic()->VGetGamePhysics())
        {
            g_pApp->GetGameLogic()->VGetGamePhysics()->VActivate(m_pOwner->GetGUID());
        }
    }

    // CLAW.EXE 0x41d800: the death animation stops on its last frame and stays
    // there while the circle closes. Ours has just wrapped round to the first
    // one, and the circle's picture is taken in the event below.
    if (!fell)
    {
        pAnimation->SetAnimationFrame((int)pAnimation->GetAnimFramesSize() - 1);
        pAnimation->Pause();
        AnimationFrame* pLast = pAnimation->GetCurrentAnimationFrame();
        m_pRenderComponent->SetImage(pLast->imageName, pLast->offsetX, pLast->offsetY);
    }

    shared_ptr<EventData_Claw_Died> pEvent(new EventData_Claw_Died(
        m_pOwner->GetGUID(),
        fell ? m_DeathPosition : m_pPositionComponent->GetPosition(),
        remainingLives));
    IEventMgr::Get()->VTriggerEvent(pEvent);

    // On the final death (no lives left) there is no respawn — freeze Claw in
    // his lying-down death pose instead of restoring physics/gravity/visibility,
    // which would animate him back up to standing. The spikedeath animation is
    // [0: falling, 1: lying down, 2: vanish]; pin to the lying-down frame (1),
    // not the last frame (which is the disappear frame for the normal respawn).
    if (remainingLives < 0)
    {
        // Freeze on the lying-down death frame. The spikedeath animation is
        // [0: falling, 1: lying down, 2: vanish]; pin frame 1, not the last
        // frame (the disappear frame used for the normal respawn).
        uint32 frameCount = pAnimation->GetAnimFramesSize();
        uint32 restFrame = frameCount >= 2 ? 1 : 0;
        pAnimation->SetAnimationFrame(restFrame);
        pAnimation->Pause();
        // SetAnimationFrame only updates the animation's current-frame data; the
        // rendered sprite is fed separately via the render component. Push the
        // pinned frame's image directly so the lying-down sprite actually shows
        // (otherwise the last image pushed — the loop-wrap frame — keeps drawing).
        AnimationFrame* pRestFrame = pAnimation->GetCurrentAnimationFrame();
        if (m_pRenderComponent && pRestFrame)
        {
            m_pRenderComponent->SetImage(pRestFrame->imageName, pRestFrame->offsetX, pRestFrame->offsetY);
        }
    }
    else
    {
        SetCurrentPhysicsState();
        m_pPhysicsComponent->RestoreGravityScale();
        m_pRenderComponent->SetVisible(true);
    }
}

void ClawControllableComponent::VOnAnimationLooped(Animation* pAnimation)
{
    std::string animName = pAnimation->GetName();
    if (pAnimation->GetName().find("death") != std::string::npos)
    {
        // (a falling death ends when Claw is off the screen, not here)
        if (!m_bDeathFall)
        {
            FinishDeath(pAnimation);
        }
    }
    else if (animName == "damage1" ||
             animName == "damage2")
    {
        SetCurrentPhysicsState();
    }
    else if (animName == "land")
    {
        SetClawAnimation("stand");
    }
}

bool ClawControllableComponent::IsAttackingOrShooting()
{
    if (m_State == ClawState_Shooting ||
        m_State == ClawState_JumpShooting ||
        m_State == ClawState_DuckShooting ||
        m_State == ClawState_Attacking ||
        m_State == ClawState_DuckAttacking ||
        m_State == ClawState_JumpAttacking)
    {
        return true;
    }

    return false;
}

void ClawControllableComponent::VOnHealthBelowZero(DamageType damageType, int sourceActorId)
{
    if (m_State == ClawState_Dying)
    {
        return;
    }

    IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Claw_Health_Below_Zero(m_pOwner->GetGUID())));

    // CLAW.EXE: CLAW_SPIKEDEATH in a death tile (spikes, water, tar, lava),
    // CLAW_FALLDEATH for every other death - Claw drops from where he stood,
    // from rest, at 2250 px/s², and the life is lost after 800 px.
    std::string fallDeathAnim = "falldeath";
    const bool hasFallDeath = damageType != DamageType_DeathTile &&
                              m_pClawAnimationComponent->HasAnimation(fallDeathAnim);
    const std::string curAnim = m_pClawAnimationComponent->GetCurrentAnimationName();
    if (curAnim != "spikedeath" && curAnim != "falldeath")
    {
        SetClawAnimation(hasFallDeath ? "falldeath" : "spikedeath");
        m_pPhysicsComponent->SetGravityScale(0.0f);
        m_State = ClawState_Dying;

        // Not into a death tile: Claw falls off the screen (the camera stays)
        if (damageType != DamageType_DeathTile)
        {
            m_bDeathFall = true;
            m_DeathFallSpeed = hasFallDeath ? 0.0 : -450.0;
            m_DeathFallTime = 0;
            m_DeathPosition = m_pPositionComponent->GetPosition();
            if (g_pApp->GetGameLogic() && g_pApp->GetGameLogic()->VGetGamePhysics())
            {
                g_pApp->GetGameLogic()->VGetGamePhysics()->VDeactivate(m_pOwner->GetGUID());
            }
            if (HumanView* pHumanView = g_pApp->GetHumanView())
            {
                if (shared_ptr<CameraNode> pCamera = pHumanView->GetCamera()) pCamera->SetHold(true);
            }
            // (no falldeath animation: the falling pose, frame 0 of spikedeath)
            Animation* pAnimation = hasFallDeath ? nullptr : m_pClawAnimationComponent->GetCurrentAnimation().get();
            if (pAnimation)
            {
                pAnimation->SetAnimationFrame(0);
                pAnimation->Pause();
                AnimationFrame* pFrame = pAnimation->GetCurrentAnimationFrame();
                if (pFrame) m_pRenderComponent->SetImage(pFrame->imageName);
            }
        }

        // Regular deaths use Claw's own death cry. (Upstream played the level 1
        // spike sound for every death; FALLDEATH.WAV was defined but unused.)
        std::string deathSound = (damageType == DamageType_DeathTile) ? SOUND_CLAW_DEATH_SPIKES
                                                                      : SOUND_CLAW_DEATH_CONVENTIONAL;

        // TODO: When claw dies, in the original game he falls off the screen and respawns
        if (damageType == DamageType_DeathTile)
        {
            int currentLevel = g_pApp->GetGameLogic()->GetCurrentLevelData()->GetLevelNumber();

            // Sound should be always like this
            deathSound = "/LEVEL" + ToStr(currentLevel) + "/SOUNDS/DEATHTILE.WAV";

            // Check if we fell into some stuff (tar, water) - if yes, hide Claw's body since he is underwater 
            // or something similar
            if (ClawLevelUtil::CreateSpecialDeathEffect(m_pPositionComponent->GetPosition(), currentLevel) != nullptr)
            {
                m_pRenderComponent->SetVisible(false);
            }
        }
        
        SoundInfo soundInfo(deathSound);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));
    }

    if (m_bIsInBossFight)
    {
        IEventMgr::Get()->VQueueEvent(IEventDataPtr(new EventData_Boss_Fight_Ended(false)));
    }
}

void ClawControllableComponent::VOnHealthChanged(int32 oldHealth, int32 newHealth, DamageType damageType, Point impactPoint, int sourceActorId)
{
    // If claw still has health
    if (newHealth <= 0) {
        return;
    } 

    if (damageType == DamageType_BearHug) {
        return;
    }

    if (damageType == DamageType_SirenProjectile) {
        SetClawAnimation("freeze");
        AddFrozenTime(1);
        m_State = ClawState_Frozen;
        // Since this is abit hacky, return as soon as possible into the method
        return;
    }

    // When claw takes damage but does not actually die
    if (oldHealth > newHealth)
    {
        // CLAW.EXE: a boss that hits him during its intro (Katherine does, 1.6 s in) frees
        // him - he takes the hit and is controlled again before the fight flag
        // (measured: he walks and strikes from 5 s, the fight starts at 10.6 s)
        if (m_bFrozen && g_pApp->GetGlobalOptions()->originalMovement)
        {
            m_bFrozen = false;
        }

        // When Claw is holding rope his animation does not change
        if (m_State != ClawState_HoldingRope)
        {
            if (Util::GetRandomNumber(0, 1) == 0)
            {
                SetClawAnimation("damage1");
            }
            else
            {
                SetClawAnimation("damage2");
            }
        }

        if (damageType == DamageType_Trident) {
            Point explosionPoint(m_pPositionComponent->GetX() + 50, m_pPositionComponent->GetY());
            ActorTemplates::CreateSingleAnimation(explosionPoint, AnimationType_TridentExplosion);
        }

        // Play random "take damage" sound
        int takeDamageSoundIdx = Util::GetRandomNumber(0, m_TakeDamageSoundList.size() - 1);
        SoundInfo soundInfo(m_TakeDamageSoundList[takeDamageSoundIdx]);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
            new EventData_Request_Play_Sound(soundInfo)));

        Point knockback(-10, 0);
        if (m_pRenderComponent->IsMirrored())
        {
            knockback = Point(knockback.x * -1.0, knockback.y);
        }

        // TODO: How to make this work well with enemy damage auras ?
        /*m_pPositionComponent->SetPosition(m_pPositionComponent->GetX() + knockback.x, m_pPositionComponent->GetY() + knockback.y);

        shared_ptr<EventData_Teleport_Actor> pEvent(new EventData_Teleport_Actor
            (m_pOwner->GetGUID(), m_pPositionComponent->GetPosition()));
        IEventMgr::Get()->VQueueEvent(pEvent);*/

        // CLAW.EXE (measured under Wine): a hit on the ground slides Claw 3 px per
        // 1/60 s (180 px/s) away from whoever struck for 150 ms - about 27 px,
        // less where a wall stops him
        m_KnockbackLeftMs = 0;
        if (g_pApp->GetGlobalOptions()->originalMovement &&
            m_State != ClawState_HoldingRope && !IsClimbing() &&
            m_pPhysicsComponent->IsOnGround())
        {
            double dir = m_pRenderComponent->IsMirrored() ? 1.0 : -1.0;
            StrongActorPtr pSource = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(sourceActorId));
            if (pSource && pSource->GetPositionComponent())
            {
                double sx = pSource->GetPositionComponent()->GetX();
                if (sx > m_pPositionComponent->GetX() + 0.5) dir = -1.0;
                else if (sx < m_pPositionComponent->GetX() - 0.5) dir = 1.0;
            }
            m_KnockbackDir = dir;
            m_KnockbackLeftMs = 150;
        }

        m_pHealthComponent->SetInvulnerable(true);
        // CLAW.EXE: after a hit Claw cannot be hurt for 834-850 ms (measured: officers
        // striking every 834 ms hit him every second blow, LaRaux's blows 850 ms apart both)
        m_TakeDamageTimeLeftMs = g_pApp->GetGlobalOptions()->originalMovement ? 845 : m_TakeDamageDuration;
        m_pPhysicsComponent->SetGravityScale(0.0f);
        
        if (m_State != ClawState_HoldingRope)
        {
            m_State = ClawState_TakingDamage;
        }

        // Spawn graphics in the hit point
        ActorTemplates::CreateSingleAnimation(impactPoint, AnimationType_BlueHitPoint);
        Util::PlayRandomHitSound();
    }
}

bool ClawControllableComponent::IsDucking()
{
    return (m_State == ClawState_Ducking ||
        m_State == ClawState_DuckAttacking ||
        m_State == ClawState_DuckShooting);
}

void ClawControllableComponent::OnDuck()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    if (m_CarriedKegId != 0)
    {
        return;
    }
    if (!IsDucking())
    {
        SetClawAnimation("duck");
        m_State = ClawState_Ducking;
    }
}

void ClawControllableComponent::OnStand()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    m_State = ClawState_Standing;
    SetCurrentPhysicsState();
}

bool ClawControllableComponent::IsClimbing()
{
    return m_pClawAnimationComponent->GetCurrentAnimationName().find("climb") != std::string::npos &&
        !m_pClawAnimationComponent->GetCurrentAnimation()->IsPaused();
}

void ClawControllableComponent::VOnAttachedToRope()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    SetClawAnimation("swing");
    m_pPhysicsComponent->SetGravityScale(0.0f);

    m_State = ClawState_HoldingRope;

    m_pPhysicsComponent->OnAttachedToRope();
}

void ClawControllableComponent::VDetachFromRope()
{
    if (m_State == ClawState_Dying) return;   // (dead: a landing in the same step must not stand him up)
    m_State = ClawState_Jumping;
    m_pPhysicsComponent->RestoreGravityScale();

    SetCurrentPhysicsState();

    m_pPhysicsComponent->OnDetachedFromRope();
}

void ClawControllableComponent::BossFightStartedDelegate(IEventDataPtr pEvent)
{
    m_TakeDamageDuration = 500;

    m_bIsInBossFight = true;
}

void ClawControllableComponent::BossFightEndedDelegate(IEventDataPtr pEvent)
{
    m_TakeDamageDuration = 500;

    m_bIsInBossFight = false;
}

void ClawControllableComponent::OnClawKilledEnemy(DamageType killDamageType, Actor* pKilledEnemyActor)
{
    assert(pKilledEnemyActor != NULL);

    static std::vector<std::string> s_OnEnemyKillSoundList =
    {
        SOUND_CLAW_KILL_MELEE1,
        SOUND_CLAW_KILL_MELEE2,
        SOUND_CLAW_KILL_MELEE3,
        SOUND_CLAW_KILL_MELEE4,
        SOUND_CLAW_KILL_MELEE5,
        SOUND_CLAW_KILL_MELEE6,
        SOUND_CLAW_LAND_LOVER1_SHORT,
        SOUND_CLAW_LAND_LOVER2_LONG
    };

    int soundPlayChance = 36;
    if ((killDamageType == DamageType_MeleeAttack) && 
        !m_pExclamationMark->IsActive() &&
        Util::RollDice(soundPlayChance))
    {
        std::string snd = Util::PlayRandomSoundFromList(s_OnEnemyKillSoundList, 260);
        m_pExclamationMark->Activate(Util::GetSoundDurationMs(snd));
    }
}
