#include "../../Physics/FixtureAABB.h"
#include "../../Util/ClawLevelUtil.h"
#include "../../Util/StartupTrace.h"
#include "PhysicsComponent.h"
#include "AnimationComponent.h"
#include "../../Physics/ClawPhysics.h"
#include "../../GameApp/BaseGameLogic.h"
#include "../../GameApp/BaseGameApp.h"
#include "RenderComponent.h"
#include "../../Graphics2D/Image.h"

#include "PositionComponent.h"
#include "ControllableComponent.h"
#include "PickupComponents/PickupComponent.h"
#include "ControllerComponents/PowerupComponent.h"

#include "../../Events/EventMgr.h"
#include "../../Events/Events.h"

const char* PhysicsComponent::g_Name = "PhysicsComponent";

PhysicsComponent::PhysicsComponent() :
    m_CanClimb(false),
    m_CanBounce(false),
    m_CanJump(false),
    m_MaxJumpHeight(0),
    m_GravityScale(0),
    m_Friction(0),
    m_Density(0),
    m_BodySize(Point(0, 0)),
    m_CurrentSpeed(Point(0, 0)),
    m_ConstantSpeed(Point(0, 0)),
    m_ClimbingSpeed(Point(0, 0)),
    m_HasConstantSpeed(false),
    m_NumFootContacts(0),
    m_IsClimbing(false),
    m_IsStopped(false),
    m_IsRunning(false),
    m_Direction(Direction_Right),
    m_IsFalling(false),
    m_IsJumping(false),
    m_IgnoreJump(false),
    m_HeightInAir(20),
    m_pControllableComponent(nullptr),
    m_pPhysics(nullptr),
    m_pTopLadderContact(NULL),
    m_pMovingPlatformContact(NULL),
    m_bClampToGround(false),
    m_DoNothingTimeout(0),
    m_bIsForcedUp(false),
    m_ForcedUpHeight(0),
    m_FallHeight(0.0f)
{ }

PhysicsComponent::~PhysicsComponent()
{
    m_pPhysics->VRemoveActor(m_pOwner->GetGUID());
}

bool PhysicsComponent::VInit(TiXmlElement* data)
{
    assert(data != NULL);

    m_pPhysics = g_pApp->GetGameLogic()->VGetGamePhysics();
    if (!m_pPhysics)
    {
        LOG_WARNING("Attemtping to create physics component without valid physics");
        return false;
    }

    if (TiXmlElement* pElem = data->FirstChildElement("CanClimb"))
    {
        m_CanClimb = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("CanBounce"))
    {
        m_CanBounce = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("CanJump"))
    {
        m_CanJump = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("JumpHeight"))
    {
        m_MaxJumpHeight = std::stoi(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("GravityScale"))
    {
        m_pActorBodyDef->gravityScale = std::stof(pElem->GetText());

        // Backwards compatibility, can be removed in future
        m_GravityScale = std::stof(pElem->GetText());
    }
    

    TiXmlElement* pBodySizeElem = data->FirstChildElement("CollisionSize");
    if (pBodySizeElem)
    {
        pBodySizeElem->Attribute("width", &m_pActorBodyDef->size.x);
        pBodySizeElem->Attribute("height", &m_pActorBodyDef->size.y);

        // Backwards compatibility, can be removed in future
        pBodySizeElem->Attribute("width", &m_BodySize.x);
        pBodySizeElem->Attribute("height", &m_BodySize.y);
    }

    // ActorBodyDef addition

    // Allowed types are: "Static", "Kinematic" and "Dynamic"
    if (TiXmlElement* pElem = data->FirstChildElement("BodyType"))
    {
        m_pActorBodyDef->bodyType = BodyTypeStringToEnum(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasFootSensor"))
    {
        m_pActorBodyDef->addFootSensor = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasCapsuleShape"))
    {
        m_pActorBodyDef->makeCapsule = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasBulletBehaviour"))
    {
        m_pActorBodyDef->makeBullet = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasSensorBehaviour"))
    {
        m_pActorBodyDef->makeSensor = std::string(pElem->GetText()) == "true";
    }
    // Allowed types are: "Solid", "Ground", "Climb", "Death", "Trigger", "Projectile"
    if (TiXmlElement* pElem = data->FirstChildElement("FixtureType"))
    {
        m_pActorBodyDef->fixtureType = FixtureTypeStringToEnum(pElem->GetText());
        m_IsCrate = m_pActorBodyDef->fixtureType == FixtureType_Crate;
    }
    if (TiXmlElement* pElem = data->FirstChildElement("PositionOffset"))
    {
        pElem->Attribute("x", &m_pActorBodyDef->positionOffset.x);
        pElem->Attribute("y", &m_pActorBodyDef->positionOffset.y);
    }
    if (TiXmlElement* pElem = data->FirstChildElement("CollisionShape"))
    {
        m_pActorBodyDef->collisionShape = pElem->GetText();
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasInitialSpeed"))
    {
        m_pActorBodyDef->setInitialSpeed = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("HasInitialImpulse"))
    {
        m_pActorBodyDef->setInitialImpulse = std::string(pElem->GetText()) == "true";
    }
    if (TiXmlElement* pElem = data->FirstChildElement("InitialSpeed"))
    {
        pElem->Attribute("x", &m_pActorBodyDef->initialSpeed.x);
        pElem->Attribute("y", &m_pActorBodyDef->initialSpeed.y);
    }
    if (TiXmlElement* pElem = data->FirstChildElement("CollisionFlag"))
    {
        m_pActorBodyDef->collisionFlag = CollisionFlag(std::stoi(pElem->GetText()));
    }
    if (TiXmlElement* pElem = data->FirstChildElement("CollisionMask"))
    {
        m_pActorBodyDef->collisionMask = std::stoul(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("Friction"))
    {
        m_pActorBodyDef->friction = std::stof(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("Density"))
    {
        m_pActorBodyDef->density = std::stof(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("Restitution"))
    {
        m_pActorBodyDef->restitution = std::stof(pElem->GetText());
    }
    if (TiXmlElement* pElem = data->FirstChildElement("PrefabType"))
    {
        //m_pActorBodyDef->prefabType = pElem->GetText();
    }

    for (TiXmlElement* pFixtureElem = data->FirstChildElement("ActorFixture");
        pFixtureElem != NULL; pFixtureElem = pFixtureElem->NextSiblingElement("ActorFixture"))
    {
        ActorFixtureDef fixtureDef = ActorTemplates::XmlToActorFixtureDef(pFixtureElem);

        m_pActorBodyDef->fixtureList.push_back(fixtureDef);
    }

    ParseValueFromXmlElem(&m_bClampToGround, data->FirstChildElement("ClampToGround"));

    return true;
}

void PhysicsComponent::VPostInit()
{
    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    assert(pPositionComponent);

    if (m_pActorBodyDef->collisionFlag != CollisionFlag_None)
    {
        m_pActorBodyDef->position = pPositionComponent->GetPosition();

        if (fabs(m_pActorBodyDef->size.x) < DBL_EPSILON || fabs(m_pActorBodyDef->size.y) < DBL_EPSILON)
        {
            shared_ptr<ActorRenderComponent> pRenderComponent =
                MakeStrongPtr(m_pOwner->GetComponent<ActorRenderComponent>(ActorRenderComponent::g_Name));
            assert(pRenderComponent);

            shared_ptr<Image> pImage = pRenderComponent ? MakeStrongPtr(pRenderComponent->GetCurrentImage()) : nullptr;
            if (!pImage)
            {
                // No picture to take the size from (wrong image path): a tiny
                // body instead of a crash while the level loads
                LOG_ERROR("Actor " + m_pOwner->GetName() + " has no image to size its body from");
                if (fabs(m_pActorBodyDef->size.x) < DBL_EPSILON) m_pActorBodyDef->size.x = 1;
                if (fabs(m_pActorBodyDef->size.y) < DBL_EPSILON) m_pActorBodyDef->size.y = 1;
            }
            else
            {

            // Also offset position
            m_pActorBodyDef->position = Point(m_pActorBodyDef->position.x + pImage->GetOffsetX(), m_pActorBodyDef->position.y + pImage->GetOffsetY());

            m_pActorBodyDef->size.x = pImage->GetWidth();
            m_pActorBodyDef->size.y = pImage->GetHeight();

            //LOG("-------- X: " + ToStr(pImage->GetOffsetX()) + " Y: " + ToStr(pImage->GetOffsetY()));

            for (ActorFixtureDef fixture : m_pActorBodyDef->fixtureList)
            {
                if (fixture.size.IsZero())
                {
                    fixture.size = Point(pImage->GetWidth(), pImage->GetHeight());
                }
            }

            // Things to pick up are taken from as far as in CLAW.EXE. Claw's box there reaches 49 px up and 48 down
            // from where he stands in ReClaw, 22 px before and 15 behind him (0x4183ad); his body here is 40 and 55, 20.
            // Treasure (0x471a23), warps, power-ups and lives (0x472122, 0x472541) are their picture and 6 px left
            // and right, 10 px up, 2 px down; health, ammo, magic and the piece of the map their picture alone.
            const bool wide = m_pOwner->GetComponent<TreasurePickupComponent>(TreasurePickupComponent::g_Name).lock() ||
                m_pOwner->GetComponent<TeleportPickupComponent>(TeleportPickupComponent::g_Name).lock() ||
                m_pOwner->GetComponent<PowerupPickupComponent>(PowerupPickupComponent::g_Name).lock() ||
                m_pOwner->GetComponent<LifePickupComponent>(LifePickupComponent::g_Name).lock();
            if (wide || m_pOwner->GetComponent<HealthPickupComponent>(HealthPickupComponent::g_Name).lock() ||
                m_pOwner->GetComponent<AmmoPickupComponent>(AmmoPickupComponent::g_Name).lock() ||
                m_pOwner->GetComponent<EndLevelPickupComponent>(EndLevelPickupComponent::g_Name).lock())
            {
                for (ActorFixtureDef& fixture : m_pActorBodyDef->fixtureList)
                {
                    if (fixture.fixtureType != FixtureType_Trigger) continue;
                    fixture.size = Point(pImage->GetWidth() + (wide ? 9 : -3), pImage->GetHeight() + (wide ? 13 : 1));
                    fixture.offset = Point(0, wide ? 3.5 : 7.5);
                }
            }

            // HACK:
//            if (m_pOwner->GetName() == "/LEVEL1/IMAGES/RATBOMB/*")
//            {
//                pImage->SetOffset(0, 0);
//            }
            }
        }

        m_pActorBodyDef->position += m_pActorBodyDef->positionOffset;
        m_pActorBodyDef->pActor = m_pOwner;

        const bool made = m_pPhysics->VAddActorBody(m_pActorBodyDef.get());
#ifdef OPENCLAW_STARTUP_TRACE
        if (made && m_pActorBodyDef->fixtureType == FixtureType_Trigger_GabrielButton &&
            m_pActorBodyDef->makeSensor && !m_bClampToGround)
            STARTUP_TRACE("Gabriel switch: sensor at " + m_pActorBodyDef->position.ToString());
#endif
        (void)made;
#if defined(RECLAW_LOWMEM)
        // Memory: 0.2 KB an actor, a thousand coins in level 9. (A body asked for
        // in the middle of a step is made after it, from this.)
        if (made)
        {
            m_MadeBodySize = m_pActorBodyDef->size;
            m_pActorBodyDef.reset();
        }
#endif
    }
    else
    {
        m_pPhysics->VAddDynamicActor(m_pOwner);
    }
}

bool PhysicsComponent::UsesFootProbes(const std::string& actorName)
{
    return (actorName == "Level5_TownGuard1" || actorName == "Level5_TownGuard2" ||
            actorName == "Level3_RobberThief") && !ClawLevelUtil::IsCustomLevel();
}

RaycastResult PhysicsComponent::ProbeFeet(IGamePhysics& physics, const Point& from, const Point& to)
{
    // Each body is 50 px wide. The centre can be over a 16 px seam
    // between planks or just past the edge of a ladder landing.
    RaycastResult best;
    for (int dx : { -16, 16 })
    {
        const Point offset(dx, 0);
        const auto floor = physics.VRayCast(from + offset, to + offset, CollisionFlag_Solid | CollisionFlag_Ground);
        if (floor.foundIntersection && (!best.foundIntersection || floor.deltaY < best.deltaY))
            best = floor;
    }
    return best;
}

void PhysicsComponent::VPostPostInit()
{
    if (m_bClampToGround)
    {
        auto pPositionComponent = m_pOwner->GetPositionComponent();
        // Position enemy to the floor
        Point fromPoint = pPositionComponent->GetPosition();
        Point toPoint = pPositionComponent->GetPosition() + Point(0, 100);
        RaycastResult raycastDown = m_pPhysics->VRayCast(fromPoint, toPoint, (CollisionFlag_Solid | CollisionFlag_Ground | CollisionFlag_All));
        if (!raycastDown.foundIntersection && UsesFootProbes(m_pOwner->GetName()))
        {
            raycastDown = ProbeFeet(*m_pPhysics, fromPoint, toPoint);
        }
        if (!raycastDown.foundIntersection && ClawLevelUtil::IsCustomLevel())
        {
            // Some editors place grounded enemies several tiles above the floor.
            // Ambushes spawn during play up to eight tiles above a moving
            // platform or the floor. Keep the four-tile limit for map loading.
            const bool spawned = g_pApp->GetGameLogic()->GetGameState() == GameState_IngameRunning;
            const Point end = fromPoint + Point(0, spawned ? 513 : 256);
            const auto floor = m_pPhysics->VRayCast(fromPoint, end, CollisionFlag_Solid | CollisionFlag_Ground);
            if (floor.foundIntersection)
            {
                const auto hazard = m_pPhysics->VRayCast(fromPoint, end, CollisionFlag_Death);
                if (!hazard.foundIntersection || hazard.deltaY > floor.deltaY) raycastDown = floor;
            }
        }
        if (!raycastDown.foundIntersection)
        {
            LOG_ERROR("Failed to get raycast result down from position: " + fromPoint.ToString() + " (" + m_pOwner->GetName() + ")");
            return;
        }

        double deltaY = raycastDown.deltaY - m_pPhysics->VGetAABB(m_pOwner->GetGUID(), true).h / 2;

        pPositionComponent->SetY(pPositionComponent->GetY() + deltaY - 1);
        const Point newPos = pPositionComponent->GetPosition();
#ifdef OPENCLAW_STARTUP_TRACE
        if (UsesFootProbes(m_pOwner->GetName()))
            STARTUP_TRACE("Campaign floor: " + m_pOwner->GetName() + " from " + fromPoint.ToString() + " to " + newPos.ToString());
#endif
        if (raycastDown.deltaY > 256)
            LOG_WARNING("Custom spawn: " + m_pOwner->GetName() + " grounded at " + newPos.ToString());
        m_pPhysics->VSetPosition(m_pOwner->GetGUID(), newPos);
        IEventMgr::Get()->VTriggerEvent(IEventDataPtr(
                new EventData_Move_Actor(m_pOwner->GetGUID(), newPos)));
    }
}

TiXmlElement* PhysicsComponent::VGenerateXml()
{
    TiXmlElement* baseElement = new TiXmlElement(VGetName());

    //

    return baseElement;
};

//-----------------------------------------------------------------------------
// PhysicsComponent::VUpdate
//
//    Used to control movement of:
//      - Controlled actor (Claw)
//
// TODO: HACK: (so I can easily search hacks and stuff): Note that this piece of code is absolutely terrible
// since I dont know how to properly implement character control system. I really am aware that this
// horrible state machine is pretty far from being acceptable. Given time this should be refactored.
//
void PhysicsComponent::VUpdate(uint32 msDiff)
{
    // Just move this to ClawControllerComponent update......................
    if (!m_pControllableComponent)
    {
        return;
    }

    assert(m_NumFootContacts >= 0);
    LeaveLadderTopEdge();
    //assert(m_IsJumping && m_IsFalling && "Cannot be jumping and falling at the same time");

    /*LOG("Jumping: " + ToStr((m_IsJumping)) + ", Falling: " + ToStr(m_IsFalling) + ", JumpHeight: " + ToStr(m_HeightInAir) + ", NumFootContacts: " + ToStr(m_NumFootContacts));
    LOG("Movement: " + m_CurrentSpeed.ToString());
    LOG(ToStr(m_OverlappingLaddersList.size()));
    LOG("Vel X: " + ToStr(GetVelocity().x) + ", Vel Y: " + ToStr(GetVelocity().y));
    LOG(ToStr(m_OverlappingKinematicBodiesList.size()));
    
    LOG("CLIMBING Y: " + ToStr(m_ClimbingSpeed.y));*/
    
    //LOG("ROPE_1: " + ToStr(m_pControllableComponent->VIsAttachedToRope()));


    if (!m_pControllableComponent->CanMove() && m_pControllableComponent->IsActorFrozen())
    {
        m_pControllableComponent->AddFrozenTime(msDiff);
    }
    else
    {
        m_pControllableComponent->SetFrozenTime(0);
    }

    m_DoNothingTimeout -= msDiff;
    if (m_DoNothingTimeout > 0)
    {
        SetVelocity(Point(0, 0));
        m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), 0.0f);
        m_CurrentSpeed.Set(0, 0);
        return;
    }

    if (m_pControllableComponent->VIsAttachedToRope())
    {
        m_CurrentSpeed.SetX(0);
        if (m_ClimbingSpeed.y > 0)
        {
            m_ClimbingSpeed.y = 0;
        }
    }

    if (!m_IsJumping && !m_OrigJump)
    {
        m_MaxJumpHeight = m_pControllableComponent->GetMaxJumpHeight();
    }

    if (m_bIsForcedUp)
    {
        if (m_IsFalling || m_pControllableComponent->VIsAttachedToRope() || m_pControllableComponent->IsClimbing())
        {
            m_bIsForcedUp = false;
            m_ForcedUpHeight = 0;
            m_MaxJumpHeight = (int)g_pApp->GetGlobalOptions()->maxJumpHeight;
        }
        else
        {
            m_MaxJumpHeight = m_ForcedUpHeight;
            m_CurrentSpeed.y = -10;
        }
    }


    if (m_OverlappingKinematicBodiesList.empty())
    {
        m_ExternalSourceSpeed.Set(0, 0);
    }

    if (m_pControllableComponent && !m_pControllableComponent->InPhysicsCapableState())
    {
        // (CLAW.EXE: a hit slides Claw away from the attacker for a moment)
        ClawControllableComponent* pClaw = dynamic_cast<ClawControllableComponent*>(m_pControllableComponent);
        SetVelocity(Point(pClaw ? pClaw->GetKnockbackSpeed() : 0, 0));
        m_CurrentSpeed = Point(0, 0);
        m_ClimbingSpeed = Point(0, 0);
        m_IsClimbing = false;
        // When Claw takes damage while ducking he stands up.. TODO: Think of better solution
        m_pPhysics->VScaleActor(m_pOwner->GetGUID(), 2.0);

        m_pControllableComponent->SetDuckingTime(0);
        m_pControllableComponent->SetLookingUpTime(0);

        return;
    }

    if (m_IsClimbing)
    {
        m_HeightInAir = 0;
    }

    if (m_pControllableComponent && m_pControllableComponent->CanMove() 
        && (m_pControllableComponent->IsDucking() && fabs(m_ClimbingSpeed.y) < DBL_EPSILON)
        && IsOnGround())
    {
        m_pControllableComponent->OnStand();
        // TODO: HACK: one of the biggest hacks so far
        m_pPhysics->VScaleActor(m_pOwner->GetGUID(), 2.0);
    }

    if (m_pControllableComponent && 
        (!m_pControllableComponent->CanMove() || 
        (m_pControllableComponent->IsDucking() && m_ClimbingSpeed.y > DBL_EPSILON)))
    {
        if (fabs(m_CurrentSpeed.x) > DBL_EPSILON)
        {
            Direction direction = m_CurrentSpeed.x < 0 ? Direction_Left : Direction_Right;
            //m_pControllableComponent->VOnDirectionChange(m_Direction);

            SetDirection(direction);
        }

        //LOG("RETURN 1");
        Point currSpeed = GetVelocity();
        SetVelocity(Point(0, currSpeed.y));
        if (m_pMovingPlatformContact)
        {
            m_pMovingPlatformContact->SetFriction(100.0f);
        }

        if (m_ClimbingSpeed.y > DBL_EPSILON)
        {
            m_pControllableComponent->AddDuckingTime(msDiff);
            m_pControllableComponent->SetLookingUpTime(0);
        }
        else if (m_ClimbingSpeed.y < (-1.0 * DBL_EPSILON))
        {
            m_pControllableComponent->AddLookingUpTime(msDiff);
            m_pControllableComponent->SetDuckingTime(0);
        }
        else
        {
            m_pControllableComponent->SetLookingUpTime(0);
            m_pControllableComponent->SetDuckingTime(0);
        }

        m_CurrentSpeed = Point(0, 0);
        m_ClimbingSpeed = Point(0, 0);

        return;
    }

    // I will give 100$ to someone who will refactor this method so that it is extendable
    // and does not contain uncomprehandable state machine

    //LOG("Climbing: " + ToStr(m_IsClimbing));
    if (m_ClimbingSpeed.y > -DBL_EPSILON) m_UpHeldSinceLadderTop = false;   // Up let go
    // Fell off the top after all: Up, still held, may catch the ladder again
    if (m_IsFalling && m_FallHeight > 16.0f) m_UpHeldSinceLadderTop = false;
    if (m_IsClimbing)
    {
        // TODO: Climbing up when on top of the ladder should be disabled
        /*if (m_ClimbingSpeed.y < (-1.0 * DBL_EPSILON) && m_pTopLadderContact && m_OverlappingLaddersList.size() > 0)
        {
            LOG(".");
            m_ClimbingSpeed.Set(0, 0);
            m_CurrentSpeed.Set(0, 0);
            m_IgnoreJump = false;
            m_IsClimbing = false;
            m_IsJumping = false;
            m_IsFalling = false;
            m_HeightInAir = 0;
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale);
            //m_pControllableComponent->VOnStopMoving();
            m_pPhysics->VSetLinearSpeedEx(m_pOwner->GetGUID(), Point(0,0));
            return;
        }*/

        if (fabs(m_ClimbingSpeed.y) > DBL_EPSILON)
        {
            m_CurrentSpeed = Point(0, 0);
            m_IgnoreJump = true;
        }
        else
        {
            m_IgnoreJump = false;
        }

        //LOG("IgnoreJump: " + ToStr(m_IgnoreJump));
        //if (m_IgnoreJump && m_CanJump)
        if (!m_IgnoreJump && (fabs(m_CurrentSpeed.y) > DBL_EPSILON) &&
            fabs(m_ClimbingSpeed.y) < DBL_EPSILON)
        {
            //LOG("GOTO");
            //LOG("1");
            m_pControllableComponent->VOnStartJumping();
            m_IgnoreJump = false;
            m_IsClimbing = false;
            m_IsJumping = true;
            m_IsFalling = false;
            m_HeightInAir = 0;
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale);
            goto set_velocity;
        }
        else if (!m_IgnoreJump && (fabs(m_CurrentSpeed.y) > DBL_EPSILON))
        {
            //LOG(".");
            //LOG("2");
            m_IsClimbing = false;
            m_IsJumping = true;
            m_IsFalling = false;
            m_HeightInAir = 0;
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale);
        }
        const bool hasLadder = !m_OverlappingLaddersList.empty();
        if (hasLadder) m_LastLadderTopY = LadderTopY();
        // If Up was released this frame, the body may still be rising from
        // the previous physics step. Finish that climb too, but never a descent.
        const bool ascending = m_ClimbingSpeed.y < -DBL_EPSILON ||
            (fabs(m_ClimbingSpeed.y) < DBL_EPSILON && GetVelocity().y < 0);
        if (ascending && m_pPhysics->VTryStandOnLadderTop(m_pOwner->GetGUID(), m_LastLadderTopY))
        {
            // The real cap is present and the physical feet are above it.
            m_IsClimbing = false;
            m_IsJumping = false;
            m_IsFalling = false;
            m_OrigJump = false;
            m_OrigJumpLedge = false;
            m_IgnoreJump = true;
            m_UpHeldSinceLadderTop = m_ClimbingSpeed.y < -DBL_EPSILON;
            m_HeightInAir = 0;
            m_FallHeight = 0;
            m_CurrentSpeed = Point(0, 0);
            m_ClimbingSpeed = Point(0, 0);
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale);
            if (m_pControllableComponent) m_pControllableComponent->VOnClimbFinished();
            return;
        }
        if (!hasLadder)
        {
            // An open end or a lost ladder contact is not proof of a floor:
            // never snap to a sensor edge without a real cap underneath.
            m_IsClimbing = false;
            m_FallHeight = 0;
            if (ascending)
            {
                SetVelocity(Point(0, 0));
                m_IgnoreJump = true;
                m_UpHeldSinceLadderTop = m_ClimbingSpeed.y < -DBL_EPSILON;
            }
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), m_GravityScale);
            if (m_pControllableComponent) m_pControllableComponent->VOnClimbFinished();
        }
        else
        {
            //LOG("ClimbingSpeed: " + ToStr(m_ClimbingSpeed.y));
            double climbVy = m_ClimbingSpeed.y;
            if (g_pApp->GetGlobalOptions()->originalMovement && m_pOwner->GetName() == "Claw")
            {
                // CLAW.EXE climbs at 200 px/s (250 with catnip); the input
                // sends 5 per full press.
                bool catnip = false;
                if (auto pPowerup = MakeStrongPtr(m_pOwner->GetComponent<PowerupComponent>()))
                {
                    catnip = pPowerup->HasPowerup(PowerupType_Catnip);
                }
                // MK's side-by-side recording: the original climbs ~241 px/s,
                // about 1.2x what its code says - matched (catnip scaled alike)
                climbVy = m_ClimbingSpeed.y / 5.0 * (catnip ? 301.0 : 241.0) / 75.0;
            }
            m_pPhysics->VSetLinearSpeedEx(m_pOwner->GetGUID(), Point(0, climbVy));
            if (m_pControllableComponent && fabs(m_ClimbingSpeed.y) < DBL_EPSILON)
            {
                m_pControllableComponent->VOnStopClimbing();
            }
            else
            {
                // If on top of the ladder climb through the artificial ground patch
                if (m_pTopLadderContact != NULL)
                {
                    m_pTopLadderContact->SetEnabled(false);
                }

                bool bIsOnTopLadder = CheckOverlap(FixtureType_TopLadderGround);
                bool bIsClimbingUp = m_ClimbingSpeed.y < (-1.0 * DBL_EPSILON);
                m_pControllableComponent->VOnClimb(bIsClimbingUp, bIsOnTopLadder);
            }
            m_ClimbingSpeed = Point(0, 0);

            m_pControllableComponent->SetDuckingTime(0);
            m_pControllableComponent->SetLookingUpTime(0);

            return;
        }
    }
    
    if (m_pControllableComponent)
    {
        if (!m_IsClimbing && !IsInAir() && m_ClimbingSpeed.y > DBL_EPSILON &&
            (GetVelocity().y < 0.1 || IsOnGround()))
        {
            m_pControllableComponent->OnDuck();
            // TODO: HACK: one of the biggest hacks so far
            m_pPhysics->VScaleActor(m_pOwner->GetGUID(), 0.5);

            if (fabs(m_CurrentSpeed.x) > DBL_EPSILON)
            {
                Direction direction = m_CurrentSpeed.x < 0 ? Direction_Left : Direction_Right;
                //m_pControllableComponent->VOnDirectionChange(m_Direction);

                SetDirection(direction);
            }

            SetVelocity(Point(0, 0));
            m_CurrentSpeed = Point(0, 0);
            m_ClimbingSpeed = Point(0, 0);
            return;
        }
        else if (m_pControllableComponent->IsDucking())
        {
            m_pControllableComponent->OnStand();
        }

        if (!m_pControllableComponent->IsDucking())
        {
            // TODO: HACK: one of the biggest hacks so far
            m_pPhysics->VScaleActor(m_pOwner->GetGUID(), 2.0);
        }
    }

    if (!m_IsClimbing && !IsInAir() && m_ClimbingSpeed.y > 0)
    {
        
    }

    /*if (m_OverlappingLaddersList.size() > 1)
        LOG(ToStr(m_OverlappingLaddersList.size()));*/
    // This should be available only to controlled actors
    if (m_CanJump)
    {
        //LOG("Pre CurrentSpeed: " + m_CurrentSpeed.ToString());

        //LOG(ToStr(GetVelocity().y));
        // This is to ensure one jump per one space press
        if (m_IsClimbing)
        {
        
        }
        // "20" lets us skip uneven ground and therefore skip spamming transition between falling/jumping
        else if (m_HeightInAir > 20 && fabs(GetVelocity().y) < FLT_EPSILON && !m_pControllableComponent->VIsAttachedToRope())
        {
            m_IgnoreJump = true;
            m_CurrentSpeed.y = 0;
        }
        else if (fabs(m_CurrentSpeed.y) < DBL_EPSILON && (GetVelocity().y < FLT_EPSILON) && IsInAir())
        {
            m_IgnoreJump = true;
            m_CurrentSpeed.y = 0;
        }
        else if (m_IgnoreJump && 
                (fabs(m_CurrentSpeed.y) < DBL_EPSILON) && 
                (m_NumFootContacts > 0 || m_pControllableComponent->VIsAttachedToRope()))
        {
            m_IgnoreJump = false;
        }
        else if (m_IgnoreJump)
        {
            m_CurrentSpeed.y = 0;
        }
        else if (m_IsFalling && m_NumFootContacts == 0)
        {
            m_IgnoreJump = true;
            m_CurrentSpeed.y = 0;
        }
        if (!g_pApp->GetGameCheats()->clawInfiniteJump && (m_HeightInAir > m_MaxJumpHeight))
        {
            m_IgnoreJump = true;
            m_CurrentSpeed.y = 0;
        }

        //LOG("Post CurrentSpeed: " + m_CurrentSpeed.ToString());

set_velocity:

        //=====================================================================
        // Set velocity here
        //=====================================================================
        Point velocity = GetVelocity();

        double ySpeed = m_CurrentSpeed.y;
        const bool original = g_pApp->GetGlobalOptions()->originalMovement && m_pOwner->GetName() == "Claw";
        bool hasCatnip = false;
        if (auto pPowerupComp = MakeStrongPtr(m_pOwner->GetComponent<PowerupComponent>()))
        {
            hasCatnip = pPowerupComp->HasPowerup(PowerupType_Catnip);
        }

        // Run build-up (CLAW.EXE): 1.5 s of running one way on the ground.
        if (original)
        {
            const int dir = m_CurrentSpeed.x < -DBL_EPSILON ? -1 : (m_CurrentSpeed.x > DBL_EPSILON ? 1 : 0);
            const bool grounded = IsOnGround() && !IsInAir();
            if (dir != 0 && dir != m_RunDir) { m_RunMs = 0; m_RunDir = dir; }
            else if (dir != 0 && grounded) m_RunMs += msDiff;
            else if (dir == 0 && grounded) { m_RunMs = 0; m_RunDir = 0; }
        }

        // CLAW.EXE: carrying a keg Claw walks slowly (60 px/s), stands still
        // while winding up a throw and cannot jump.
        bool carrying = false, windingUp = false;
        if (original)
        {
            if (auto pClaw = dynamic_cast<ClawControllableComponent*>(m_pControllableComponent))
            {
                carrying = pClaw->IsCarrying();
                windingUp = carrying && pClaw->IsWindingUpThrow();
            }
            if (carrying && !m_OrigJump && ySpeed < 0)
            {
                ySpeed = 0;
                m_CurrentSpeed.y = 0;
            }
        }

        // Release before the original jump curve checks the rope state.
        // Otherwise it cancels the new jump and clears the detach input.
        if (original && !m_IgnoreJump && ySpeed < -DBL_EPSILON &&
            m_pControllableComponent->VIsAttachedToRope())
        {
            m_pControllableComponent->VDetachFromRope();
        }

        if (original && !m_bIsForcedUp)
        {
            // The jump of CLAW.EXE: a 45 px hop that grows while the button is
            // held, for up to 250 ms (0.58 px per ms, 0.68 after a run
            // build-up, 0.78 with catnip), rising on the curve of a 2250 px/s²
            // fall (speed = sqrt(2 g * height left)), so it slows to the top.
            // (on a rope the jump button first lets go of it - below, VDetachFromRope;
            // the jump starts on the next step, in the air: started here it ended
            // at once for "attached to a rope" and he never let go)
            if (ySpeed < 0 && !m_OrigJump && m_HeightInAir < 2 &&
                !m_pControllableComponent->VIsAttachedToRope())
            {
                m_OrigJump = true;
                m_OrigJumpHoldMs = 0;
                m_OrigJumpRate = hasCatnip ? 0.78f : (m_RunMs >= 1500 ? 0.68f : 0.58f);
                m_OrigJumpTarget = 45.0f;
                m_OrigJumpLastHeight = m_HeightInAir;
                m_OrigJumpFrames = 0;
                m_OrigJumpLedge = false;
                // where he took off from: the height of the jump is counted
                // from here (see below)
                m_OrigJumpStartY = m_pOwner->GetPositionComponent()->GetY() + m_HeightInAir;
                // (+10: a ledge at the very top, see OrigJumpLedgeLift)
                m_MaxJumpHeight = (int)(250 * m_OrigJumpRate) + 10;
                if (g_pApp->GetGameCheats()->clawInfiniteJump) m_MaxJumpHeight = 100000;
            }
            if (m_OrigJump)
            {
                // cheat "unlimited jump": he keeps rising while it is held
                const bool unlimited = g_pApp->GetGameCheats()->clawInfiniteJump;
                // (CLAW.EXE 0x41ca10, its code run in an emulator at 30-144 Hz: held for
                // the whole 250 ms the jump always tops out at 145 px, 170 after the
                // run build-up, 195 with catnip)
                if (ySpeed < 0 && (unlimited || m_OrigJumpHoldMs < 250))
                {
                    m_OrigJumpHoldMs = std::min(250, m_OrigJumpHoldMs + (int)msDiff);
                    m_OrigJumpTarget = std::max(m_OrigJumpTarget, m_OrigJumpHoldMs * m_OrigJumpRate);
                    if (unlimited) m_OrigJumpTarget = std::max(m_OrigJumpTarget, (float)(m_OrigJumpStartY - m_pOwner->GetPositionComponent()->GetY()) + 60.0f);
                }
                // Height above the take-off, not m_HeightInAir: rising along a
                // wall the foot sensor brushes the wall's tiles, a "landing"
                // resets m_HeightInAir to 0 and the jump went on as if it had
                // just started - a second 145 px rise from 127 px up, onto a
                // step 192 px high the original cannot reach (MK 07.12).
                const float risen = (float)(m_OrigJumpStartY - m_pOwner->GetPositionComponent()->GetY());
                const float left = m_OrigJumpTarget - risen;
                // a ceiling stops the rise: the height did not grow last step
                const bool blocked = m_OrigJumpFrames > 2 &&
                                     risen - m_OrigJumpLastHeight < 0.05f;
                m_OrigJumpLastHeight = risen;
                m_OrigJumpFrames++;
                // At the top of the rise with his feet level with a floor he is passing
                // (a leaf of Katherine's room, 145 px up - the height of a full jump) he
                // goes on just over it, so that Box2D lets him land on it.
                if (left <= 0.5f && !blocked && !m_IsFalling && !m_IsClimbing && !m_OrigJumpLedge &&
                    !m_pControllableComponent->VIsAttachedToRope())
                {
                    m_OrigJumpLedge = true;
                    const float lift = OrigJumpLedgeLift();
                    if (lift > 0.0f) m_OrigJumpTarget += lift + 1.0f;   // (a little over: Box2D lands only from above)
                }
                const float left2 = m_OrigJumpTarget - risen;
                        if (left2 <= 0.5f || blocked || m_IsFalling || m_IsClimbing ||
                    m_pControllableComponent->VIsAttachedToRope())
                {
                    m_OrigJump = false;
                    m_IgnoreJump = true;
                    m_CurrentSpeed.y = 0;
                    if (velocity.y < 0) SetVelocity(Point(velocity.x, 0));
                }
                else
                {
                    // CLAW.EXE (measured frame by frame): he rises at an even ~430 px/s
                    // (7 px a frame) and stops within the last few px - not the slow
                    // top of a fall's curve
                    const double vPx = std::min(430.0, sqrt(2.0 * 2250.0 * left2));
                    SetVelocity(Point(velocity.x, -vPx / 75.0));
                }
            }
        }
        else if (ySpeed < 0)
        {
            SetVelocity(Point(velocity.x, -8.8));

        }
        else if (velocity.y < -2 && ySpeed >= 0)
        {
            SetVelocity(Point(velocity.x, -2));
        }
        velocity = GetVelocity();

        if (fabs(m_CurrentSpeed.x) > DBL_EPSILON)
        {
            double runSpeed = g_pApp->GetGlobalOptions()->runSpeed;
            if (original)
            {
                // CLAW.EXE: 225 px/s, 285 after the build-up, 300 with catnip;
                // in the air always 225.
                double px = 225.0;
                if (IsOnGround() && !IsInAir())
                {
                    px = hasCatnip ? 300.0 : (m_RunMs >= 1500 ? 285.0 : 225.0);
                }
                if (carrying)
                {
                    // 30 px/s in the code we read; MK's recording 07.12
                    // (CLAW.EXE side by side) measures ~60 px/s walking
                    // with a keg - the ground speeds measure faster than
                    // the code too (above)
                    px = windingUp ? 0.0 : 60.0;
                    m_RunMs = 0;
                    // winding up he stands, but still turns to the arrow
                    // pressed (CLAW.EXE; he could not turn: the way he faces
                    // comes from his speed)
                    if (windingUp)
                    {
                        SetDirection(m_CurrentSpeed.x < 0 ? Direction_Left : Direction_Right);
                    }
                }
                // ...and the legs move faster (frame times x0.9 / x0.8)
                if (auto pAnim = MakeStrongPtr(m_pOwner->GetComponent<AnimationComponent>()))
                {
                    pAnim->SetFrameTimeScale(px == 300.0 ? 0.8f : (px == 285.0 ? 0.9f : 1.0f));
                }
                // The original moves faster than its code says: CLAW.EXE under
                // Wine (11.12, frame by frame) walks 266-275 px/s - and as fast in
                // the air (a jump, walking off a step), not the code's 225
                // (MK's recordings: 261 / 321 after the build-up, scaled alike)
                if (!carrying)
                {
                    if (px == 225.0) px = 270.0;
                    else if (px == 285.0) px = 332.0;
                    else if (px == 300.0) px = 350.0;
                }
                runSpeed = px / 75.0;
            }
            else if (hasCatnip)
            {
                runSpeed = g_pApp->GetGlobalOptions()->powerupRunSpeed;
            }
            SetVelocity(Point(m_CurrentSpeed.x < 0 ? -1.0 * runSpeed : runSpeed, velocity.y));
        }
        else
        {
            SetVelocity(Point(0, velocity.y));
            if (original)
            {
                if (auto pAnim = MakeStrongPtr(m_pOwner->GetComponent<AnimationComponent>()))
                {
                    pAnim->SetFrameTimeScale(1.0f);
                }
            }
        }

        if (m_pMovingPlatformContact && fabs(m_CurrentSpeed.x) < DBL_EPSILON)
        {
            // Not moving while getting carried, set high friction
            m_pMovingPlatformContact->SetFriction(100.0f);
        }
        else if (m_pMovingPlatformContact && (fabs(m_CurrentSpeed.x) > DBL_EPSILON))
        {
            // Moving while on platform
            m_pMovingPlatformContact->SetFriction(0.0f);
            Point externalSourceSpeedX(m_ExternalSourceSpeed.x, 0);
            m_pPhysics->VAddLinearSpeed(m_pOwner->GetGUID(), externalSourceSpeedX);

            // If moving on platform, be slower
            velocity = GetVelocity();
            velocity.Set((velocity.x * 2) / 3, velocity.y);
            SetVelocity(velocity);
        }
        else if (fabs(m_ExternalConveyorBeltSpeed.x) > DBL_EPSILON)
        {
            m_pPhysics->VAddLinearSpeed(m_pOwner->GetGUID(), m_ExternalConveyorBeltSpeed);
            m_ExternalConveyorBeltSpeed.Set(0.0, 0.0);
        }

        bool applyForce = true;
        // TODO: Add config to choose between fixed physics timestep and variable
        /*if (true)
        {
            if (m_CurrentSpeed.y > -2)
            {
                ApplyForce(m_pPhysics->GetGravity());
            }
            //ApplyForce(m_pPhysics->GetGravity());
        }
        else
        {
            static uint32 timeSinceLastUpdate = 0;
            const uint32 updateInterval = 1000 / 120;

            timeSinceLastUpdate += msDiff;
            if (timeSinceLastUpdate >= updateInterval)
            {
                ApplyForce(m_pPhysics->GetGravity());

                timeSinceLastUpdate = 0;
            }
        }*/

        if (m_pControllableComponent->VIsAttachedToRope())
        {
            applyForce = false;
        }

        bool disableGravity = false;
        Point gravity = m_pPhysics->GetGravity();
        velocity = GetVelocity();

        double maxJumpSpeed = -1.0 * fabs(g_pApp->GetGlobalOptions()->maxJumpSpeed);
        double maxFallSpeed = fabs(g_pApp->GetGlobalOptions()->maxFallSpeed);
        if (original)
        {
            maxJumpSpeed = -1.0e9;                         // the curve sets it
            maxFallSpeed = 1000.0 / 75.0;                  // CLAW.EXE: 1000 px/s
        }

        if (velocity.y < maxJumpSpeed)
        {
            SetVelocity(Point(velocity.x, maxJumpSpeed));
            applyForce = false;
        }
        if (velocity.y > maxFallSpeed)
        {
            //LOG("Velocity: " + ToStr(velocity.y));
            SetVelocity(Point(velocity.x, maxFallSpeed));
            applyForce = false;
        }
        if (original && m_OrigJump)
        {
            applyForce = false;                            // speed comes from the curve
        }
        if (applyForce)
        {
            // CLAW.EXE falls at 2250 px/s² (Box2D: 9.8 m/s² x 75 px/m x scale)
            const float scale = original ? (float)(2250.0 / (9.8 * 75.0)) : m_GravityScale;
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), scale);
            //ApplyForce(m_pPhysics->GetGravity());
        }
        else
        {
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), 0.0f);
        }

        if (m_bIsForcedUp)
        {
            velocity = GetVelocity();

            double springSpeed = -1.0 * fabs(g_pApp->GetGlobalOptions()->springBoardSpringSpeed);
            SetVelocity(Point(velocity.x, springSpeed));
        }

        /*if (true && applyForce)
        {
            if (m_CurrentSpeed.y > -2)
            {
                ApplyForce(m_pPhysics->GetGravity());
            }
            //ApplyForce(m_pPhysics->GetGravity());
        }*/
        /*else
        {
            static uint32 timeSinceLastUpdate = 0;
            const uint32 updateInterval = 1000 / 120;

            timeSinceLastUpdate += msDiff;
            if (timeSinceLastUpdate >= updateInterval)
            {
                ApplyForce(m_pPhysics->GetGravity());

                timeSinceLastUpdate = 0;
            }
        }*/

        //=====================================================================

        if (m_IsJumping || m_IsFalling)
        {
            m_IsRunning = false;
            m_IsStopped = false;
        }
        
        bool wasRunning = m_IsRunning;
        bool wasStopped = m_IsStopped;
        Direction prevDirection = m_Direction;
        Direction currDirection = m_Direction;

        velocity = GetVelocity();
        if (fabs(velocity.x) > DBL_EPSILON)
        {
            currDirection = velocity.x < 0 ? Direction_Left : Direction_Right;
            if (!IsInAir() && IsOnGround())
            {
                m_IsRunning = true;
                m_IsStopped = false;
            }
        }
        else
        {
            if (!IsInAir() && IsOnGround())
            {
                m_IsStopped = true;
                m_IsRunning = false;
            }
        }
         
        //LOG("Running: " + ToStr(m_IsRunning) + ", Stopped: " + ToStr(m_IsStopped));
        if (m_pControllableComponent)
        {
            if (prevDirection != currDirection)
            {
                SetDirection(currDirection);
            }
            if (m_IsRunning && IsOnGround()) // TODO: Dont poll here. State changing didnt work.
            {
                m_pControllableComponent->VOnRun();
            }
            else if (m_IsStopped && (((fabs(GetVelocity().y) < DBL_EPSILON) && (fabs(GetVelocity().x) < DBL_EPSILON)) || !m_OverlappingKinematicBodiesList.empty()) && IsOnGround())
            {
                m_pControllableComponent->VOnStopMoving();
            }

            //LOG(ToStr(m_pPhysics->VGetVelocity(m_pOwner->GetGUID()).x) + " - " + ToStr(m_pPhysics->VGetVelocity(m_pOwner->GetGUID()).y));
        }
        
    }

    /*if (m_HasConstantSpeed)
    {
        m_pPhysics->VSetLinearSpeed(m_pOwner->GetGUID(), m_ConstantSpeed);
    }*/

    if (m_ClimbingSpeed.y < (-1.0 * DBL_EPSILON))
    {
        m_pControllableComponent->AddLookingUpTime(msDiff);
    }
    else
    {
        m_pControllableComponent->SetLookingUpTime(0);
        m_pControllableComponent->SetDuckingTime(0);
    }

    if (m_pControllableComponent->VIsAttachedToRope())
    {
        if (!m_IgnoreJump && m_CurrentSpeed.y <= (-1.0 * DBL_EPSILON))
        {
            m_pControllableComponent->VDetachFromRope();
        }

        if (m_CurrentSpeed.y >= (-1.0 * DBL_EPSILON))
        {
            SetVelocity(Point(0, 0));
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), 0.0f);
        }

        //LOG("CurrentSpeed: " + m_CurrentSpeed.ToString());
    }

    //LOG("ROPE_2: " + ToStr(m_pControllableComponent->VIsAttachedToRope()));

    m_CurrentSpeed.Set(0, 0);
    m_ClimbingSpeed = Point(0, 0);
}

// Events
void PhysicsComponent::OnBeginFootContact()
{
    if (m_NumFootContacts == 0)
    {
        if (m_pControllableComponent && (m_HeightInAir > 0 /*|| !m_OverlappingKinematicBodiesList.empty()*/))
        {
            m_pControllableComponent->VOnLandOnGround(m_FallHeight);
        }
    }

    m_NumFootContacts++; 
    // touching the next tile while taking off is not a landing
    if (GetVelocity().y > -0.1) m_OrigJump = false;
    //LOG(ToStr(m_HeightInAir));
    if (!m_bIsForcedUp)
    {
        m_HeightInAir = 0;
    }
}

void PhysicsComponent::OnEndFootContact()
{ 
    m_NumFootContacts--; 
}

void PhysicsComponent::OnStartFalling()
{ 
    if (m_DoNothingTimeout > 0 || (m_pControllableComponent && m_pControllableComponent->VIsAttachedToRope()))
    {
        return;
    }

    if (m_IsClimbing)
    {
        return;
    }

    if (m_pControllableComponent && !m_pControllableComponent->InPhysicsCapableState())
    {
        return;
    }

    //LOG("FALL");
    m_IsFalling = true;
    if (m_pControllableComponent)
    {
        m_pControllableComponent->VOnStartFalling();
    }
}

void PhysicsComponent::OnStartJumping()
{  
    if (m_DoNothingTimeout > 0)
    {
        return;
    }

    if (m_IsClimbing)
    {
        return;
    }

    if (m_pControllableComponent && !m_pControllableComponent->InPhysicsCapableState())
    {
        return;
    }

    //LOG("JUMP");
    m_IsJumping = true;
    if (m_pControllableComponent)
    {
        m_pControllableComponent->VOnStartJumping();
    }
}

// HACK: TODO:
// Forcing falling / jumping events to fire only when it is really happening
// Also ignoring invisible bumps on tiles (2 pixel tolerancy, probably too much)
void PhysicsComponent::SetFalling(bool falling)
{
    if (m_DoNothingTimeout > 0 || (m_pControllableComponent && m_pControllableComponent->VIsAttachedToRope()))
    {
        return;
    }

    if (falling)
    {
        if (m_HeightInAir < 5 && (GetVelocity().y < 5))
        {
            return;
        }
        else
        {
            //LOG(ToStr(m_HeightInAir) + " - " + ToStr(GetVelocity().y));
            m_IsFalling = true;
        }
    }
    else
    {
        m_IsFalling = false;
    }
}

void PhysicsComponent::SetJumping(bool jumping)
{
    if (m_DoNothingTimeout > 0 || (m_pControllableComponent && m_pControllableComponent->VIsAttachedToRope() && !m_IgnoreJump))
    {
        return;
    }

    if (jumping)
    {
        if (m_HeightInAir < 2)
        {
            //LOG(ToStr(m_HeightInAir));
            //LOG("RETURNING");
            return;
        }
        else
        {
            m_IsJumping = true;
        }
    }
    else
    {
        m_IsJumping = false;
    }
}

// Top edge (px) of the ladder Claw overlaps, or a huge value if none.
float PhysicsComponent::LadderTopY()
{
    float top = 1.0e9f;
    for (const b2Fixture* pLadderFixture : m_OverlappingLaddersList)
    {
        b2AABB aabb = ReclawFixtureAABB(pLadderFixture);
        top = std::min(top, (float)MetersToPixels(aabb.lowerBound).y);
    }
    return top;
}

// Check the middle and both sides of the sole at the apex. A full standing
// jump rises 145 px. The first moving lift over the L2 spikes is 154 px up.
float PhysicsComponent::OrigJumpLedgeLift()
{
    const float edgeReach = 1.0f;
    const float reach = m_OrigJumpHoldMs == 250 ? 10.0f : edgeReach;
    SDL_Rect box = m_pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    if (box.w <= 0 || box.h <= 0) return 0.0f;
    const double feet = box.y + box.h;
    float best = 0.0f;
    for (double x : { box.x + box.w / 2.0, box.x + 4.0, box.x + box.w - 4.0 })
    {
        // (the leaves and other one-way actors are CollisionFlag_All bodies)
        RaycastResult r = m_pPhysics->VRayCast(Point(x, feet - reach), Point(x, feet + 1),
                                               CollisionFlag_Ground | CollisionFlag_Solid | CollisionFlag_All);
        if (!r.foundIntersection) continue;
        const float lift = reach - r.closestPixelDistance;
        if (lift > 0.0f && lift <= (r.movingPlatform ? reach : edgeReach))
            best = std::max(best, lift);
    }
    return best;
}

float PhysicsComponent::FootOffset()
{
    return (float)(m_BodySize.y / 2 + 10);
}

// Box2D: Claw standing on nothing but the top of a ladder falls once his feet
// (15 px a side, as kFootInset in the tile physics; CLAW.EXE's body is 32 px
// wide) are past its end. His sole is wider: beside level 1's first ladder the
// wall stopped him with a bevelled corner of it still on the top.
void PhysicsComponent::LeaveLadderTopEdge()
{
    const float kFootHalfWidth = 15.0f;
    // (one contact: the top alone. Next to a floor he must keep it - switched
    // off it stays off until he has left it, and he would fall stepping back)
    if (m_IsClimbing || m_NumFootContacts != 1 || m_pTopLadderContact == NULL || !m_pTopLadderContact->IsEnabled())
    {
        return;
    }
    // (the tile physics' stand-in contact has no fixtures: it sees to this itself)
    const b2Fixture* pTop = m_pTopLadderContact->GetFixtureA();
    if (pTop && pTop->GetUserData() != (void*)FixtureType_TopLadderGround) pTop = m_pTopLadderContact->GetFixtureB();
    if (!pTop || pTop->GetUserData() != (void*)FixtureType_TopLadderGround) return;

    b2AABB aabb;
    pTop->GetShape()->ComputeAABB(&aabb, pTop->GetBody()->GetTransform(), 0);
    const float skin = pTop->GetShape()->m_radius;
    const float left = (float)MetersToPixels(b2Vec2(aabb.lowerBound.x + skin, 0)).x;
    const float right = (float)MetersToPixels(b2Vec2(aabb.upperBound.x - skin, 0)).x;
    const float x = (float)m_pOwner->GetPositionComponent()->GetPosition().x;
    if (x + kFootHalfWidth > left && x - kFootHalfWidth < right) return;

    // As the end of the contact (PhysicsContactListener::EndContact), which
    // then finds nothing more to do.
    m_pTopLadderContact->SetEnabled(false);
    m_pTopLadderContact = NULL;
    RemoveOverlappingGround(pTop);
}

bool PhysicsComponent::LadderTopReached(float tolerance)
{
    if (m_OverlappingLaddersList.empty()) return false;
    const SDL_Rect box = m_pPhysics->VGetAABB(m_pOwner->GetGUID(), true);
    const float footY = box.h > 0 ? (float)(box.y + box.h) :
        (float)m_pOwner->GetPositionComponent()->GetPosition().y + FootOffset();
    return footY - tolerance <= LadderTopY();
}

bool PhysicsComponent::AttachToLadder()
{
    if (!m_CanClimb)
    {
        return false;
    }

    if (!m_pControllableComponent->InPhysicsCapableState())
    {
        return false;
    }

    // Unit can attach to ladder but check if it is standing on ground and that the ground
    // is not the top-side ladder ground patch
    if (m_ClimbingSpeed.y > DBL_EPSILON)
    {
        if (m_pTopLadderContact == NULL && m_NumFootContacts > 0)
        {
            return false;
        }
    }
    // Standing on top of a ladder, Up does nothing (as in the original):
    // re-attaching here sent Claw up past the top, into a jump, a fall back
    // onto the ladder and round again for as long as Up was held.
    if (m_ClimbingSpeed.y < -DBL_EPSILON && (LadderTopReached(12.0f) || m_UpHeldSinceLadderTop))
    {
        return false;
    }

    shared_ptr<PositionComponent> pPositionComponent = m_pOwner->GetPositionComponent();
    assert(pPositionComponent);

    Point actorPosition = pPositionComponent->GetPosition();
    for (const b2Fixture* pLadderFixture : m_OverlappingLaddersList)
    {
        // Assume ladder is rectangular which means I can aswell use its aabb for exact position
        b2AABB aabb = ReclawFixtureAABB(pLadderFixture);

        b2Vec2 b2bottomRight = MetersToPixels(aabb.upperBound);
        Point bottomright = b2Vec2ToPoint(b2bottomRight);

        b2Vec2 b2topLeft = MetersToPixels(aabb.lowerBound);
        Point topleft = b2Vec2ToPoint(b2topLeft);

        b2Vec2 b2center = MetersToPixels(aabb.GetCenter());
        Point center = b2Vec2ToPoint(b2center);

        if (actorPosition.x > topleft.x && actorPosition.x < bottomright.x)
        {
            m_pPhysics->VSetPosition(m_pOwner->GetGUID(), Point(center.x, actorPosition.y));
            //LOG("CAN CLIMB");
            return true;
        }
    }

    return false;
}

void PhysicsComponent::RequestClimb(Point climbMovement)
{
    m_ClimbingSpeed = climbMovement;

    if (!m_IsClimbing)
    {
        if (AttachToLadder())
        {
            bool bIsOnTopLadder = CheckOverlap(FixtureType_TopLadderGround);
            bool bIsClimbingUp = m_ClimbingSpeed.y < (-1.0 * DBL_EPSILON);
            m_pControllableComponent->VOnClimb(bIsClimbingUp, bIsOnTopLadder);

            m_IsClimbing = true;
            m_LastLadderTopY = LadderTopY();
            m_IgnoreJump = true;
            m_pPhysics->VSetGravityScale(m_pOwner->GetGUID(), 0);
        }
    }
}

bool PhysicsComponent::CheckOverlap(FixtureType withWhatFixture)
{
    return m_pPhysics->VIsActorOverlap(m_pOwner->GetGUID(), withWhatFixture);
}

void PhysicsComponent::RemoveOverlappingLadder(const b2Fixture* ladder)
{
    for (auto iter = m_OverlappingLaddersList.begin(); iter != m_OverlappingLaddersList.end(); ++iter)
    {
        if ((*iter) == ladder)
        {
            m_OverlappingLaddersList.erase(iter);
            return;
        }
    }
}

void PhysicsComponent::AddOverlappingGround(const b2Fixture* pGround)
{
    //LOG_ERROR("owner: " + m_pOwner->GetName());
    if (std::find(m_OverlappingGroundsList.begin(), m_OverlappingGroundsList.end(), pGround) == m_OverlappingGroundsList.end())
    {
        m_OverlappingGroundsList.push_back(pGround); 
        OnBeginFootContact();
    }
}

bool PhysicsComponent::IsStandingOnActor() const
{
    for (const b2Fixture* pGround : m_OverlappingGroundsList)
    {
        if (pGround && pGround->GetBody() && pGround->GetBody()->GetUserData() != nullptr)
        {
            return true;
        }
    }
    return false;
}

void PhysicsComponent::RemoveOverlappingGround(const b2Fixture* pGround)
{
    for (auto iter = m_OverlappingGroundsList.begin(); iter != m_OverlappingGroundsList.end(); ++iter)
    {
        if ((*iter) == pGround)
        {
            m_OverlappingGroundsList.erase(iter);
            OnEndFootContact();
            return;
        }
    }
    LOG_WARNING("Could not remove overlapping ground - no such fixture found")
}

void PhysicsComponent::AddOverlappingKinematicBody(const b2Body* pBody)
{
    if (std::find(m_OverlappingKinematicBodiesList.begin(), m_OverlappingKinematicBodiesList.end(), pBody) == m_OverlappingKinematicBodiesList.end())
    {
        m_OverlappingKinematicBodiesList.push_back(pBody);
    }
}

void PhysicsComponent::RemoveOverlappingKinematicBody(const b2Body* pBody)
{
    for (auto iter = m_OverlappingKinematicBodiesList.begin(); iter != m_OverlappingKinematicBodiesList.end(); ++iter)
    {
        if ((*iter) == pBody)
        {
            m_OverlappingKinematicBodiesList.erase(iter);
            return;
        }
    }
    LOG_WARNING("Could not remove overlapping kinematic body - no such body found")
}

void PhysicsComponent::SetForceFall()
{
    m_IsRunning = false;
    m_bIsForcedUp = false;
    m_IsStopped = false;
    m_IsFalling = true;
    m_IsJumping = false;
    m_HeightInAir = 0;
    m_IgnoreJump = true;
    SetVelocity(Point(GetVelocity().x, 0));
    if (m_pControllableComponent)
    {
        m_pControllableComponent->VOnStartFalling();
    }
}

void PhysicsComponent::OnAttachedToRope()
{
    m_IgnoreJump = true;
    m_HeightInAir = 0;
    m_IsJumping = false;
    m_IsFalling = false;
    m_DoNothingTimeout = 250;
}

void PhysicsComponent::OnDetachedFromRope()
{
    m_HeightInAir = 0;
}

void PhysicsComponent::SetIsForcedUp(bool isForcedUp, int forcedUpHeight)
{
    m_bIsForcedUp = isForcedUp;
    if (isForcedUp)
    {
        m_IsJumping = true;
        m_IsFalling = false;
        m_ForcedUpHeight = forcedUpHeight;
        m_MaxJumpHeight = m_ForcedUpHeight;
    }
    else
    {
        m_ForcedUpHeight = 0;
    }
}

void PhysicsComponent::SetMaxJumpHeight(int32 maxJumpHeight)
{
    //m_MaxJumpHeight = maxJumpHeight; 
    // HACK:
    if (m_pControllableComponent)
    {
        m_pControllableComponent->SetMaxJumpHeight(maxJumpHeight);
    }
}

void PhysicsComponent::SetControllableComponent(ControllableComponent* pComp)
{
    m_pControllableComponent = pComp;
    // HACK:
    if (m_pControllableComponent)
    {
        m_pControllableComponent->SetMaxJumpHeight(m_MaxJumpHeight);
    }
}

void PhysicsComponent::SetDirection(Direction newDirection)
{
    if (m_Direction == newDirection)
    {
        return;
    }

    if (m_pControllableComponent && m_pControllableComponent->VOnDirectionChange(newDirection))
    {
        m_Direction = newDirection;
    }
}
