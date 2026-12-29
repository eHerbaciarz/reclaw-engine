#include "FixtureAABB.h"
#include "../PortFeatures.h"
#include "ClawPhysics.h"
#include "../Lua/LuaLevel.h"
#include "../UserInterface/Minimap.h"
#include "../SaveState/StateArchive.h"
#include "../Scene/SceneNodes.h"
#include "../Events/EventMgr.h"
#include "../Events/Events.h"
#include "../GameApp/BaseGameApp.h"
#include "../GameApp/BaseGameLogic.h"

#include "../Graphics2D/Image.h"

#include "../Actor/Components/PositionComponent.h"
#include "../Actor/Components/CollisionComponent.h"
#include "../Actor/Components/PhysicsComponent.h"
#include "../Actor/Components/KinematicComponent.h"
#include "../Actor/Components/PathElevatorComponent.h"
#include "../Actor/Components/RenderComponent.h"
#include "../Actor/Components/TriggerComponents/TriggerComponent.h"
#include "../Actor/Components/AIComponents/ProjectileAIComponent.h"
#include "../Actor/Components/ControllerComponents/HealthComponent.h"

#include "PhysicsDebugDrawer.h"
#include "PhysicsContactListener.h"
#include "../UserInterface/HumanView.h"

// PhysicsContactListener.cpp: the listener's one-way ground branch (tiles4: Claw on a platform)
extern void ReclawDispatchGroundContact(bool begin, b2Fixture* pGround, b2Body* pBody, b2Contact* pTopLadder, b2Contact* pMoving);
extern int g_ReclawPhysicsStep;

#include <cstdlib>
#include <cstring>
#if defined(RECLAW_LOWMEM) && !defined(RECLAW_NO_BOX2D)
namespace
{
    // (static initialisation: before anything else has split the heap)
    struct TreeReserve
    {
        TreeReserve()
        {
            const int32 bytes = 16384 * (int32)sizeof(b2TreeNode);
            b2_treeStaticBuffer = std::malloc(bytes);
            b2_treeStaticBytes = b2_treeStaticBuffer ? bytes : 0;
        }
    } s_TreeReserve;
}
#endif

//=====================================================================================================================
// ClawPhysics implementation
//=====================================================================================================================


shared_ptr<PhysicsComponent> GetPhysicsComponentFromB2Body(const b2Body* pBody)
{
    assert(pBody);

    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor)
    {
        return nullptr;
    }

    shared_ptr<PhysicsComponent> pPhysicsComponent = pActor->GetPhysicsComponent();
    assert(pPhysicsComponent);

    return pPhysicsComponent;
}

shared_ptr<KinematicComponent> GetKinematicComponentFromB2Body(const b2Body* pBody)
{
    assert(pBody);

    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor)
    {
        return nullptr;
    }

    shared_ptr<KinematicComponent> pKinematicComponent =
        MakeStrongPtr(pActor->GetComponent<KinematicComponent>(KinematicComponent::g_Name));

    return pKinematicComponent;
}

shared_ptr<PathElevatorComponent> GetPathElevatorComponentFromB2Body(const b2Body* pBody)
{
    assert(pBody);

    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor)
    {
        return nullptr;
    }

    shared_ptr<PathElevatorComponent> pPathElevatorComponent =
        MakeStrongPtr(pActor->GetComponent<PathElevatorComponent>());

    return pPathElevatorComponent;
}

shared_ptr<TriggerComponent> GetTriggerComponentFromB2Body(const b2Body* pBody)
{
    assert(pBody);

    // Actor might have been destroyed
    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor)
    {
        return nullptr;
    }

    auto pWeakTrigComp = pActor->GetComponent<TriggerComponent>(TriggerComponent::g_Name);
    if (!pWeakTrigComp.expired())
    {
        shared_ptr<TriggerComponent> pTriggerComponent = MakeStrongPtr(pWeakTrigComp);
        return pTriggerComponent;
    }

    return nullptr;
}

shared_ptr<ProjectileAIComponent> GetProjectileAIComponentFromB2Body(const b2Body* pBody)
{
    assert(pBody);

    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor)
    {
        return nullptr;
    }

    // May no longer be valid, calling methods have to check it
    shared_ptr<ProjectileAIComponent> pComponent =
        MakeStrongPtr(pActor->GetComponent<ProjectileAIComponent>(ProjectileAIComponent::g_Name));

    return pComponent;
}

b2AABB GetBodyAABB(b2Body* pBody, bool discardSensors)
{
    b2AABB aabb;
    aabb.lowerBound = b2Vec2(FLT_MAX, FLT_MAX);
    aabb.upperBound = b2Vec2(-FLT_MAX, -FLT_MAX);
    b2Fixture* fixture = pBody->GetFixtureList();
    while (fixture != NULL)
    {
        if (discardSensors && fixture->IsSensor())
        {
            fixture = fixture->GetNext();
            continue;
        }
        aabb.Combine(aabb, ReclawFixtureAABB(fixture));
        fixture = fixture->GetNext();
    }

    return aabb;
}

b2Fixture* GetLowermostFixture(b2Body* pBody, bool discardSensors)
{
    b2Fixture* pLowermostFixture = NULL;
//    b2AABB aabb;
//    aabb.lowerBound = b2Vec2(FLT_MAX, FLT_MAX);
//    aabb.upperBound = b2Vec2(-FLT_MAX, -FLT_MAX);
    b2Fixture* fixture = pBody->GetFixtureList();
    while (fixture != NULL)
    {
        if (fixture->IsSensor())
        {
            fixture = fixture->GetNext();
            continue;
        }

        if (pLowermostFixture == NULL)
        {
            pLowermostFixture = fixture;
        }
        else if (ReclawFixtureAABB(fixture).upperBound.y > ReclawFixtureAABB(pLowermostFixture).upperBound.y)
        {
            pLowermostFixture = fixture;
        }

        fixture = fixture->GetNext();
    }


    assert(pLowermostFixture != NULL);
    return pLowermostFixture;
}

//-----------------------------------------------------------------------------
// ClawPhysics::ClawPhysics
//
//    Constructor. This only sets default values.
//
ClawPhysics::ClawPhysics()
{

}

//-----------------------------------------------------------------------------
// ClawPhysics::~ClawPhysics
//
//    Destructor. Releases all allocated resources
//
ClawPhysics::~ClawPhysics()
{
    LOG("Destroying current ClawPhysics");
#if defined(RECLAW_NO_BOX2D) && !defined(__EMSCRIPTEN__) && !defined(_EE)
    if (getenv("RECLAW_REST"))
        fprintf(stderr, "[rest] kept %llu looked up %llu wrong %d\n", (unsigned long long)m_RestHits, (unsigned long long)m_RestMisses, m_RestWrong);
#endif
}

//-----------------------------------------------------------------------------
// ClawPhysics::VInitialize
//
//    Initializes ClawPhysics subsystem with respect to loaded config options.
//
bool ClawPhysics::VInitialize()
{
    b2Vec2 gravity(0, 9.8f);
    std::string engine = g_pApp ? g_pApp->GetGlobalOptions()->physicsEngine : std::string("box2d");
#if !defined(__EMSCRIPTEN__)
    // the tester (desktop) picks it without touching config.xml
    if (const char* env = getenv("RECLAW_PHYSICS")) engine = env;
#endif
#if defined(RECLAW_NO_BOX2D)
    // built without Box2D: the tile physics with no Box2D solver is all there is
    if (engine != "tiles5") LOG_WARNING("Physics: built without Box2D - <PhysicsEngine>" + engine + " -> tiles5");
    engine = "tiles5";
#endif
#if defined(RECLAW_LOWMEM)
    if ((engine == "tiles" || engine == "tiles2" || engine == "tiles3" || engine == "tiles4" || engine == "tiles5") && b2_treeStaticBuffer)
    {
        // Tiles physics: ~1000 fixtures at most, not 8000 - the 576 KB
        // reserve goes back to the heap, the tree starts at 4096 nodes (144 KB)
        m_pWorld.reset();
        std::free(b2_treeStaticBuffer);
        b2_treeStaticBuffer = NULL;
        b2_treeStaticBytes = 0;
    }
    // The broad-phase tree's node array (16384 nodes, 36 B each): growing to
    // it during loading failed on PS2 in level 2 (a 576 KB block, heap in
    // pieces), and so did taking it here after the map screen. It is taken
    // once at program start (s_TreeReserve below) and reused by every level.
    m_pWorld.reset();   // (the old level's tree goes first)
    b2_treeInitialCapacity = b2_treeStaticBuffer ? 16384 : 4096;
#endif
    m_pWorld.reset(new b2World(gravity));
    m_pDebugDrawer.reset(new PhysicsDebugDrawer());

    // Create debug drawer
    m_pWorld->SetDebugDraw(m_pDebugDrawer.get());

    m_pPhysicsContactListener.reset(new PhysicsContactListener);
    m_pWorld->SetContactListener(m_pPhysicsContactListener.get());

    b2BodyDef bodyDef;
    bodyDef.type = b2_staticBody;
    m_pTiles = m_pWorld->CreateBody(&bodyDef);

    m_UseTiles = (engine == "tiles" || engine == "tiles2" || engine == "tiles3" || engine == "tiles4" || engine == "tiles5");
    m_UseSensors = m_UseTiles;
#if !defined(__EMSCRIPTEN__)
    // (tester: stage 1 alone, RECLAW_TILE_SENSORS=0)
    if (const char* env = getenv("RECLAW_TILE_SENSORS")) m_UseSensors = m_UseTiles && *env != '0';
#endif
    m_UseAttached = m_UseSensors;
#if !defined(__EMSCRIPTEN__)
    if (const char* env = getenv("RECLAW_TILE_ATTACHED")) m_UseAttached = m_UseSensors && *env != '0';
#endif
    m_Attached.clear(); m_AttachedFree.clear(); m_AttachedPairs.clear();
    m_UseLite = m_UseAttached && (engine == "tiles2" || engine == "tiles3" || engine == "tiles4" || engine == "tiles5");
    m_UseLite3 = m_UseLite && (engine == "tiles3" || engine == "tiles4" || engine == "tiles5");
    m_UseLite4 = m_UseLite && (engine == "tiles4" || engine == "tiles5");
    m_UseLite5 = m_UseLite && engine == "tiles5";
#if defined(RECLAW_NO_BOX2D)
    m_RestCheck = 1;
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
    // (tester: 0 without it, 2 both ways and compared)
    if (const char* env = getenv("RECLAW_REST")) m_RestCheck = atoi(env);
#endif
    m_RestHits = m_RestMisses = 0;
    m_RestWrong = 0;
#endif
    m_Ctrl.clear();
    m_Lite.clear();
    m_Converted.clear();
    m_TileWorld.Clear();
    m_TileContacts.clear();
    m_SensorFixes.clear(); m_SensorActors.clear(); m_SensorIndex.clear();
    m_SensorGrid.Clear(); m_SensorPairs.clear(); m_SensorGridDirty = false;
    LOG(std::string("Physics: ") + (m_UseLite5 ? "tiles5 (stage 2f, experimental)" : m_UseLite4 ? "tiles4 (stage 2e, experimental)" : m_UseLite3 ? "tiles3 (stage 2d, experimental)" : m_UseLite ? "tiles2 (stage 2c, experimental)" : m_UseTiles ? "tiles (TileWorld + Box2D for actors)" : "Box2D"));

    return true;
}

//-----------------------------------------------------------------------------
// ClawPhysics::VSyncVisibleScene
//
//    Keeps graphics and physics in sync
//
void ClawPhysics::VSyncVisibleScene()
{
    // check all the existing actor's bodies for changes. 
    //  If there is a change, send the appropriate event for the game system.

    // Iterating vector or list has lower overhead
    /*for (ActorIDToBox2DBodyMap::const_iterator it = m_ActorToBodyMap.begin();
        it != m_ActorToBodyMap.end();
        ++it)*/
    for (const std::pair<uint32, b2Body*>& it : m_ActorIdAndBodyList)
    {
        b2Body* pActorBody = it.second;
        assert(pActorBody);

        if (pActorBody->GetType() == b2_staticBody)
        {
            continue;
        }

        uint32 actorId = it.first;

        //StrongActorPtr pGameActor = MakeStrongPtr(g_pApp->GetGameLogic()->VGetActor(actorId));
        //assert(pGameActor);
        auto pGameActor = static_cast<Actor*>(pActorBody->GetUserData());
        assert(pGameActor && pGameActor->GetGUID() == actorId);
#if defined(RECLAW_PAUSE_FAR_MORE)
        // (waiting far from the screen, its body switched off: it stays where it is)
        if (pGameActor && pGameActor->m_bPausedFar) continue;
#endif

        if (pGameActor && pActorBody)
        {
            /*shared_ptr<PositionComponent> pPositionComponent = MakeStrongPtr(pGameActor->GetComponent<PositionComponent>(PositionComponent::g_Name));*/

            const shared_ptr<PositionComponent>& pPositionComponent = pGameActor->GetPositionComponent();
            assert(pPositionComponent);

            Point bodyPixelPosition = b2Vec2ToPoint(MetersToPixels(pActorBody->GetPosition()));
            Point actorPixelPosition = pPositionComponent->GetPosition();

            // TODO: Now only Claw cares about falling / jumping states, maybe refactor in future
            //if (pGameActor->GetName() == "Claw")

            // This causes slight CPU (1.5%) overhead
            if (pActorBody->GetType() == b2_dynamicBody)
            {
                shared_ptr<PhysicsComponent> pPhysicsComponent = GetPhysicsComponentFromB2Body(pActorBody);
                bool wasFalling = pPhysicsComponent->IsFalling();
                bool wasJumping = pPhysicsComponent->IsJumping();
                // Set jumping / falling properties
                //if ((uint32)bodyPixelPosition.y != (uint32)actorPixelPosition.y)
                if (fabs(bodyPixelPosition.y - actorPixelPosition.y) > (PointCoord)DBL_EPSILON)
                {
                    // He might be on platform
                    if (pPhysicsComponent->IsOnGround())
                    {
                        pPhysicsComponent->SetFallHeight(0);
                        pPhysicsComponent->SetFalling(false);
                        pPhysicsComponent->SetJumping(false);
                        if (pActorBody->GetLinearVelocity().y < -5)
                        {
                            pPhysicsComponent->AddJumpHeight(fabs(bodyPixelPosition.y - actorPixelPosition.y));
                        }
                    }
                    // Falling
                    else if ((bodyPixelPosition.y - actorPixelPosition.y) > (PointCoord)DBL_EPSILON)
                    {
                        // TODO: Some unknown stuff is making claw cancel jump
                        /*if (pGameActor->GetName() == "Claw")
                        {
                        if ((bodyPixelPosition.y - actorPixelPosition.y) > 2 || true)
                        {
                        pPhysicsComponent->SetFalling(true);
                        pPhysicsComponent->SetJumping(false);
                        }
                        }
                        else
                        {
                        pPhysicsComponent->SetFalling(true);
                        pPhysicsComponent->SetJumping(false);
                        }*/

                        pPhysicsComponent->AddFallHeight(fabs(bodyPixelPosition.y - actorPixelPosition.y));
                        pPhysicsComponent->SetFalling(true);
                        pPhysicsComponent->SetJumping(false);
                    }
                    else // Jumping
                    {
                        if (pPhysicsComponent->CanJump())
                        {
                            pPhysicsComponent->SetFallHeight(0);
                            pPhysicsComponent->SetFalling(false);
                            pPhysicsComponent->SetJumping(true);
                            pPhysicsComponent->AddJumpHeight(fabs(bodyPixelPosition.y - actorPixelPosition.y));

                            float jumpPixelsLeft = pPhysicsComponent->GetMaxJumpHeight() - pPhysicsComponent->GetHeightInAir();

                            //if (pGameActor->GetName() == "Claw")
                            //{
                                //LOG("LEFT: " + ToStr(jumpPixelsLeft));
                            //}

                            // Jumped past limit
                            if ((!g_pApp->GetGameCheats()->clawInfiniteJump || pPhysicsComponent->GetIsForcedUp()) && jumpPixelsLeft < 0.0f)
                            {
                                // Set b2Body to its max height
                                bodyPixelPosition = Point(bodyPixelPosition.x, bodyPixelPosition.y + fabs(jumpPixelsLeft));
                                VSetPosition(actorId, bodyPixelPosition);
                                pPhysicsComponent->SetForceFall();
                            }
                        }
                    }
                }
                else if (fabs(bodyPixelPosition.y - actorPixelPosition.y) < DBL_EPSILON)
                {
                    // TODO: Check this. This causes animation glitches on connected ground platforms
                    // Should be fixed when all consecutive tiles are joined, but anyway, keep this in mind
                    if (!pPhysicsComponent->IsOnGround() && (bodyPixelPosition.y - actorPixelPosition.y) > (PointCoord)DBL_EPSILON)
                    {
                        //LOG("!pPhysicsComponent->IsOnGround()");
                        pPhysicsComponent->SetFalling(true);
                    }
                    else
                    {
                        pPhysicsComponent->SetFalling(false);
                    }
                    pPhysicsComponent->SetJumping(false);
                }

                // Notify change of states
                if (!wasFalling && pPhysicsComponent->IsFalling())
                {
                    /*if (pGameActor->GetName() == "Claw")
                    {
                    LOG("----" + ToStr(bodyPixelPosition.y - actorPixelPosition.y));

                    int count;
                    auto keys = SDL_GetKeyboardState(&count);

                    LOG("space: " + ToStr(keys[SDL_SCANCODE_SPACE]));
                    }*/
                    pPhysicsComponent->OnStartFalling();
                }
                if (!wasJumping && pPhysicsComponent->IsJumping())
                {
                    //LOG(ToStr(bodyPixelPosition.y - actorPixelPosition.y));
                    pPhysicsComponent->OnStartJumping();
                }
            }

            // Body moved by some portion
            if ((fabs(bodyPixelPosition.x - actorPixelPosition.x)) > (PointCoord)DBL_EPSILON ||
                (fabs(bodyPixelPosition.y - actorPixelPosition.y)) > (PointCoord)DBL_EPSILON)
            {
                // Box2D has moved the physics object. Update actor's position and notify subsystems which care
                pPositionComponent->SetPosition(bodyPixelPosition);

                shared_ptr<EventData_Move_Actor> pEvent(new EventData_Move_Actor(actorId, bodyPixelPosition));
                IEventMgr::Get()->VTriggerEvent(pEvent);

                // If it is kinematic body (moving platform, elevator), notify it
                if (pActorBody->GetType() == b2_kinematicBody)
                {
                    // TODO: Refactor
                    if (shared_ptr<KinematicComponent> pKinematicComponent = GetKinematicComponentFromB2Body(pActorBody))
                    {
                        pKinematicComponent->OnMoved(bodyPixelPosition);
                    }
                    else if (shared_ptr<PathElevatorComponent> pPathElevatorComponent = GetPathElevatorComponentFromB2Body(pActorBody))
                    {
                        pPathElevatorComponent->OnMoved(bodyPixelPosition);
                    }
                }
            }
        }
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VOnUpdate
//
//    Updates physics.
//
void ClawPhysics::VOnUpdate(const uint32 msDiff)
{
    //PROFILE_CPU("ClawPhysics::VOnUpdate");

    if (!m_StatsLogged)
    {
        // once per level: how much the physics holds (tiles vs Box2D)
        m_StatsLogged = true;
        m_TileWorld.Prepare();
        int fixtures = 0;
        for (b2Body* b = m_pWorld->GetBodyList(); b; b = b->GetNext())
            for (b2Fixture* f = b->GetFixtureList(); f; f = f->GetNext()) ++fixtures;
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
        if (getenv("RECLAW_PHYS_BREAKDOWN"))
        {
            // which actors hold the bodies: name, body type, fixture types
            std::map<std::string, int> counts;
            for (b2Body* b = m_pWorld->GetBodyList(); b; b = b->GetNext())
            {
                Actor* a = static_cast<Actor*>(b->GetUserData());
                std::string key = std::string(b->GetType() == b2_staticBody ? "S " : b->GetType() == b2_dynamicBody ? "D " : "K ") +
                                  (a ? a->GetName() : std::string("(none)")) + " :";
                for (b2Fixture* f = b->GetFixtureList(); f; f = f->GetNext())
                {
                    char buf[48];
                    snprintf(buf, sizeof(buf), " %d%s[%x/%x]", (int)reinterpret_cast<intptr_t>(f->GetUserData()), f->IsSensor() ? "s" : "",
                             (unsigned)f->GetFilterData().categoryBits, (unsigned)f->GetFilterData().maskBits);
                    key += buf;
                }
                counts[key]++;
            }
            for (auto& c : counts) fprintf(stderr, "[bodies] %5d %s\n", c.second, c.first.c_str());
        }
#endif
        // memory: Box2D's allocations (+ its tree reserve and the world with its
        // 100 KB stack), the tiles' and sensors' arrays
#if defined(RECLAW_NO_BOX2D)
        // (no Box2D: its stand-in's bodies, fixtures, shapes and area index)
        const int box2dKB = (int)((m_pWorld->GetBodyCount() * sizeof(b2Body) +
                                   fixtures * (sizeof(b2Fixture) + sizeof(b2PolygonShape) + 2 * 12) + sizeof(b2World)) / 1024);
#else
        const int box2dKB = (b2_allocBytes + b2_treeStaticBytes + (int)sizeof(b2World)) / 1024;
#endif
        const size_t ownBytes = m_TileWorld.MemoryBytes() + m_SensorGrid.MemoryBytes() +
                                m_SensorFixes.capacity() * sizeof(SensorFix) + m_SensorActors.capacity() * sizeof(SensorActor) +
                                m_Attached.capacity() * sizeof(AttachedSensor) + m_SensorIndex.size() * 40;
        LOG_WARNING(std::string("Physics memory: ") +
#if defined(RECLAW_NO_BOX2D)
                    "no Box2D, bodies and fixtures " +
#else
                    "Box2D " +
#endif
                    ToStr(box2dKB) + " KB" +
                    (m_UseTiles ? ", tiles and sensors " + ToStr((int)(ownBytes / 1024)) + " KB" : std::string()));
        LOG_WARNING("Physics " + std::string(m_UseTiles ? "tiles" : "Box2D") + ": Box2D bodies " + ToStr(m_pWorld->GetBodyCount()) +
                    ", fixtures " + ToStr(fixtures) + ", broad-phase proxies " + ToStr(m_pWorld->GetProxyCount()) +
                    (m_UseTiles ? ", tile rectangles " + ToStr((int)m_TileWorld.Count()) + " (" +
                                  ToStr((int)(m_TileWorld.MemoryBytes() / 1024)) + " KB with the grid), sensor actors " +
                                  ToStr((int)m_SensorActors.size()) + " / boxes " + ToStr((int)m_SensorFixes.size()) +
                                  ", attached sensors " + ToStr((int)(m_Attached.size() - m_AttachedFree.size())) : std::string()));
    }

    extern int g_ReclawPhysicsStep;
    ++g_ReclawPhysicsStep;
    // (the perf line: where a step's time goes)
    extern Uint64 g_PerfPhysPhase[6];
    Uint64 phaseT = SDL_GetPerformanceCounter();
    auto phase = [&](int i) { const Uint64 now = SDL_GetPerformanceCounter(); g_PerfPhysPhase[i] += now - phaseT; phaseT = now; };
    if (m_UseSensors)
    {
        // (Box2D finds new contacts at the start of a step, from where the
        // bodies ended the last one)
        UpdateSensors();
    }
    phase(0);
    if (m_UseLite3)
    {
        // what the bodies without fixtures are (a sensor or body whose mask
        // meets none of it need not look through them)
        RefreshLiteLists();
    }
    if (m_UseAttached)
    {
        UpdateAttachedSensors();
    }
    phase(1);

    if (m_UseTiles)
    {
        // where every moving body was before the step
        m_TileBodies.clear();
        for (const std::pair<uint32, b2Body*>& it : m_ActorIdAndBodyList)
        {
            if (it.second->GetType() == b2_dynamicBody)
            {
                m_TileBodies.push_back(TileBodyStart{ it.first, it.second, it.second->GetPosition(), 0 });
                if (!m_Lite.empty())
                {
                    auto lite = m_Lite.find(it.second);
                    if (lite != m_Lite.end() && lite->second.platformId)
                    {
                        b2Body* pPlatform = FindBox2DBody(lite->second.platformId);
                        if (pPlatform) lite->second.platformStart = pPlatform->GetPosition();
                        else lite->second.platformId = 0;
                    }
                }
            }
        }
    }

    phase(2);
    if (m_UseLite5)
    {
        // tiles5: no moving body has fixtures - Box2D's solver has nothing to
        // do; every body is moved alone (gravity, forces, its speed)
        m_pWorld->IntegrateOnly(msDiff / 1000.0f);
    }
    else
    {
#if defined(RECLAW_LIGHT_PHYSICS)
    // Handhelds, PS3: Box2D's recommended solver iterations (8 / 3) instead of 10 / 8;
    // the bodies here are simple (boxes on tiles), the difference is not visible.
    m_pWorld->Step(msDiff / 1000.0f, 8, 3);
#else
    m_pWorld->Step(msDiff / 1000.0f, 10, 8);
#endif
    }

    phase(3);
    m_StepSec = msDiff / 1000.0f;
#if defined(RECLAW_NO_BOX2D)
    m_RestSlot = (int)(msDiff & 1);
#endif
    if (m_UseTiles)
    {
        ResolveTiles();
    }
    phase(4);

#ifdef OPENCLAW_STARTUP_TRACE
    {
        // (for the perf line: what makes a step slow somewhere in a level)
        extern int g_PerfBodiesMoving, g_PerfBodiesAwake, g_PerfContacts, g_PerfPhysicsSteps;
        int moving = 0, awake = 0;
        for (b2Body* b = m_pWorld->GetBodyList(); b; b = b->GetNext())
        {
            if (b->GetType() == b2_staticBody || !b->IsActive()) continue;
            ++moving;
            if (b->IsAwake()) ++awake;
        }
        g_PerfBodiesMoving += moving;
        g_PerfBodiesAwake += awake;
        g_PerfContacts += m_pWorld->GetContactCount();
        ++g_PerfPhysicsSteps;
    }
#endif

    ProcessPendingChanges();
    phase(5);
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
    static const bool s_PhysTime = getenv("RECLAW_PHYS_TIME") != NULL;
    static int s_PhysTimeSteps = 0;
    if (s_PhysTime && ++s_PhysTimeSteps == 600)
    {
        const double f = 1000.0 / (double)SDL_GetPerformanceFrequency() / s_PhysTimeSteps;
        fprintf(stderr, "[phystime] ms/step: sensors %.3f attached %.3f bodies %.3f move %.3f resolve %.3f pending %.3f\n",
                g_PerfPhysPhase[0] * f, g_PerfPhysPhase[1] * f, g_PerfPhysPhase[2] * f, g_PerfPhysPhase[3] * f,
                g_PerfPhysPhase[4] * f, g_PerfPhysPhase[5] * f);
        for (Uint64& t : g_PerfPhysPhase) t = 0;
        s_PhysTimeSteps = 0;
    }
#endif
}

Uint64 g_PerfPhysPhase[6] = { 0, 0, 0, 0, 0, 0 };

void ClawPhysics::VFlushPendingChanges()
{
    if (!m_pWorld->IsLocked())
    {
        ProcessPendingChanges();
    }
}

// Save states: everything Box2D keeps per body that gameplay changes at run
// time. Contacts are not stored; Box2D rebuilds them on the next step and the
// begin/end contact callbacks bring trigger lists etc. up to date.
void ClawPhysics::VSerializeBodyState(uint32_t actorId, StateArchive& ar)
{
    if (SensorActor* pSensor = FindSensorActor(actorId))
    {
        // sensor actor: where it is and whether it is on
        uint8_t present = 2;
        ar(present);
        float px = pSensor->x, py = pSensor->y;
        uint8_t active = pSensor->active;
        ar(px); ar(py); ar(active);
        if (ar.IsLoading() && !ar.Failed())
        {
            VSetPosition(actorId, Point(px, py));
            pSensor->active = active != 0;
        }
        return;
    }
    b2Body* pBody = FindBox2DBody(actorId);
    uint8_t present = pBody ? 1 : 0;
    ar(present);
    if (!present) return;

    b2Body* pTarget = pBody;   // on load, may differ only if the actor has no body now
    float px = pBody ? pBody->GetPosition().x : 0, py = pBody ? pBody->GetPosition().y : 0;
    float angle = pBody ? pBody->GetAngle() : 0;
    float vx = pBody ? pBody->GetLinearVelocity().x : 0, vy = pBody ? pBody->GetLinearVelocity().y : 0;
    float av = pBody ? pBody->GetAngularVelocity() : 0;
    float gravity = pBody ? pBody->GetGravityScale() : 1;
    uint8_t awake = pBody ? pBody->IsAwake() : 1;
    // (a body only switched off for being far from the view counts as on)
    uint8_t active = pBody ? (pBody->IsActive() || m_FarPaused.count(actorId) != 0) : 1;
    uint8_t fixedRotation = pBody ? pBody->IsFixedRotation() : 0;
    ar(px); ar(py); ar(angle); ar(vx); ar(vy); ar(av); ar(gravity);
    ar(awake); ar(active); ar(fixedRotation);

    // Collision filters (e.g. ghost powerup, dead enemies change them).
    std::vector<b2Fixture*> fixtures;
    if (pBody)
        for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext()) fixtures.push_back(f);
    uint32_t count = (uint32_t)fixtures.size();
    ar(count);
    bool sameShape = !ar.IsLoading() || count == fixtures.size();
    for (uint32_t i = 0; i < count; ++i)
    {
        b2Filter filter;
        uint8_t sensor = 0;
        if (i < fixtures.size())
        {
            filter = fixtures[i]->GetFilterData();
            sensor = fixtures[i]->IsSensor();
        }
        ar(filter.categoryBits); ar(filter.maskBits); ar(filter.groupIndex); ar(sensor);
        if (ar.IsLoading() && sameShape && i < fixtures.size())
        {
            fixtures[i]->SetFilterData(filter);
            fixtures[i]->SetSensor(sensor != 0);
        }
    }

    // sensors kept outside Box2D (tiles physics): their filters too
    {
        std::vector<AttachedSensor*> attached;
        for (AttachedSensor& a : m_Attached)
            if (!a.removed && a.pBody == pBody) attached.push_back(&a);
        uint32_t n = (uint32_t)attached.size();
        ar(n);
        for (uint32_t i = 0; i < n; ++i)
        {
            uint32_t cat = i < attached.size() ? attached[i]->category : 0, mask = i < attached.size() ? attached[i]->mask : 0;
            ar(cat); ar(mask);
            if (ar.IsLoading() && i < attached.size()) { attached[i]->category = cat; attached[i]->mask = mask; }
        }
    }

    if (ar.IsLoading() && pTarget && !ar.Failed())
    {
        pTarget->SetActive(active != 0);
        pTarget->SetTransform(b2Vec2(px, py), angle);
        pTarget->SetLinearVelocity(b2Vec2(vx, vy));
        pTarget->SetAngularVelocity(av);
        pTarget->SetGravityScale(gravity);
        pTarget->SetFixedRotation(fixedRotation != 0);
        pTarget->SetAwake(awake != 0);
    }
}

void ClawPhysics::ProcessPendingChanges()
{
    if (!m_PendingCalls.empty() && !m_pWorld->IsLocked())
    {
        std::vector<std::function<void()>> calls;
        calls.swap(m_PendingCalls);
        for (auto& call : calls) call();
    }
    if (!m_PendingActivations.empty() && !m_pWorld->IsLocked())
    {
        std::vector<std::pair<uint32_t, bool>> pending;
        pending.swap(m_PendingActivations);
        for (const auto& change : pending)
        {
            if (b2Body* pBody = FindBox2DBody(change.first))
            {
                pBody->SetActive(change.second);
            }
        }
    }
    if (!m_PendingPositions.empty() && !m_pWorld->IsLocked())
    {
        std::vector<std::pair<uint32_t, Point>> pending;
        pending.swap(m_PendingPositions);
        for (const auto& change : pending)
        {
            VSetPosition(change.first, change.second);
        }
    }

    // Remove actors form physics simulation which are scheduled to be destroyed
    for (uint32 actorId : m_ActorsToBeDestroyed)
    {
        if (b2Body* pBody = FindBox2DBody(actorId))
        {
            assert(m_pWorld->IsLocked() == false);

            pBody->SetActive(false);
            // (tiles4: Claw standing on it - the contact ends, as Box2D's would)
            for (auto& c : m_Ctrl)
            {
                std::vector<b2Fixture*>& g = c.second.ground;
                for (size_t gi = 0; gi < g.size();)
                {
                    if (g[gi]->GetBody() != pBody) { ++gi; continue; }
                    b2Fixture* f = g[gi];
                    g.erase(g.begin() + gi);
                    if (c.first->GetUserData()) ReclawDispatchGroundContact(false, f, c.first, &c.second.top, &c.second.moving);
                }
            }
            pBody->SetUserData(NULL);
            DetachSensors(pBody);
            m_Lite.erase(pBody);
            m_Ctrl.erase(pBody);
            m_BodyToActorMap.erase(pBody);     // (before it is gone: the map looks into the bodies)
            m_pWorld->DestroyBody(pBody);
            m_ActorToBodyMap.erase(actorId);
            m_TileContacts.erase(actorId);
            for (auto iter = m_ActorIdAndBodyList.begin(); iter != m_ActorIdAndBodyList.end(); iter++)
            {
                if (iter->first == actorId)
                {
                    m_ActorIdAndBodyList.erase(iter);
                    break;
                }
            }
        }
    }
    m_ActorsToBeDestroyed.clear();

    // Create any pending actors
    for (const ActorBodyDef* pActorBodyDef : m_ActorBodiesToBeCreated)
    {
        VAddActorBody(pActorBodyDef);
    }
    m_ActorBodiesToBeCreated.clear();

    // Create any pending fixtures
    for (const auto& fixturePair : m_FixturesToBeCreated)
    {
        VAddActorFixtureToBody(fixturePair.first, fixturePair.second);
    }
    m_FixturesToBeCreated.clear();

    // Create any pending fixtures
    for (const auto& forcePair : m_DeferredAppliedForce)
    {
        VApplyForce(forcePair.first, forcePair.second);
    }
    m_DeferredAppliedForce.clear();
}

//-----------------------------------------------------------------------------
// ClawPhysics::VAddCircle
//
//    NOT IMPLEMENTED
//
void ClawPhysics::VAddCircle(float radius, uint32_t thickness, WeakActorPtr pTargetActor)
{
    assert(false && "Not implemented.");
}

//-----------------------------------------------------------------------------
// ClawPhysics::VAddRect
//
//    NOT IMPLEMENTED
//
void ClawPhysics::VAddRect(uint32_t thickness, WeakActorPtr pTargetActor)
{
    assert(false && "Not implemented.");
}

//-----------------------------------------------------------------------------
// ClawPhysics::VAddLine
//
//    NOT IMPLEMENTED
//
void ClawPhysics::VAddLine(Point from, Point to, uint32_t thickness)
{
    assert(false && "Not implemented.");
}

//-----------------------------------------------------------------------------
// ClawPhysics::VAddStaticGeometry
//
//    Adds static geometry to physics world, like ladder or solid wall.
//
void ClawPhysics::VAddStaticGeometry(const Point& position, const Point& size, CollisionType collisionType, FixtureType fixtureType)
{
    // The level's tiles: made while the level loads, before the moving bodies
    // (which then find them) - not put in Box2D's move buffer (b2BroadPhase.h)
    struct SkipMove { SkipMove() { b2_staticProxiesSkipMove = true; } ~SkipMove() { b2_staticProxiesSkipMove = false; } } skipMove;
    if (collisionType == CollisionType_None)
    {
        return;
    }

    // The level map (Select / Minus) draws the same geometry.
    Minimap::AddGeometry(position, size, (int)collisionType);

    // Tiles physics: solid, one-way and death tiles stay out of Box2D
    // (ladders and the patches on top of them are still Box2D sensors).
    if (m_UseTiles && fixtureType != FixtureType_TopLadderGround)
    {
        if (collisionType == CollisionType_Solid)
        {
            m_TileWorld.Add((float)position.x, (float)position.y, (float)size.x, (float)size.y, TileWorld::Solid, CollisionFlag_Solid);
            return;
        }
        if (collisionType == CollisionType_Ground)
        {
            m_TileWorld.Add((float)position.x, (float)position.y, (float)size.x, (float)size.y, TileWorld::Ground, CollisionFlag_Ground);
            return;
        }
        if (collisionType == CollisionType_Death)
        {
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
            static const bool s_Dump = getenv("RECLAW_DEATHTILES") != NULL;
            if (s_Dump) fprintf(stderr, "[death] %d %d %d %d\n", (int)position.x, (int)position.y, (int)size.x, (int)size.y);
#endif
            m_TileWorld.Add((float)position.x, (float)position.y, (float)size.x, (float)size.y, TileWorld::Death, CollisionFlag_Death);
            return;
        }
    }

    // Convert pixel position and size to Box2D meters
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(position));
    b2Vec2 b2Size = PixelsToMeters(PointToB2Vec2(size));

    b2PolygonShape bodyShape;
    bodyShape.SetAsBox(b2Size.x / 2, b2Size.y / 2, 
        b2Vec2(b2Position.x + b2Size.x / 2, b2Position.y + b2Size.y / 2), 0);

    b2FixtureDef fixtureDef;
    fixtureDef.shape = &bodyShape;
    fixtureDef.friction = 0.0f;
    fixtureDef.userData = (void*)fixtureType;

    // Assign static geometry type (= tile type)
    if (collisionType == CollisionType_Solid) 
    { 
        fixtureDef.filter.categoryBits = CollisionFlag_Solid;
        fixtureDef.friction = 0.18f;
    }
    else if (collisionType == CollisionType_Ground) 
    { 
        fixtureDef.filter.categoryBits = CollisionFlag_Ground;
        fixtureDef.friction = 0.18f;
    }
    else if (collisionType == CollisionType_Climb) 
    { 
        fixtureDef.filter.categoryBits = CollisionFlag_Ladder;
        fixtureDef.isSensor = true;
    }
    else if (collisionType == CollisionType_Death) 
    { 
        fixtureDef.filter.categoryBits = CollisionFlag_Death;
    }

    /*if ((int)fixtureDef.userData != FixtureType_Solid &&
        (int)fixtureDef.userData != FixtureType_Death && 
        (int)fixtureDef.userData != FixtureType_Ground)
    { 
        fixtureDef.isSensor = true; 
    }*/

    // Have to treat ground as independent body
    // TODO: This is really ugly, redo to something better
    if (collisionType == CollisionType_Ground)
    {
        b2BodyDef bodyDef;
        bodyDef.type = b2_staticBody;
        bodyDef.position.Set(b2Position.x + b2Size.x / 2, b2Position.y + b2Size.y / 2);
        bodyDef.fixedRotation = true;
        b2Body* pBody = m_pWorld->CreateBody(&bodyDef);

        b2PolygonShape bodyShape;
        bodyShape.SetAsBox(b2Size.x / 2, b2Size.y / 2);

        b2FixtureDef fixtureDef;
        fixtureDef.shape = &bodyShape;
        fixtureDef.friction = 0.18f;
        fixtureDef.filter.categoryBits = CollisionFlag_Ground;
        fixtureDef.userData = (void*)fixtureType;
        fixtureDef.isSensor = false;
        pBody->CreateFixture(&fixtureDef);
    }
    else
    {
        m_pTiles->CreateFixture(&fixtureDef);
    }
}

// TODO: This is only applicable to Claw... make him use ActorBodyDef
void ClawPhysics::VAddDynamicActor(WeakActorPtr pActor)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VAddDynamicActor(pActor); }); return; }
    //LOG("Creating dynamic actor");

    StrongActorPtr pStrongActor = MakeStrongPtr(pActor);
    if (!pStrongActor)
    {
        return;
    }
    
    assert(pStrongActor->GetName() == "Claw");

    shared_ptr<PositionComponent> pPositionComponent = pStrongActor->GetPositionComponent();
    if (!pPositionComponent)
    {
        return;
    }
    Point position = pPositionComponent->GetPosition();

    shared_ptr<PhysicsComponent> pPhysicsComponent = pStrongActor->GetPhysicsComponent();
    if (!pPhysicsComponent)
    {
        return;
    }
    Point bodySize = pPhysicsComponent->GetBodySize();

    // Convert pixel position and size to Box2D meters
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(position));
    b2Vec2 b2BodySize = PixelsToMeters(PointToB2Vec2(bodySize));

    b2BodyDef bodyDef;
    bodyDef.allowSleep = false; // TODO: Move this into ActoBodyDef aswell
    bodyDef.type = b2_dynamicBody;
    bodyDef.position.Set(b2Position.x, b2Position.y);
    bodyDef.fixedRotation = true;
    b2Body* pBody = m_pWorld->CreateBody(&bodyDef);
    pBody->SetUserData(pStrongActor.get());
    pBody->SetGravityScale(pPhysicsComponent->GetGravityScale());

    b2CircleShape bodyShape;
    bodyShape.m_p.Set(0, (b2BodySize.x / 2 - b2BodySize.y / 2) + PixelsToMeters(5));
    bodyShape.m_radius = b2BodySize.x / 2;

    b2FixtureDef fixtureDef;
    fixtureDef.shape = &bodyShape;
    fixtureDef.density = pPhysicsComponent->GetDensity();
    fixtureDef.friction = pPhysicsComponent->GetFriction();
    fixtureDef.filter.categoryBits = CollisionFlag_Controller;
    pBody->CreateFixture(&fixtureDef);

    // Feet: a flat sole with small bevelled corners instead of a round one.
    // On a circle Claw slid off every ledge as soon as his centre passed the
    // edge; in the original he stands as long as his feet are on the ground.
    // The bevels let him glide over the seams between tiles.
    {
        const float hw = b2BodySize.x / 2 - PixelsToMeters(2);
        const float top = (b2BodySize.y / 2 - b2BodySize.x / 2) + PixelsToMeters(10);
        const float bottom = top + b2BodySize.x / 2;
        const float bev = PixelsToMeters(4);
        b2Vec2 v[6] = {
            b2Vec2(-hw, top), b2Vec2(hw, top),
            b2Vec2(hw, bottom - bev), b2Vec2(hw - bev, bottom),
            b2Vec2(-hw + bev, bottom), b2Vec2(-hw, bottom - bev) };
        b2PolygonShape sole;
        sole.Set(v, 6);
        fixtureDef.shape = &sole;
        pBody->CreateFixture(&fixtureDef);
    }

    b2PolygonShape polygonShape;
    polygonShape.SetAsBox((b2BodySize.x / 2) - PixelsToMeters(2), (b2BodySize.y - b2BodySize.x) / 2);
    fixtureDef.shape = &polygonShape;
    pBody->CreateFixture(&fixtureDef);

    // Add foot sensor - 2 px narrower each side than the body: as wide as it,
    // it brushed a wall Claw rose along, and each tile of the wall counted as
    // ground (walk animation in the air; MK 07.12)
    float sensorHeight = PixelsToMeters(24);
    polygonShape.SetAsBox(b2BodySize.x / 2 - PixelsToMeters(4), sensorHeight / 2, b2Vec2(0, (b2BodySize.y / 2) + PixelsToMeters(10)), 0);
    fixtureDef.shape = &polygonShape;
    fixtureDef.isSensor = true;
    fixtureDef.userData = (void*)FixtureType_FootSensor;
    pBody->CreateFixture(&fixtureDef);

    if (m_UseLite4)
    {
        // tiles4: Claw without fixtures (his fixtures: attached parts)
        TryMakeLite(pBody);
    }

    m_ActorToBodyMap.insert(std::make_pair(pStrongActor->GetGUID(), pBody));
    m_BodyToActorMap.insert(std::make_pair(pBody, pStrongActor->GetGUID()));
    m_ActorIdAndBodyList.push_back(std::make_pair(pStrongActor->GetGUID(), pBody));
}

//-----------------------------------------------------------------------------
// ClawPhysics::VAddKinematicBody
//
//    Adds kinematic body to world.
//
void ClawPhysics::VAddKinematicBody(WeakActorPtr pActor)
{
    assert(false && "Deprecated and not used");
}

void ClawPhysics::VAddStaticBody(WeakActorPtr pActor, const Point& bodySize, CollisionType collisionType)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VAddStaticBody(pActor, bodySize, collisionType); }); return; }
    //LOG("Creating static actor");

    StrongActorPtr pStrongActor = MakeStrongPtr(pActor);
    if (!pStrongActor)
    {
        return;
    }

    shared_ptr<PositionComponent> pPositionComponent = pStrongActor->GetPositionComponent();
    if (!pPositionComponent)
    {
        LOG_ERROR("Attempting to create static body without position component");
        return;
    }
    Point position = pPositionComponent->GetPosition();

    // Convert pixel position and size to Box2D meters
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(position));
    b2Vec2 b2BodySize = PixelsToMeters(PointToB2Vec2(bodySize));

    b2BodyDef bodyDef;
    bodyDef.type = b2_staticBody;
    bodyDef.position.Set(b2Position.x, b2Position.y);
    bodyDef.fixedRotation = true;
    b2Body* pBody = m_pWorld->CreateBody(&bodyDef);
    pBody->SetUserData(pStrongActor.get());

    b2PolygonShape bodyShape;
    bodyShape.SetAsBox(b2BodySize.x / 2, b2BodySize.y / 2);

    b2FixtureDef fixtureDef;
    fixtureDef.shape = &bodyShape;
    fixtureDef.friction = 0.0f;
    fixtureDef.userData = (void*)collisionType;
    fixtureDef.isSensor = false;
    pBody->CreateFixture(&fixtureDef);

    m_ActorToBodyMap.insert(std::make_pair(pStrongActor->GetGUID(), pBody));
    m_BodyToActorMap.insert(std::make_pair(pBody, pStrongActor->GetGUID()));
    m_ActorIdAndBodyList.push_back(std::make_pair(pStrongActor->GetGUID(), pBody));
}

bool ClawPhysics::VAddActorBody(const ActorBodyDef* actorBodyDef)
{
    //assert(actorBodyDef->collisionMask != 0x0);
    if (actorBodyDef->collisionMask == 0x0)
    {
        //LOG_WARNING("Creating actor body with CollisionMask == 0x0 !");
    }
    assert(actorBodyDef->collisionFlag != 0x0);
    assert(actorBodyDef->fixtureType != FixtureType_None);

    //LOG("Creating actor body..");

    StrongActorPtr pStrongActor = MakeStrongPtr(actorBodyDef->pActor);
    if (!pStrongActor)
    {
        assert(false && "Supplied invalid actor to create physics body from");
        return true;
    }

    // Tiles physics: an actor of sensor boxes only, standing still
    if (m_UseSensors && TryAddSensorActor(actorBodyDef))
    {
        return true;
    }

    // Cannot add bodies while the world is stepping, we need to schedule it
    if (m_pWorld->IsLocked())
    {
        m_ActorBodiesToBeCreated.push_back(actorBodyDef);
        return false;
    }

    // Convert pixel position and size to Box2D meters
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(actorBodyDef->position));
    b2Vec2 b2BodySize = PixelsToMeters(PointToB2Vec2(actorBodyDef->size));

    b2BodyDef bodyDef;
    bodyDef.type = actorBodyDef->bodyType;
    bodyDef.position.Set(b2Position.x, b2Position.y);
    bodyDef.fixedRotation = true;
    b2Body* pBody = m_pWorld->CreateBody(&bodyDef);
    assert(pBody != NULL && "Failed to create Box2D body.  Is the world currently stepping ?");
    pBody->SetUserData(pStrongActor.get());
    pBody->SetBullet(actorBodyDef->makeBullet);
    pBody->SetGravityScale(actorBodyDef->gravityScale);

    // Tiles physics: a capsule that only meets tiles (enemies) is one box -
    // ResolveTiles moves it by its box anyway
    const uint32 kTileOnly = CollisionFlag_All | CollisionFlag_Solid | CollisionFlag_Ground | CollisionFlag_Death;
    if (actorBodyDef->makeCapsule && m_UseAttached && (actorBodyDef->collisionMask & ~kTileOnly) == 0)
    {
        b2PolygonShape box;
        box.SetAsBox(b2BodySize.x / 2, b2BodySize.y / 2);
        b2FixtureDef fixtureDef;
        fixtureDef.shape = &box;
        fixtureDef.density = actorBodyDef->density;
        fixtureDef.friction = actorBodyDef->friction;
        fixtureDef.restitution = actorBodyDef->restitution;
        fixtureDef.isSensor = actorBodyDef->makeSensor;
        fixtureDef.filter.categoryBits = actorBodyDef->collisionFlag;
        fixtureDef.filter.maskBits = actorBodyDef->collisionMask;
        pBody->CreateFixture(&fixtureDef);
    }
    else if (actorBodyDef->makeCapsule)
    {
        assert((b2BodySize.x < b2BodySize.y) && "Making capsule shape for body with width bigger than height not yet supported.");

        b2CircleShape bodyShape;
        bodyShape.m_p.Set(0, b2BodySize.x / 2 - b2BodySize.y / 2);
        bodyShape.m_radius = b2BodySize.x / 2;

        b2FixtureDef fixtureDef;
        fixtureDef.shape = &bodyShape;
        fixtureDef.density = actorBodyDef->density;
        fixtureDef.friction = actorBodyDef->friction;
        fixtureDef.restitution = actorBodyDef->restitution;
        fixtureDef.isSensor = actorBodyDef->makeSensor;
        fixtureDef.filter.categoryBits = actorBodyDef->collisionFlag;
        fixtureDef.filter.maskBits = actorBodyDef->collisionMask;
        pBody->CreateFixture(&fixtureDef);

        bodyShape.m_p.Set(0, b2BodySize.y / 2 - b2BodySize.x / 2);
        fixtureDef.shape = &bodyShape;
        pBody->CreateFixture(&fixtureDef);

        b2PolygonShape polygonShape;
        polygonShape.SetAsBox((b2BodySize.x / 2) - PixelsToMeters(2), (b2BodySize.y - b2BodySize.x) / 2);
        fixtureDef.shape = &polygonShape;
        pBody->CreateFixture(&fixtureDef);
    }
    else
    {
        b2FixtureDef fixtureDef;

        b2PolygonShape rectangleShape;
        b2CircleShape circleShape;

        if (actorBodyDef->collisionShape == "Rectangle")
        {
            b2Vec2 b2Offset = PixelsToMeters(PointToB2Vec2(actorBodyDef->positionOffset));
            rectangleShape.SetAsBox(b2BodySize.x / 2, b2BodySize.y / 2, b2Offset, 0);
            fixtureDef.shape = &rectangleShape;
        }
        else if (actorBodyDef->collisionShape == "Circle")
        {
            circleShape.m_p.Set(0, 0);
            circleShape.m_radius = b2BodySize.x / 2;
            fixtureDef.shape = &circleShape;
        }
        else
        {
            LOG_ERROR("Conflicting shape: " + actorBodyDef->collisionShape);
            assert(false && "Unknown collision shape.");
        }

        fixtureDef.friction = actorBodyDef->friction;
        fixtureDef.density = actorBodyDef->density;
        fixtureDef.restitution = actorBodyDef->restitution;
        fixtureDef.userData = (void*)actorBodyDef->fixtureType;
        fixtureDef.isSensor = actorBodyDef->makeSensor;
        fixtureDef.filter.categoryBits = actorBodyDef->collisionFlag;
        fixtureDef.filter.maskBits = actorBodyDef->collisionMask;
        pBody->CreateFixture(&fixtureDef);
    }

    if (actorBodyDef->addFootSensor)
    {
        // Add foot sensor
        b2PolygonShape polygonShape;
        b2FixtureDef fixtureDef;

        float sensorHeight = PixelsToMeters(24);
        polygonShape.SetAsBox(b2BodySize.x / 2 - PixelsToMeters(2), sensorHeight / 2, b2Vec2(0, b2BodySize.y / 2), 0);
        fixtureDef.shape = &polygonShape;
        fixtureDef.isSensor = true;
        fixtureDef.userData = (void*)FixtureType_FootSensor;
        pBody->CreateFixture(&fixtureDef);
    }

    // TODO: Remove reduntant code up there... 
    for (ActorFixtureDef actorFixtureDef : actorBodyDef->fixtureList)
    {
        // If it has 0 size, set it to body size
        if (actorFixtureDef.size.IsZeroXY())
        {
            actorFixtureDef.size = actorBodyDef->size;
        }

        m_CreatingBody = true;
        AddActorFixtureToBody(pBody, &actorFixtureDef);
        m_CreatingBody = false;
    }

    if (m_UseLite)
    {
        TryMakeLite(pBody);
    }

    m_ActorToBodyMap.insert(std::make_pair(pStrongActor->GetGUID(), pBody));
    m_BodyToActorMap.insert(std::make_pair(pBody, pStrongActor->GetGUID()));
    m_ActorIdAndBodyList.push_back(std::make_pair(pStrongActor->GetGUID(), pBody));

    if (actorBodyDef->setInitialSpeed)
    {
        VSetLinearSpeed(pStrongActor->GetGUID(), actorBodyDef->initialSpeed);
    }
    else if (actorBodyDef->setInitialImpulse)
    {
        VApplyLinearImpulse(pStrongActor->GetGUID(), actorBodyDef->initialSpeed);
    }
    return true;
}

void ClawPhysics::AddActorFixtureToBody(b2Body* pBody, const ActorFixtureDef* pFixtureDef)
{
    assert(pBody);
    assert(pFixtureDef);
    if (m_UseAttached && TryAttachSensor(pBody, pFixtureDef))
    {
        return;
    }
    if (m_UseLite5 && !m_CreatingBody && pBody->GetType() == b2_dynamicBody && pBody->GetUserData())
    {
        // tiles5: a fixture added to a moving body later is an attached part (Claw's rope sensor)
        AttachedSensor a{};
        a.ownerId = static_cast<Actor*>(pBody->GetUserData())->GetGUID();
        a.pBody = pBody;
        a.category = pFixtureDef->collisionFlag;
        a.mask = pFixtureDef->collisionMask;
        a.type = (uint8_t)pFixtureDef->fixtureType;
        a.converted = true;
        a.part = true;
        a.solid = !pFixtureDef->isSensor;
        if (pFixtureDef->collisionShape == "Circle")
        {
            a.circle = true;
            a.l = (float)pFixtureDef->offset.x; a.t = (float)pFixtureDef->offset.y; a.r = (float)pFixtureDef->size.x / 2;
        }
        else
        {
            const float hw = (float)pFixtureDef->size.x / 2, hh = (float)pFixtureDef->size.y / 2;
            a.l = (float)pFixtureDef->offset.x - hw; a.r = (float)pFixtureDef->offset.x + hw;
            a.t = (float)pFixtureDef->offset.y - hh; a.b = (float)pFixtureDef->offset.y + hh;
        }
        uint32_t index;
        if (!m_AttachedFree.empty()) { index = m_AttachedFree.back(); m_AttachedFree.pop_back(); m_Attached[index] = a; }
        else { index = (uint32_t)m_Attached.size(); m_Attached.push_back(a); }
        m_Converted.push_back(index);
        if (!m_Ctrl.count(pBody)) m_Ctrl[pBody];
        return;
    }

    b2Vec2 b2FixtureSize = PixelsToMeters(PointToB2Vec2(pFixtureDef->size));
    b2Vec2 b2Offset = PixelsToMeters(PointToB2Vec2(pFixtureDef->offset));

    b2FixtureDef fixture;

    b2PolygonShape rectangleShape;
    b2CircleShape circleShape;

    if (pFixtureDef->collisionShape == "Rectangle")
    {
        rectangleShape.SetAsBox(b2FixtureSize.x / 2, b2FixtureSize.y / 2, b2Offset, 0);
        fixture.shape = &rectangleShape;
    }
    else if (pFixtureDef->collisionShape == "Circle")
    {
        circleShape.m_p.Set(b2Offset.x, b2Offset.y);
        circleShape.m_radius = b2FixtureSize.x / 2;
        fixture.shape = &circleShape;
    }
    else
    {
        LOG_ERROR("Conflicting shape: " + pFixtureDef->collisionShape);
        assert(false && "Unknown collision shape.");
    }

    fixture.friction = pFixtureDef->friction;
    fixture.density = pFixtureDef->density;
    fixture.restitution = pFixtureDef->restitution;
    fixture.userData = (void*)pFixtureDef->fixtureType;
    fixture.isSensor = pFixtureDef->isSensor;
    fixture.filter.categoryBits = pFixtureDef->collisionFlag;
    fixture.filter.maskBits = pFixtureDef->collisionMask;
    DO_AND_CHECK(pBody->CreateFixture(&fixture));
}

void ClawPhysics::VAddActorFixtureToBody(uint32_t actorId, const ActorFixtureDef* pFixtureDef)
{
    if (!pFixtureDef->isSensor && !m_Lite.empty())
    {
        if (b2Body* pBody = FindBox2DBody(actorId))
            if (m_Lite.count(pBody)) LOG_WARNING("Physics tiles2: a solid fixture added to a body without fixtures (it stays in Box2D too)");
    }
    if (FindSensorActor(actorId))
    {
        if (pFixtureDef->isSensor && pFixtureDef->collisionShape == "Rectangle")
        {
            AddSensorFix(m_SensorIndex[actorId], pFixtureDef->size, pFixtureDef->offset,
                         (uint32_t)pFixtureDef->collisionFlag, (uint32_t)pFixtureDef->collisionMask, (int)pFixtureDef->fixtureType);
            return;
        }
        // something solid or round: the actor becomes a Box2D body after all
        PromoteSensorActor(actorId);
    }

    if (m_pWorld->IsLocked())
    {
        m_FixturesToBeCreated.push_back(std::make_pair(actorId, pFixtureDef));
        return;
    }

    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        AddActorFixtureToBody(pBody, pFixtureDef);
    }
    else
    {
        LOG_WARNING("Failed to add fixture to body. Is Physics world updating: " + ToStr(m_pWorld->IsLocked()));
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VRemoveActor
//
//    Removes actor from physics world.
//
void ClawPhysics::VRemoveActor(uint32_t actorId)
{
    if (FindSensorActor(actorId))
    {
        RemoveSensorActor(actorId);
        return;
    }
    // Clear any user data
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetUserData(NULL);
    }
    m_FarPaused.erase(actorId);

    ScheduleActorForRemoval(actorId);
}

//-----------------------------------------------------------------------------
// ClawPhysics::VRenderDiagnostics
//
//    Renders contact points, lines etc. for debugging purposes.
//        This (should be) configurable.
//
void ClawPhysics::VRenderDiagnostics(SDL_Renderer* pRenderer, shared_ptr<CameraNode> pCamera)
{
    if (!g_pApp->GetGameCheats()->showPhysicsDebug)
    {
        return;
    }

    //PROFILE_CPU("Render diagnostics");
    m_pDebugDrawer->PrepareForDraw(pRenderer, pCamera);

    // Set camera bounds, dont render everything, only relevant stuff on visible scene by camera
    // 15ms -> 0.3ms performance boost per frame on level 1
    b2AABB aabb;
    Point cameraPos = pCamera->GetPosition();

    // Convert pixel coordinates to meters
    b2Vec2 b2LowerBound = PixelsToMeters(PointToB2Vec2(cameraPos));
    b2Vec2 b2UpperBound = PixelsToMeters(PointToB2Vec2(Point(cameraPos.x + pCamera->GetWidth(), cameraPos.y + pCamera->GetHeight())));

    aabb.lowerBound = b2LowerBound; //b2Vec2(cameraPos.x, cameraPos.y);
    aabb.upperBound = b2UpperBound; //b2Vec2(cameraPos.x + pCamera->GetWidth(), cameraPos.y + pCamera->GetHeight());
    m_pWorld->DrawDebugDataInAABB(aabb);
}

//-----------------------------------------------------------------------------
// ClawPhysics::VCreateTrigger
//
//    Creates a trigger from given actor.
//
void ClawPhysics::VCreateTrigger(WeakActorPtr pActor, const Point& pos, Point& size, bool isStatic)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VCreateTrigger(pActor, pos, size, isStatic); }); return; }
    StrongActorPtr pStrongActor = MakeStrongPtr(pActor);
    if (!pStrongActor)
    {
        return;
    }

    if (m_UseSensors && isStatic && !FindBox2DBody(pStrongActor->GetGUID()) && !FindSensorActor(pStrongActor->GetGUID()))
    {
        // a still trigger box: sensor list (default Box2D filter: category 1, mask all)
        m_SensorIndex[pStrongActor->GetGUID()] = (uint32_t)m_SensorActors.size();
        m_SensorActors.push_back(SensorActor{ pStrongActor->GetGUID(), pStrongActor.get(), (float)pos.x, (float)pos.y, true, false });
        AddSensorFix((uint32_t)m_SensorActors.size() - 1, size, Point(0, 0), 0x0001, 0xFFFF, (int)FixtureType_Trigger);
        return;
    }

    // Convert pixel position and size to Box2D meters
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(pos));
    b2Vec2 b2BodySize = PixelsToMeters(PointToB2Vec2(size));

    b2BodyDef bodyDef;
    if (isStatic)
    {
        bodyDef.type = b2_staticBody;
    }
    else
    {
        bodyDef.type = b2_dynamicBody;
    }
    bodyDef.position.Set(b2Position.x, b2Position.y);
    bodyDef.fixedRotation = true;
    b2Body* pBody = m_pWorld->CreateBody(&bodyDef);
    pBody->SetUserData(pStrongActor.get());

    b2PolygonShape bodyShape;
    bodyShape.SetAsBox(b2BodySize.x / 2, b2BodySize.y / 2);

    b2FixtureDef fixtureDef;
    fixtureDef.shape = &bodyShape;
    fixtureDef.userData = (void*)FixtureType_Trigger;
    fixtureDef.isSensor = true;
    pBody->CreateFixture(&fixtureDef);

    if (m_UseLite5 && !isStatic)
    {
        TryMakeLite(pBody);
    }

    m_ActorToBodyMap.insert(std::make_pair(pStrongActor->GetGUID(), pBody));
    m_BodyToActorMap.insert(std::make_pair(pBody, pStrongActor->GetGUID()));
    m_ActorIdAndBodyList.push_back(std::make_pair(pStrongActor->GetGUID(), pBody));
}

//-----------------------------------------------------------------------------
// ClawPhysics::VApplyForce
//
//    Applies force to given actor.
//
void ClawPhysics::VApplyForce(uint32_t actorId, const Point& force)
{
    if (m_pWorld->IsLocked())
    {
        m_DeferredAppliedForce.push_back(std::make_pair(actorId, force));
        return;
    }

    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->ApplyLinearImpulseToCenter(PointToB2Vec2(force), true);
    }
    else
    {
        LOG_WARNING("Failed to find actor's body");
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VApplyLinearImpulse
//
//    Applies linear impulse to given actor.
//
void ClawPhysics::VApplyLinearImpulse(uint32_t actorId, const Point& impulse)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->ApplyLinearImpulseToCenter(PointToB2Vec2(impulse), true);
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VKinematicMove
//
//    Forces position change to given actor.
//
bool ClawPhysics::VKinematicMove(const Point& pos, uint32_t actorId)
{
    assert(false && "VKinematicMove: implement me");
    return true;
}

//-----------------------------------------------------------------------------
// ClawPhysics::VStopActor
//
//    Stops given actor's movement.
//
void ClawPhysics::VStopActor(uint32_t actorId)
{
    assert(false && "VStopActor: implement me");
}

//-----------------------------------------------------------------------------
// ClawPhysics::VGetVelocity
//
//    Gets velocity of given actor.
//
Point ClawPhysics::VGetVelocity(uint32_t actorId)
{
    if (b2Body* pActorBody = FindBox2DBody(actorId))
    {
        b2Vec2 velocity = pActorBody->GetLinearVelocity();
        return b2Vec2ToPoint(velocity);
    }

    return Point();
}

//-----------------------------------------------------------------------------
// ClawPhysics::SetVelocity
//
//    Sets velocity to given actor
//
void ClawPhysics::SetVelocity(uint32_t actorId, const Point& velocity)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetLinearVelocity(b2Vec2(velocity.x, velocity.y));
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VTranslate
//
//    Attempts to move actor in given direction.
//
void ClawPhysics::VTranslate(uint32_t actorId, const Point& dir)
{
    assert(false && "VTranslate: implement me");
}

//-----------------------------------------------------------------------------
// ClawPhysics::VSetLinearSpeed
//
//    Assigns linear speed to actor
//
void ClawPhysics::VSetLinearSpeed(uint32_t actorId, const Point& speed)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetLinearVelocity(b2Vec2(speed.x, speed.y));
        /*shared_ptr<PhysicsComponent> pPhysicsComponent = GetPhysicsComponentFromB2Body(pBody);
        if (pPhysicsComponent->HasConstantSpeed())
        {
            pBody->SetLinearVelocity(PointToB2Vec2(speed));
        }
        else
        {
            b2Vec2 grav = pBody->GetLinearVelocity();
            double ySpeed = speed.y;
            if (speed.y < 0)
            {
                pBody->SetLinearVelocity(b2Vec2(grav.x, -8.8));
            }
            else if (grav.y < -2 && speed.y >= 0)
            {
                pBody->SetLinearVelocity(b2Vec2(grav.x, -2));
            }
            grav = pBody->GetLinearVelocity();
            //pBody->SetLinearVelocity(b2Vec2(speed.x, speed.y));
            //pBody->SetLinearVelocity(b2Vec2(50, grav.y));
            //pBody->SetGravityScale(0.0f);
            if (fabs(speed.x) > (PointCoord)DBL_EPSILON)
            {
                pBody->SetLinearVelocity(b2Vec2(speed.x < 0 ? -5 : 5, grav.y));
            }
            else
            {
                pBody->SetLinearVelocity(b2Vec2(0, grav.y));
            }
            pBody->ApplyForce(m_pWorld->GetGravity(), pBody->GetWorldCenter(), true);

            grav = pBody->GetLinearVelocity();
            if (grav.y < -8.8)
            {
                pBody->SetLinearVelocity(b2Vec2(grav.x, -8.8));
            }
            if (grav.y > 14)
            {
                pBody->SetLinearVelocity(b2Vec2(grav.x, 14));
            }
        }*/
    }
}

void ClawPhysics::VAddLinearSpeed(uint32_t actorId, const Point& speedIncrement)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        b2Vec2 currSpeed = pBody->GetLinearVelocity();
        b2Vec2 modifiedSpeed = currSpeed + PointToB2Vec2(speedIncrement);
        pBody->SetLinearVelocity(modifiedSpeed);
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VSetPosition
//
//    Sets position to given actor.
//
void ClawPhysics::VSetPosition(uint32_t actorId, const Point& position)
{
    if (m_pWorld->IsLocked())
    {
        m_PendingPositions.push_back(std::make_pair(actorId, position));
        return;
    }
    b2Vec2 b2Position = PixelsToMeters(PointToB2Vec2(position));
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetTransform(b2Position, 0);
    }
    else if (SensorActor* pSensor = FindSensorActor(actorId))
    {
        if (pSensor->x != (float)position.x || pSensor->y != (float)position.y)
        {
            pSensor->x = (float)position.x;
            pSensor->y = (float)position.y;
            m_SensorGridDirty = true;
            ++m_SensorMoves;
        }
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VGetPosition
//
//    Gets position of given actor.
//
Point ClawPhysics::VGetPosition(uint32_t actorId)
{
    assert(false && "VGetPosition: implement me");
    return Point();
}

//-----------------------------------------------------------------------------
// ClawPhysics::VActivate
//
//    Activates processing of the body in Box2D world.
//
void ClawPhysics::VActivate(uint32_t actorId)
{
    if (m_pWorld->IsLocked())
    {
        m_PendingActivations.push_back(std::make_pair(actorId, true));
        return;
    }
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetActive(true);
    }
    else if (SensorActor* pSensor = FindSensorActor(actorId))
    {
        pSensor->active = true;
    }
}

//-----------------------------------------------------------------------------
// ClawPhysics::VDeactivate
//
//    Deactivates processing of the body in Box2D world.
//
void ClawPhysics::VDeactivate(uint32_t actorId)
{
    if (m_pWorld->IsLocked())
    {
        m_PendingActivations.push_back(std::make_pair(actorId, false));
        return;
    }
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetActive(false);
    }
    else if (SensorActor* pSensor = FindSensorActor(actorId))
    {
        pSensor->active = false;   // (the next step ends what it touched)
    }
}

int g_PerfBodiesMoving = 0, g_PerfBodiesAwake = 0, g_PerfContacts = 0, g_PerfPhysicsSteps = 0;

void ClawPhysics::VSetFarPaused(uint32_t actorId, bool far)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VSetFarPaused(actorId, far); }); return; }
    b2Body* pBody = FindBox2DBody(actorId);
    if (!pBody) { m_FarPaused.erase(actorId); return; }
    if (far)
    {
        if (pBody->GetType() != b2_staticBody && pBody->IsActive())
        {
            pBody->SetActive(false);
            m_FarPaused.insert(actorId);
        }
    }
    else if (m_FarPaused.erase(actorId))
    {
        pBody->SetActive(true);
    }
}

bool ClawPhysics::VIsAwake(uint32_t actorId)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        return pBody->IsAwake();
    }

    return false;
}

void ClawPhysics::VChangeCollisionFlag(uint32_t actorId, uint32 fromFlag, uint32 toFlag)
{
    if (FindSensorActor(actorId))
    {
        const uint32_t a = m_SensorIndex[actorId];
        for (SensorFix& f : m_SensorFixes)
        {
            if (f.actor == a && (f.category & fromFlag))
            {
                f.category = (f.category & ~fromFlag) | toFlag;
            }
        }
        return;
    }
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        for (AttachedSensor& a : m_Attached)
        {
            if (!a.removed && a.pBody == pBody && (a.category & fromFlag))
            {
                a.category = (a.category & ~fromFlag) | toFlag;
            }
        }
        auto lite = m_Lite.find(pBody);
        if (lite != m_Lite.end() && (lite->second.category & fromFlag))
        {
            lite->second.category = (lite->second.category & ~fromFlag) | toFlag;
        }
        b2Fixture* pFixture = pBody->GetFixtureList();
        while (pFixture != NULL)
        {
            b2Filter filter = pFixture->GetFilterData();
            if (filter.categoryBits & fromFlag)
            {
                filter.categoryBits &= ~fromFlag;
                filter.categoryBits |= toFlag;
                pFixture->SetFilterData(filter);
            }
            pFixture = pFixture->GetNext();
        }
    }
}

SDL_Rect ClawPhysics::VGetAABB(uint32_t actorId, bool discardSensors)
{
    SDL_Rect aabbRect = { 0, 0, 0, 0 };
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        b2AABB aabb = GetBodyAABB(pBody, discardSensors);
        auto lite = m_Lite.find(pBody);
        if (lite != m_Lite.end())
        {
            // (its box: kept here, with Box2D's skin)
            const b2Vec2 bp = pBody->GetPosition();
            b2AABB la;
            la.lowerBound = bp + PixelsToMeters(b2Vec2(lite->second.l, lite->second.t));
            la.upperBound = bp + PixelsToMeters(b2Vec2(lite->second.r, lite->second.b));
            // (without the skin: Box2D's box of the fixture had it once, the lite box twice)
            const b2Vec2 hair = PixelsToMeters(b2Vec2(0.75f, 0.75f));
            la.lowerBound += hair; la.upperBound -= hair;
            if (aabb.lowerBound.x > aabb.upperBound.x) aabb = la;
            else aabb.Combine(aabb, la);
        }
        if (!discardSensors)
        {
            // (its sensors kept outside Box2D, with Box2D's 0.75 px skin)
            const b2Vec2 bp = pBody->GetPosition();
            for (const AttachedSensor& a : m_Attached)
            {
                if (a.removed || a.pBody != pBody) continue;
                const float l = a.circle ? a.l - a.r : a.l - 0.75f, t = a.circle ? a.t - a.r : a.t - 0.75f;
                const float r = a.circle ? a.l + a.r : a.r + 0.75f, b = a.circle ? a.t + a.r : a.b + 0.75f;
                b2AABB sa;
                sa.lowerBound = bp + PixelsToMeters(b2Vec2(l, t));
                sa.upperBound = bp + PixelsToMeters(b2Vec2(r, b));
                aabb.Combine(aabb, sa);
            }
        }
        /*aabb.lowerBound = b2Vec2(FLT_MAX, FLT_MAX);
        aabb.upperBound = b2Vec2(-FLT_MAX, -FLT_MAX);
        b2Fixture* pFixture = pBody->GetFixtureList();
        while (pFixture != NULL)
        {
            aabb.Combine(aabb, ReclawFixtureAABB(pFixture));
            pFixture = pFixture->GetNext();
        }*/

        Point pointLowerBound = b2Vec2ToPoint(MetersToPixels(aabb.lowerBound));
        Point pointUpperBound = b2Vec2ToPoint(MetersToPixels(aabb.upperBound));

        aabbRect.x = (int)pointLowerBound.x;
        aabbRect.y = (int)pointLowerBound.y;
        aabbRect.w = (int)(pointUpperBound.x - pointLowerBound.x);
        aabbRect.h = (int)(pointUpperBound.y - pointLowerBound.y);
        
        return aabbRect;
    }
    if (SensorActor* pSensor = FindSensorActor(actorId))
    {
        // (all sensors: with discardSensors nothing, as Box2D gave)
        if (discardSensors) return aabbRect;
        const uint32_t a = m_SensorIndex[actorId];
        float l = FLT_MAX, t = FLT_MAX, r = -FLT_MAX, b = -FLT_MAX;
        for (const SensorFix& f : m_SensorFixes)
        {
            if (f.actor != a) continue;
            l = std::min(l, f.l); t = std::min(t, f.t); r = std::max(r, f.r); b = std::max(b, f.b);
        }
        if (l <= r)
        {
            // (Box2D's boxes have a 0.75 px skin)
            aabbRect.x = (int)(pSensor->x + l - 0.75f);
            aabbRect.y = (int)(pSensor->y + t - 0.75f);
            aabbRect.w = (int)(r - l + 1.5f);
            aabbRect.h = (int)(b - t + 1.5f);
        }
        return aabbRect;
    }

    assert(false && "Could not find actor to retrieve AABB");
    return aabbRect;
}

/// Callback to check for overlap of given body.
struct CheckOverlapCallback : b2QueryCallback
{
    CheckOverlapCallback(const b2Body* body, FixtureType overlapType) :
    m_body(body), m_isOverlap(false), m_TestOverlapType(overlapType) {}

    // override
    bool ReportFixture(b2Fixture* fixture)
    {
        // Skip self.
        if (fixture->GetBody() == m_body)
            return true;

        for (const b2Fixture* bodyFixture = m_body->GetFixtureList(); bodyFixture;
            bodyFixture = bodyFixture->GetNext())
        {
            if (b2TestOverlap(fixture->GetShape(), 0, bodyFixture->GetShape(), 0,
                fixture->GetBody()->GetTransform(), m_body->GetTransform()))
            {
                if (fixture->GetUserData() == (void*)m_TestOverlapType)
                {
                    m_isOverlap = true;
                    return false;
                }
            }
        }

        return true;
    }

    FixtureType m_TestOverlapType;
    const b2Body* m_body;
    bool m_isOverlap;
};

bool ClawPhysics::VIsActorOverlap(uint32_t actorId, FixtureType overlapType)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        auto lite = m_Lite.find(pBody);
        if (lite != m_Lite.end())
        {
            // a body without fixtures: its box against the fixtures of that type
            const b2Vec2 bp = pBody->GetPosition();
            const LiteShape& L = lite->second;
            const float l = bp.x * METERS_TO_PIXELS + L.l, t = bp.y * METERS_TO_PIXELS + L.t;
            const float r = bp.x * METERS_TO_PIXELS + L.r, b = bp.y * METERS_TO_PIXELS + L.b;
            m_PlatFound.clear();
            struct Q : b2QueryCallback
            {
                std::vector<b2Fixture*>* pFound;
                bool ReportFixture(b2Fixture* f) override { pFound->push_back(f); return true; }
            } q;
            q.pFound = &m_PlatFound;
            b2AABB a;
            a.lowerBound = PixelsToMeters(b2Vec2(l, t));
            a.upperBound = PixelsToMeters(b2Vec2(r, b));
            m_pWorld->QueryAABB(&q, a);
            for (b2Fixture* f : m_PlatFound)
            {
                if (f->GetBody() == pBody || f->GetUserData() != (void*)overlapType) continue;
                const b2AABB fa = ReclawFixtureAABB(f);
                if (fa.lowerBound.x * METERS_TO_PIXELS < r && fa.upperBound.x * METERS_TO_PIXELS > l &&
                    fa.lowerBound.y * METERS_TO_PIXELS < b && fa.upperBound.y * METERS_TO_PIXELS > t) return true;
            }
            return false;
        }
        CheckOverlapCallback callback(pBody, overlapType);
        b2AABB aabb = GetBodyAABB(pBody, true);
        m_pWorld->QueryAABB(&callback, aabb);
        return callback.m_isOverlap;
    }

    return false;
}

class RayCastCallback_Filtered : public b2RayCastCallback
{
public:
    RayCastCallback_Filtered(const Point& p1, const Point& p2, uint32 filter)
    {
        m_Filter = filter;
        m_Fraction = 1.0f;
        
        float diffX = fabs(p1.x - p2.x);
        float diffY = fabs(p1.y - p2.y);
        m_MaxDistance = sqrt((diffX * diffX) + (diffY * diffY));

        m_RaycastResult.deltaX = p2.x - p1.x;
        m_RaycastResult.deltaY = p2.y - p1.y;
    }

    virtual float32 ReportFixture(b2Fixture* fixture, const b2Vec2& point, const b2Vec2& normal, float32 fraction) override
    {
        if (!(fixture->GetFilterData().categoryBits & m_Filter))
        {
            return 1.0f;
        }

        if (fabs(fraction) < m_Fraction)
        {
            m_Fraction = fraction;
            m_RaycastResult.foundIntersection = true;
            m_RaycastResult.movingPlatform = fixture->GetBody()->GetType() == b2_kinematicBody &&
                                              (intptr_t)fixture->GetUserData() == FixtureType_Ground &&
                                              !fixture->IsSensor();
        }

        return 1.0f;
    }

    void ReportTileHit(float fraction)
    {
        if (fraction < m_Fraction)
        {
            m_Fraction = fraction;
            m_RaycastResult.foundIntersection = true;
            m_RaycastResult.movingPlatform = false;
        }
    }

    RaycastResult GetRaycastResult()
    {
        m_RaycastResult.closestPixelDistance = m_Fraction * m_MaxDistance;
        m_RaycastResult.deltaX *= m_Fraction;
        m_RaycastResult.deltaY *= m_Fraction;

        return m_RaycastResult;
    }

private:
    uint32 m_Filter;
    float32 m_Fraction;
    float m_MaxDistance;
    RaycastResult m_RaycastResult;
};

RaycastResult ClawPhysics::VRayCast(const Point& fromPoint, const Point& toPoint, uint32 filterMask)
{
    RayCastCallback_Filtered callback(fromPoint, toPoint, filterMask);

    b2Vec2 b2fromPoint = PixelsToMeters(PointToB2Vec2(fromPoint));
    b2Vec2 b2toPoint = PixelsToMeters(PointToB2Vec2(toPoint));

    m_pWorld->RayCast(&callback, b2fromPoint, b2toPoint);

    if (m_UseTiles)
    {
        float fraction = 1.0f;
        if (m_TileWorld.RayCast((float)fromPoint.x, (float)fromPoint.y, (float)toPoint.x, (float)toPoint.y, filterMask, fraction))
        {
            callback.ReportTileHit(fraction);
        }
    }

    return callback.GetRaycastResult();
}

// HACK: THIS WHOLE METHOD IS A HACK AND IT DOES NOT DO WHAT IT SHOULD DO
// THIS IS TIGHTLY COUPLED TO CLAW'S CROUCHING
void ClawPhysics::VSetBoxSize(uint32_t actorId, const Point& size)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VSetBoxSize(actorId, size); }); return; }
    b2Body* pBody = FindBox2DBody(actorId);
    if (!pBody) return;
    auto lite = m_Lite.find(pBody);
    if (lite != m_Lite.end())
    {
        // a body without fixtures: its box, same centre (with Box2D's 0.75 px skin)
        LiteShape& L = lite->second;
        const float cx = (L.l + L.r) / 2, cy = (L.t + L.b) / 2;
        const float hw = (float)size.x / 2 + 0.75f, hh = (float)size.y / 2 + 0.75f;
        L.l = cx - hw; L.r = cx + hw; L.t = cy - hh; L.b = cy + hh;
    }
    for (b2Fixture* pFixture = pBody->GetFixtureList(); pFixture; pFixture = pFixture->GetNext())
    {
        if (pFixture->IsSensor() || pFixture->GetShape()->GetType() != b2Shape::e_polygon) continue;
        b2PolygonShape* pShape = static_cast<b2PolygonShape*>(pFixture->GetShape());
        const b2Vec2 center = pShape->m_centroid;
        pShape->SetAsBox(PixelsToMeters((float)size.x) / 2, PixelsToMeters((float)size.y) / 2, center, 0);
    }
    pBody->ResetMassData();
    pBody->SetAwake(true);
}

void ClawPhysics::VScaleActor(uint32_t actorId, double scale)
{
    if (m_pWorld->IsLocked()) { m_PendingCalls.push_back([=]() mutable { VScaleActor(actorId, scale); }); return; }
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        if (m_Ctrl.count(pBody))
        {
            // tiles4, Claw: his parts - ducking, the head circle meets nothing and
            // (original movement) the body box keeps only its part from 10 px below
            // his position down - CLAW.EXE's ducking rectangle is (-16,10)-(16,60);
            // without it only the feet circle was left to be hit (20 px)
            const bool cut = g_pApp->GetGlobalOptions()->originalMovement;
            AttachedSensor* pRect = NULL;
            AttachedSensor* pHead = NULL;
            for (uint32_t ci : m_Converted)
            {
                AttachedSensor& a = m_Attached[ci];
                if (a.removed || a.pBody != pBody || !a.solid) continue;
                if (scale >= 1.0)
                {
                    a.mask = 0xFFFFFFFF;
                    if (a.ducked) { a.t = a.duckT; a.ducked = false; }
                    continue;
                }
                if (!a.circle) { if (!pRect || a.t < pRect->t) pRect = &a; }
                else if (!pHead || a.t < pHead->t) pHead = &a;
            }
            if (pRect)
            {
                if (cut && pRect->b > 10.0f + 1.0f)
                {
                    if (!pRect->ducked) { pRect->duckT = pRect->t; pRect->ducked = true; }
                    pRect->t = std::max(pRect->duckT, 10.0f);
                }
                else pRect->mask = 0;
            }
            if (pHead) pHead->mask = 0;
            return;
        }
        if (scale < 1.0)
        {
            b2Fixture* pBodyRectangleFixture = NULL;
            b2Fixture* pHeadCircleFixture = NULL;

            b2Fixture* fixture = pBody->GetFixtureList();
            while (fixture != NULL)
            {
                if (fixture->IsSensor())
                {
                    fixture = fixture->GetNext();
                    continue;
                }
                if (fixture->GetShape()->GetType() == b2Shape::e_circle)
                {
                    if (pHeadCircleFixture == NULL)
                    {
                        pHeadCircleFixture = fixture;
                    }
                    else
                    {
                        if (ReclawFixtureAABB(fixture).lowerBound.y < ReclawFixtureAABB(pHeadCircleFixture).lowerBound.y)
                        {
                            pHeadCircleFixture = fixture;
                        }
                    }
                }
                else if (fixture->GetShape()->GetType() == b2Shape::e_polygon)
                {
                    if (pBodyRectangleFixture == NULL)
                    {
                        pBodyRectangleFixture = fixture;
                    }
                    else
                    {
                        if (ReclawFixtureAABB(fixture).lowerBound.y < ReclawFixtureAABB(pBodyRectangleFixture).lowerBound.y)
                        {
                            pBodyRectangleFixture = fixture;
                        }
                    }
                }
                fixture = fixture->GetNext();
            }

            assert(pBodyRectangleFixture && pHeadCircleFixture);
            auto a = pBodyRectangleFixture->GetFilterData();
            auto b = pHeadCircleFixture->GetFilterData();
            a.maskBits = 0x0;
            b.maskBits = 0x0;

            pBodyRectangleFixture->SetFilterData(a);
            pHeadCircleFixture->SetFilterData(b);
        }
        else
        {
            b2Fixture* fixture = pBody->GetFixtureList();
            while (fixture != NULL)
            {
                if (fixture->IsSensor())
                {
                    fixture = fixture->GetNext();
                    continue;
                }
                
                auto a = fixture->GetFilterData();
                a.maskBits = 0xFFFFFFFF;
                fixture->SetFilterData(a);

                fixture = fixture->GetNext();
            }
        }
    }
}

//=====================================================================================================================
// Private implementations
//=====================================================================================================================

b2Body* ClawPhysics::FindBox2DBody(uint32 actorId)
{
    ActorIDToBox2DBodyMap::const_iterator found = m_ActorToBodyMap.find(actorId);
    if (found != m_ActorToBodyMap.end())
        return found->second;

    return NULL;
}

uint32 ClawPhysics::FindActorId(b2Body* pBody)
{
    Box2DBodyToActorIDMap::const_iterator found = m_BodyToActorMap.find(pBody);
    if (found != m_BodyToActorMap.end())
        return found->second;

    return 0;
}

//=====================================================================================================================

IGamePhysics* CreateClawPhysics()
{
    std::unique_ptr<IGamePhysics> pClawPhysics;
    pClawPhysics.reset(new ClawPhysics);

    if (pClawPhysics.get() && !pClawPhysics->VInitialize())
    {
        pClawPhysics.reset();
    }

    return pClawPhysics.release();
}


void ClawPhysics::VSetLinearSpeedEx(uint32_t actorId, const Point& speed)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetLinearVelocity(b2Vec2(speed.x, speed.y));
    }
}

void ClawPhysics::VSetGravityScale(uint32_t actorId, const float gravityScale)
{
    if (b2Body* pBody = FindBox2DBody(actorId))
    {
        pBody->SetGravityScale(gravityScale);
    }
}

Point ClawPhysics::GetGravity() const
{
    return b2Vec2ToPoint(m_pWorld->GetGravity());
}

//=====================================================================================================================
// Tiles physics (<PhysicsEngine>tiles)
//
// Box2D still steps every body (gravity, velocities, actors pushing each
// other, elevators, sensors), but the level's solid / one-way / death tiles
// are not in it. After the step each moving body is moved from where it was
// to where Box2D put it, against the tiles: first sideways, then up / down
// (one-way tiles stop it only from above). What it then touches replaces the
// contacts Box2D used to report for tiles: foot on the ground, standing on a
// one-way tile, death tiles, a projectile hitting a wall.
//=====================================================================================================================

namespace
{
    enum : uint8_t
    {
        TileContact_Foot = 1,         // foot sensor on a solid / death tile
        TileContact_OneWay = 2,       // standing on a one-way tile
        TileContact_Death = 4,
        TileContact_Projectile = 8,
        TileContact_Platform = 16,    // tiles2: a body without fixtures on a platform
    };

    // Box2D keeps a polygon 0.75 px (b2_polygonRadius) away from what it lies
    // on; its fixture boxes include that skin. Resting bodies stand this far
    // above a tile, so positions match the Box2D physics.
    float TileGap()
    {
        static float s_Gap = -1.0f;
        if (s_Gap < 0.0f)
        {
            s_Gap = 0.375f;
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
            if (const char* env = getenv("RECLAW_TILE_GAP")) s_Gap = (float)atof(env);
#endif
        }
        return s_Gap;
    }
    const float kTouch = 0.76f;       // px: tiles nearer than this touch
    const float kOneWayCatch = 3.75f; // px: a sole this far below a one-way top still counts as on it
    // px: tiles4/5, Claw's feet on a one-way top are this much narrower a side than his
    // 40 px box (CLAW.EXE's body is 32 px wide, Box2D's sole has bevelled corners). With
    // the whole box he hung on a ladder's top beside a gap as wide as himself (level 1).
    const float kFootInset = 5.0f;
    // Box2D's listener (PhysicsContactListener PreSolve) keeps a one-way contact while the
    // sole is above the platform's centre + 0.45 m: a body that sank into it (a deep step,
    // a teleport, an elevator rising into it) is pushed back on top, not let through
    auto oneWayDeepest = [](float t, float b) {
        return std::max(t + kOneWayCatch, std::min(b, (t + b) * 0.5f + 0.45f * METERS_TO_PIXELS));
    };
    // A body sunk into a solid's top (a crate the level put a few px into the floor):
    // Box2D pushes it out the shortest way - up, when it is in less from the top than
    // from the bottom or either side - so it ends on top instead of falling through
    auto onSolidTop = [](float sl, float st, float sr, float sb, float l, float t, float r, float b) {
        const float pv = sb - t;
        return pv <= b - st && pv <= sr - l && pv <= r - sl;
    };
    const uint16 kTileFlags = CollisionFlag_Solid | CollisionFlag_Ground | CollisionFlag_Death;

    struct PxBox { float l, t, r, b; };

    // index of the lowest set bit (v != 0)
    inline int LowBit(uint32 v)
    {
        int i = 0;
        while (!(v & 1u)) { v >>= 1; ++i; }
        return i;
    }

    PxBox FixtureBox(const b2Fixture* f, const b2Transform& xf)
    {
        b2AABB a;
        f->GetShape()->ComputeAABB(&a, xf, 0);
        return PxBox{ a.lowerBound.x * METERS_TO_PIXELS, a.lowerBound.y * METERS_TO_PIXELS,
                      a.upperBound.x * METERS_TO_PIXELS, a.upperBound.y * METERS_TO_PIXELS };
    }
}

// Finish a climb against the actual one-way ladder cap, not the top of
// the ladder sensor. The cap and the actor's collision shape may have offsets.
bool ClawPhysics::VTryStandOnLadderTop(uint32_t actorId, float ladderTopY)
{
    b2Body* body = FindBox2DBody(actorId);
    if (!body || m_pWorld->IsLocked() || !body->IsActive()) return false;
    const b2Vec2 pos = body->GetPosition();
    const float x = pos.x * METERS_TO_PIXELS;
    const float y = pos.y * METERS_TO_PIXELS;

    // Use current solid shape geometry (not swept broad-phase AABBs or sensors).
    float sole = -FLT_MAX;
    for (b2Fixture* f = body->GetFixtureList(); f; f = f->GetNext())
    {
        if (f->IsSensor() || !(f->GetFilterData().maskBits & CollisionFlag_Ground)) continue;
        sole = std::max(sole, FixtureBox(f, body->GetTransform()).b);
    }
    const auto lite = m_Lite.find(body);
    if (lite != m_Lite.end() && (lite->second.mask & CollisionFlag_Ground))
        sole = std::max(sole, y + lite->second.b);
    if (sole == -FLT_MAX) return false;

    // Caps are placed from level metadata, not necessarily at the sensor edge.
    // Only consider a cap on this ladder, within a tile of its sensor top,
    // and only when the feet have actually reached its surface.
    const float kCapRange = 64.0f;
    const float kAboveCap = 16.0f;
    if (sole > ladderTopY + kCapRange + kOneWayCatch ||
        sole < ladderTopY - kCapRange - kAboveCap) return false;
    struct Query : b2QueryCallback
    {
        std::vector<b2Fixture*> fixtures;
        bool ReportFixture(b2Fixture* f) override
        {
            if (f->GetUserData() == (void*)FixtureType_TopLadderGround)
                fixtures.push_back(f);
            return true;
        }
    } query;
    b2AABB area;
    area.lowerBound = PixelsToMeters(b2Vec2(x - 1.0f, sole - kOneWayCatch - 1.0f));
    area.upperBound = PixelsToMeters(b2Vec2(x + 1.0f, sole + kAboveCap + 1.0f));
    m_pWorld->QueryAABB(&query, area);

    float capY = 0.0f;
    float best = FLT_MAX;
    for (b2Fixture* f : query.fixtures)
    {
        if (!f->GetBody()->IsActive() || f->IsSensor()) continue;
        const PxBox cap = FixtureBox(f, f->GetBody()->GetTransform());
        const float skin = f->GetShape()->m_radius * METERS_TO_PIXELS;
        const float top = cap.t + skin;
        if (x <= cap.l + skin || x >= cap.r - skin) continue;
        if (fabs(top - ladderTopY) > kCapRange) continue;
        if (sole > top + kOneWayCatch || sole < top - kAboveCap) continue;
        const float distance = fabs(top - sole);
        if (distance < best)
        {
            best = distance;
            capY = top;
        }
    }
    if (best == FLT_MAX) return false;

    auto controller = m_Ctrl.find(body);
    // Place the physical sole just above the cap so one-way collision catches
    // it on the next step. Restore the persistent tiles4/5 contact BEFORE
    // gravity can act; Box2D will resolve its real contact on the next step.
    // With Box2D fixtures (box2d, tiles..tiles3) the cap's contact was switched
    // off while he climbed through it, and only a NEW touch switches it on again
    // (BeginContact; b2Contact::Update here does not re-enable it). Polygons
    // touch up to 2 * b2_polygonRadius (1.5 px) apart, so he has to be put
    // farther than that above the cap: the old contact ends and he lands on it.
    // `sole` already holds one radius. Closer, he fell through the whole ladder.
    const float gap = controller != m_Ctrl.end() ? TileGap() : b2_polygonRadius * METERS_TO_PIXELS + 0.5f;
    const float dy = capY - gap - sole;
    body->SetTransform(pos + PixelsToMeters(b2Vec2(0.0f, dy)), body->GetAngle());
    body->SetLinearVelocity(b2Vec2(0.0f, 0.0f));
    body->SetAwake(true);
    if (controller != m_Ctrl.end()) controller->second.top.SetEnabled(true);
    return true;
}

void ClawPhysics::VDumpMap(const char* file)
{
#if defined(__linux__) && !defined(__ANDROID__)
    // "tile TYPE l t r b" (TileWorld::Type), "body TYPE l t r b NAME" (FixtureType), "lift ..."
    FILE* f = fopen(file, "w");
    if (!f) return;
    m_TileWorld.Query(-1000.0f, -1000.0f, 1e6f, 1e6f, [&](const TileWorld::Rect& r) {
        fprintf(f, "tile %d %.1f %.1f %.1f %.1f\n", (int)r.type, r.l, r.t, r.r, r.b);
    });
    for (b2Body* b = m_pWorld->GetBodyList(); b; b = b->GetNext())
    {
        Actor* a = static_cast<Actor*>(b->GetUserData());
        for (b2Fixture* x = b->GetFixtureList(); x; x = x->GetNext())
        {
            const PxBox q = FixtureBox(x, b->GetTransform());
            fprintf(f, "body %d %.1f %.1f %.1f %.1f %s\n", (int)reinterpret_cast<intptr_t>(x->GetUserData()),
                    q.l, q.t, q.r, q.b, a ? a->GetName().c_str() : "-");
        }
        // "lift x y left right up down": how far it goes from where it is now
        if (auto k = a ? MakeStrongPtr(a->GetComponent<KinematicComponent>()) : nullptr)
        {
            const Point at = a->GetPositionComponent()->GetPosition(), v = k->GetSpeed();
            const Point lo = k->GetMinPosition(), hi = k->GetMaxPosition();
            const bool x = fabs(v.x) > 0.01, y = fabs(v.y) > 0.01;
            fprintf(f, "lift %.1f %.1f %.1f %.1f %.1f %.1f\n", at.x, at.y, x ? lo.x - at.x : 0.0, x ? hi.x - at.x : 0.0,
                    y ? lo.y - at.y : 0.0, y ? hi.y - at.y : 0.0);
        }
    }
    fclose(f);
#else
    (void)file;
#endif
}

void ClawPhysics::RefreshLiteLists()
{
    m_LiteCats = m_LiteCatsAll = m_LiteMasks = m_LiteMasksAll = 0;
    for (std::vector<LitePeer>& v : m_LiteBits) v.clear();
    for (auto& lp : m_Lite)
    {
#if defined(RECLAW_PAUSE_FAR_MORE)
        // (switched off far from the screen: nothing meets them)
        if (!lp.first->IsActive()) continue;
#endif
        const LiteShape& L = lp.second;
        m_LiteCatsAll |= L.category;
        m_LiteMasksAll |= L.mask;
        if (!L.parts) { m_LiteCats |= L.category; m_LiteMasks |= L.mask; }
        const float x = lp.first->GetPosition().x * METERS_TO_PIXELS;
        for (uint32 bits = L.category; bits; bits &= bits - 1)
            m_LiteBits[LowBit(bits)].push_back(LitePeer{ lp.first, &lp.second, x + L.l, x + L.r });
    }
    // (by left edge: a body looks only through the ones near it)
    m_LitePeerWidth = 0.0f;
    for (std::vector<LitePeer>& v : m_LiteBits)
    {
        std::sort(v.begin(), v.end(), [](const LitePeer& a, const LitePeer& b) { return a.l != b.l ? a.l < b.l : CreatedBefore(a.pBody, b.pBody); });
        for (const LitePeer& p : v) m_LitePeerWidth = std::max(m_LitePeerWidth, p.r - p.l);
    }
}

void ClawPhysics::ResolveTiles()
{
    if (m_UseLite3)
    {
        RefreshLiteLists();
        // tiles3: crates stand on crates - the lower ones settle first
        // (ties: the order of the list, as a stable sort; no allocation)
        for (uint32_t i = 0; i < (uint32_t)m_TileBodies.size(); ++i) m_TileBodies[i].order = i;
        std::sort(m_TileBodies.begin(), m_TileBodies.end(), [](const TileBodyStart& a, const TileBodyStart& b) {
            return a.position.y != b.position.y ? a.position.y > b.position.y : a.order < b.order;
        });
        // bodies with sensors made from their own fixtures
        m_ConvBodies.clear();
        for (uint32_t ci : m_Converted) m_ConvBodies.push_back(m_Attached[ci].pBody);
        std::sort(m_ConvBodies.begin(), m_ConvBodies.end());
    }
    for (const TileBodyStart& start : m_TileBodies)
    {
        // (bodies are only destroyed after this, in ProcessPendingChanges)
        if (!start.pBody->IsActive())
        {
            auto it = m_TileContacts.find(start.actorId);
            if (it != m_TileContacts.end() && it->second != 0)
            {
                UpdateTileContacts(start.actorId, start.pBody, 0);
            }
            continue;
        }
        ResolveTileBody(start.actorId, start.pBody, start.position);
    }
    m_TileBodies.clear();
}

void ClawPhysics::ResolveTileBody(uint32_t actorId, b2Body* pBody, const b2Vec2& startPosition)
{
    const float gap = TileGap();
    const float eps = 0.01f;

    // The box that tiles stop: all solid fixtures that collide with tiles.
    PxBox box{ FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX };
    uint16 mask = 0;
    LiteShape* pLite = NULL;
    if (!m_Lite.empty())
    {
        auto it = m_Lite.find(pBody);
        if (it != m_Lite.end()) pLite = &it->second;
    }
    b2Vec2 start = startPosition;
#if defined(RECLAW_NO_BOX2D)
    // A body that stood still last step and finds everything as it was then: the
    // same result, without looking for what it stands on again. Gravity pulls it
    // down every step before the floor stops it, so standing bodies never sleep.
    const bool canRest = m_RestCheck != 0 && m_UseLite5 && pLite && !pLite->parts && !pBody->GetFixtureList() &&
                         !std::binary_search(m_ConvBodies.begin(), m_ConvBodies.end(), pBody);
    const b2Vec2 restEnd = pBody->GetPosition(), restSpeed = pBody->GetLinearVelocity();
    const uint32_t restPlatform = pLite ? pLite->platformId : 0;
    bool restBlocked = false, restExpected = false;
    auto same = [](const b2Vec2& a, const b2Vec2& b) { return a.x == b.x && a.y == b.y; };
    if (canRest)
    {
        const RestMemo& m = pLite->rest[m_RestSlot];
        if (m.version == m_pWorld->GetFixtureVersion())
        {
            b2Body* pPlatform = restPlatform ? FindBox2DBody(restPlatform) : NULL;
            if ((!pPlatform || same(pPlatform->GetPosition(), pLite->platformStart)) &&
                RestInput(pBody, *pLite, startPosition, restEnd, restSpeed, restPlatform) == m.in)
            {
                ++m_RestHits;
                if (m_RestCheck != 2)
                {
                    if (m.blocked)
                    {
                        pBody->SetTransform(startPosition, pBody->GetAngle());
                        pBody->SetLinearVelocity(m.outSpeed);
                    }
                    pLite->platformId = m.platformAfter;
                    UpdateTileContacts(actorId, pBody, m.contacts);
                    return;
                }
                restExpected = true;
            }
        }
        if (!restExpected) ++m_RestMisses;
    }
#endif
    ControllerLite* pCtrl = NULL;
    if (pLite && pLite->parts)
    {
        // tiles4 (Claw): the box of his solid parts that meet tiles now (ducking: fewer)
        auto c = m_Ctrl.find(pBody);
        if (c != m_Ctrl.end()) pCtrl = &c->second;
        float l = FLT_MAX, t = FLT_MAX, r = -FLT_MAX, b = -FLT_MAX;
        uint32_t m = 0;
        for (uint32_t ci : m_Converted)
        {
            const AttachedSensor& a = m_Attached[ci];
            if (a.removed || a.pBody != pBody || !a.solid || !(a.mask & kTileFlags)) continue;
            const float al = a.circle ? a.l - a.r : a.l - 0.75f, at = a.circle ? a.t - a.r : a.t - 0.75f;
            const float ar = a.circle ? a.l + a.r : a.r + 0.75f, ab = a.circle ? a.t + a.r : a.b + 0.75f;
            l = std::min(l, al); t = std::min(t, at); r = std::max(r, ar); b = std::max(b, ab);
            m |= a.mask;
        }
        if (l <= r) { pLite->l = l; pLite->t = t; pLite->r = r; pLite->b = b; }
        pLite->mask = m;
    }
    if (pLite)
    {
        // carried by the platform it stood on: as far as the platform went
        if (pLite->platformId)
        {
            if (b2Body* pPlatform = FindBox2DBody(pLite->platformId))
            {
                b2Vec2 moved = pPlatform->GetPosition() - pLite->platformStart;
                // (Claw walking on an elevator: friction 0, his own speed carries him sideways)
                if (pCtrl && pCtrl->moving.GetFriction() < 50.0f && pPlatform->GetType() == b2_kinematicBody) moved.x = 0.0f;
                if (moved.x != 0.0f && LuaLevel::IsLoaded())
                {
                    // (no further than a wall: a script's platform going into one carried him inside it.
                    // Not on the game's own levels: 1-2 px there break the recorded routes)
                    const float way = moved.x * METERS_TO_PIXELS;
                    const float l = start.x * METERS_TO_PIXELS + pLite->l, r = start.x * METERS_TO_PIXELS + pLite->r;
                    const float t = (start.y + moved.y) * METERS_TO_PIXELS + pLite->t, b = (start.y + moved.y) * METERS_TO_PIXELS + pLite->b;
                    float to = way;
                    m_TileWorld.Query(std::min(l, l + way) - 1, t, std::max(r, r + way) + 1, b, [&](const TileWorld::Rect& rc) {
                        if (!(rc.category & pLite->mask) || rc.type == TileWorld::Ground) return;
                        if (rc.t >= b - eps || rc.b <= t + eps || onSolidTop(l, t, r, b, rc.l, rc.t, rc.r, rc.b)) return;
                        if (way > 0 && rc.l >= r - eps) to = std::max(0.0f, std::min(to, rc.l - gap - r));
                        else if (way < 0 && rc.r <= l + eps) to = std::min(0.0f, std::max(to, rc.r + gap - l));
                    });
                    if (to != way) moved.x = to / METERS_TO_PIXELS;
                }
                if (moved.x != 0.0f || moved.y != 0.0f)
                {
                    start += moved;
                    pBody->SetTransform(pBody->GetPosition() + moved, pBody->GetAngle());
                }
            }
        }
        const b2Vec2 p = pBody->GetPosition();
        box = PxBox{ p.x * METERS_TO_PIXELS + pLite->l, p.y * METERS_TO_PIXELS + pLite->t,
                     p.x * METERS_TO_PIXELS + pLite->r, p.y * METERS_TO_PIXELS + pLite->b };
        mask = (uint16)(pLite->mask & kTileFlags);
    }
    for (b2Fixture* f = pLite ? NULL : pBody->GetFixtureList(); f; f = f->GetNext())
    {
        if (f->IsSensor()) continue;
        const uint16 m = f->GetFilterData().maskBits & kTileFlags;
        if (!m) continue;
        const PxBox fb = FixtureBox(f, pBody->GetTransform());
        box.l = std::min(box.l, fb.l); box.t = std::min(box.t, fb.t);
        box.r = std::max(box.r, fb.r); box.b = std::max(box.b, fb.b);
        mask |= m;
    }

    const b2Vec2 endPosition = pBody->GetPosition();
    const float dx = (endPosition.x - start.x) * METERS_TO_PIXELS;
    const float dy = (endPosition.y - start.y) * METERS_TO_PIXELS;

    // tiles2: the platforms (Box2D's still and moving bodies) a body without
    // fixtures meets - its filter against theirs, as Box2D would
    std::vector<PlatRect>& plats = m_PlatScratch;
    plats.clear();
    PxBox platsArea{ 0.0f, 0.0f, 0.0f, 0.0f };      // (the area plats was last filled for)
    bool platsFilled = false;
    auto findPlatforms = [&](float l, float t, float r, float b) {
        plats.clear();
        platsArea = PxBox{ l, t, r, b };
        platsFilled = true;
        if (!pLite) return;
        struct Q : b2QueryCallback
        {
            std::vector<b2Fixture*>* pFound;
            bool ReportFixture(b2Fixture* f) override { pFound->push_back(f); return true; }
        } q;
        m_PlatFound.clear();
        q.pFound = &m_PlatFound;
        b2AABB a;
        a.lowerBound = PixelsToMeters(b2Vec2(l, t));
        a.upperBound = PixelsToMeters(b2Vec2(r, b));
        m_pWorld->QueryAABB(&q, a);
        for (b2Fixture* pf : m_PlatFound)
        {
            b2Body* pb = pf->GetBody();
            if (pf->IsSensor() || pb->GetType() == b2_dynamicBody || !pb->IsActive()) continue;
            const b2Filter& fl = pf->GetFilterData();
            if (!(fl.categoryBits & pLite->mask) || !(fl.maskBits & pLite->category)) continue;
            const PxBox fb = FixtureBox(pf, pb->GetTransform());
            const float skin = pf->GetShape()->m_radius * METERS_TO_PIXELS;
            const int type = (int)reinterpret_cast<intptr_t>(pf->GetUserData());
            Actor* pa = static_cast<Actor*>(pb->GetUserData());
            if (pCtrl && type == FixtureType_TopLadderGround && !pCtrl->top.IsEnabled()) continue;   // (climbing through it)
            // (an elevator moved this step: where it was, for catching what falls on it)
            const float pdy = pb->GetType() == b2_kinematicBody ? pb->GetLinearVelocity().y * m_StepSec * METERS_TO_PIXELS : 0.0f;
            plats.push_back(PlatRect{ fb.l + skin, fb.t + skin, fb.r - skin, fb.b - skin,
                                      type == FixtureType_Ground || type == FixtureType_TopLadderGround, pa ? pa->GetGUID() : 0u, pf, (uint8_t)type, pdy });
        }
        if (m_UseLite3 && (pLite->mask & m_LiteCatsAll) && (pLite->category & m_LiteMasksAll))
        {
            // tiles3: the other bodies without fixtures it meets (crate on crate, keg on crate)
            // - through the lists by category bit (each body once: under its lowest bit it meets)
            const uint32 meet = pLite->mask & m_LiteCatsAll;
            // (left edges from where they were at the start of the step; they move little in one)
            const float kSlack = 64.0f;
            for (uint32 bits = meet; bits; bits &= bits - 1)
            {
            const std::vector<LitePeer>& bucket = m_LiteBits[LowBit(bits)];
            auto first = std::lower_bound(bucket.begin(), bucket.end(), l - m_LitePeerWidth - kSlack,
                                          [](const LitePeer& p, float v) { return p.l < v; });
            for (auto it = first; it != bucket.end() && it->l <= r + kSlack; ++it)
            {
                const LitePeer& lp = *it;
                b2Body* pb = lp.pBody;
                const LiteShape& L = *lp.pLite;
                if (LowBit(L.category & meet) != LowBit(bits)) continue;
                if (pb == pBody || !pb->IsActive()) continue;
                if (!(L.category & pLite->mask) || !(L.mask & pLite->category)) continue;
                const b2Vec2 op = pb->GetPosition();
                const float ol = op.x * METERS_TO_PIXELS + L.l + 0.75f, ot = op.y * METERS_TO_PIXELS + L.t + 0.75f;
                const float orr = op.x * METERS_TO_PIXELS + L.r - 0.75f, ob = op.y * METERS_TO_PIXELS + L.b - 0.75f;
                if (orr < l || ol > r || ob < t || ot > b) continue;
                Actor* pa = static_cast<Actor*>(pb->GetUserData());
                plats.push_back(PlatRect{ ol, ot, orr, ob, false, pa ? pa->GetGUID() : 0u, NULL, L.type, 0.0f });
            }
            }
        }
    };

    if ((mask || pLite) && (dx != 0.0f || dy != 0.0f))
    {
        // the box where the body was
        const PxBox s{ box.l - dx, box.t - dy, box.r - dx, box.b - dy };
        findPlatforms(std::min(s.l, s.l + dx) - 2, std::min(s.t, s.t + dy) - 2, std::max(s.r, s.r + dx) + 2, std::max(s.b, s.b + dy) + 2);

        float mx = dx;
        if (dx != 0.0f)
        {
            m_TileWorld.Query(std::min(s.l, s.l + dx) - 1, s.t, std::max(s.r, s.r + dx) + 1, s.b, [&](const TileWorld::Rect& rc) {
                if (!(rc.category & mask) || rc.type == TileWorld::Ground) return;
                if (rc.t >= s.b - eps || rc.b <= s.t + eps) return;          // not beside it
                if (onSolidTop(s.l, s.t, s.r, s.b, rc.l, rc.t, rc.r, rc.b)) return;   // (under it)
                if (dx > 0 && rc.l >= s.r - eps) mx = std::min(mx, rc.l - gap - s.r);
                else if (dx < 0 && rc.r <= s.l + eps) mx = std::max(mx, rc.r + gap - s.l);
            });
            for (const PlatRect& rc : plats)
            {
                if (rc.oneWay || rc.t >= s.b - eps || rc.b <= s.t + eps) continue;
                if (onSolidTop(s.l, s.t, s.r, s.b, rc.l, rc.t, rc.r, rc.b)) continue;
                if (dx > 0 && rc.l >= s.r - eps) mx = std::min(mx, rc.l - gap - s.r);
                else if (dx < 0 && rc.r <= s.l + eps) mx = std::max(mx, rc.r + gap - s.l);
            }
            if (dx > 0) mx = std::max(mx, 0.0f); else mx = std::min(mx, 0.0f);
        }

        const float nl = s.l + mx, nr = s.r + mx;
        float my = dy;
        float lift = 0.0f;      // (sunk into what it lands on: Box2D pushes it back on top)
        // CLAW.EXE: Claw lands on a one-way top only from above it (a teleport that
        // puts his feet 12 px into the L14 elevator lets him fall through); the deep
        // catch is kept for the other bodies (crates the level puts into platforms)
        const float foot = pCtrl ? kFootInset : 0.0f;
        auto oneWayDeepestFor = [&](float t, float b) { return pCtrl ? t + kOneWayCatch : oneWayDeepest(t, b); };
        if (dy != 0.0f)
        {
            m_TileWorld.Query(nl - 1, std::min(s.t, s.t + dy), nr + 1, std::max(s.b, s.b + dy), [&](const TileWorld::Rect& rc) {
                if (!(rc.category & mask)) return;
                const float in = rc.type == TileWorld::Ground ? foot : 0.0f;
                if (rc.l >= nr - in - eps || rc.r <= nl + in + eps) return;  // not above / below it
                if (dy > 0)
                {
                    const float deepest = rc.type == TileWorld::Ground ? oneWayDeepestFor(rc.t, rc.b) : rc.t + eps;
                    if (s.b <= deepest || (rc.type != TileWorld::Ground && onSolidTop(nl, s.t, nr, s.b, rc.l, rc.t, rc.r, rc.b)))
                    {
                        my = std::min(my, rc.t - gap - s.b);
                        if (onSolidTop(nl, s.t, nr, s.b, rc.l, rc.t, rc.r, rc.b)) lift = std::min(lift, rc.t - gap - s.b);
                    }
                }
                else if (rc.type != TileWorld::Ground && rc.b <= s.t + eps)
                {
                    my = std::max(my, rc.b + gap - s.t);
                }
            });
            for (const PlatRect& rc : plats)
            {
                const float in = rc.oneWay ? foot : 0.0f;
                if (rc.dy != 0.0f || rc.l >= nr - in - eps || rc.r <= nl + in + eps) continue;
                if (dy > 0)
                {
                    const float deepest = rc.oneWay ? oneWayDeepestFor(rc.t, rc.b) : rc.t + eps;
                    if (s.b <= deepest || (!rc.oneWay && onSolidTop(nl, s.t, nr, s.b, rc.l, rc.t, rc.r, rc.b)))
                    {
                        my = std::min(my, rc.t - gap - s.b);
                        // (not on another crate: they settle)
                        if (rc.pFixture && onSolidTop(nl, s.t, nr, s.b, rc.l, rc.t, rc.r, rc.b)) lift = std::min(lift, rc.t - gap - s.b);
                    }
                }
                else if (!rc.oneWay && rc.b <= s.t + eps)
                {
                    my = std::max(my, rc.b + gap - s.t);
                }
            }
            if (dy > 0) my = std::max(my, 0.0f); else my = std::min(my, 0.0f);
            // (pushed out as Box2D does, but only a body sunk in a few px: one the level put
            // deep in a platform stays where it was put - Box2D shoves it out sideways and
            // lets it fall, the original game draws it where the level has it)
            // (when up is its shortest way out of it - one put across a seam, in deeper than
            // it overlaps a tile sideways, stays where it was put: Box2D shoves it aside and
            // lets it fall - at most 0.2 m a step, as Box2D's position correction)
            if (dy > 0 && lift < -0.5f) my = std::max(lift, -0.2f * METERS_TO_PIXELS);
            for (const PlatRect& rc : plats)
            {
                const float in = rc.oneWay ? foot : 0.0f;
                if (rc.dy == 0.0f || rc.l >= nr - in - eps || rc.r <= nl + in + eps) continue;
                // an elevator that moved this step: by where its top was at the start of
                // the step - one going up into a falling body (or past a rising one)
                // still catches it and lifts it, as Box2D's contact does
                const float deepest0 = rc.oneWay ? oneWayDeepestFor(rc.t - rc.dy, rc.b - rc.dy) : rc.t - rc.dy + eps;
                const float deepest1 = rc.oneWay ? oneWayDeepestFor(rc.t, rc.b) : rc.t + eps;
                // (or by where it is now: a body it carried came along with it)
                if (s.b <= deepest0 || (dy > 0 && s.b <= deepest1))
                {
                    if (rc.t - gap - s.b < my) my = rc.t - gap - s.b;
                }
                else if (dy < 0 && !rc.oneWay && rc.b <= s.t + eps)
                {
                    my = std::max(my, rc.b + gap - s.t);
                }
            }
        }

        const bool blockedX = fabs(mx - dx) > 1e-4f;
        const bool blockedY = fabs(my - dy) > 1e-4f;
        if (blockedX || blockedY)
        {
#if defined(RECLAW_NO_BOX2D)
            restBlocked = true;
#endif
            // resting: exactly where it was (no drift, VSyncVisibleScene
            // sees no movement)
            if (fabs(mx) < 0.02f) mx = 0.0f;
            if (fabs(my) < 0.02f) my = 0.0f;
            const b2Vec2 p(start.x + mx / METERS_TO_PIXELS, start.y + my / METERS_TO_PIXELS);
            pBody->SetTransform(mx == 0.0f && my == 0.0f ? start : p, pBody->GetAngle());
            b2Vec2 v = pBody->GetLinearVelocity();
            if (m_UseLite3 && pLite && !pLite->parts)
            {
                // tiles3: Box2D's bounce (restitution, from 1 m/s) and the
                // floor's friction (tiles 0.18, mixed as Box2D: sqrt)
                const float e = pLite->restitution;
                const float mu = sqrtf(pLite->friction * 0.18f);
                if (blockedX) v.x = (e > 0.0f && fabs(v.x) > b2_velocityThreshold) ? -e * v.x : 0.0f;
                if (blockedY)
                {
                    const float vy = (e > 0.0f && fabs(v.y) > b2_velocityThreshold) ? -e * v.y : 0.0f;
                    const float dv = fabs(vy - v.y);
                    if (mu > 0.0f) v.x = v.x > 0 ? std::max(0.0f, v.x - mu * dv) : std::min(0.0f, v.x + mu * dv);
                    v.y = vy;
                }
            }
            else
            {
                if (blockedX) v.x = 0.0f;
                if (blockedY) v.y = 0.0f;
            }
            pBody->SetLinearVelocity(v);
        }
    }

    // What the body touches now
    uint8_t now = 0;
    const b2Transform& xf = pBody->GetTransform();
    const b2Vec2 shift = start - pBody->GetPosition();
    for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext())
    {
        const uint16 m = f->GetFilterData().maskBits & kTileFlags;
        if (!m) continue;
        const intptr_t type = reinterpret_cast<intptr_t>(f->GetUserData());
        PxBox fb = FixtureBox(f, xf);
        if (type == FixtureType_Projectile)
        {
            // where it went this step (a fast sensor could skip a thin tile)
            fb.l = std::min(fb.l, fb.l + shift.x * METERS_TO_PIXELS); fb.r = std::max(fb.r, fb.r + shift.x * METERS_TO_PIXELS);
            fb.t = std::min(fb.t, fb.t + shift.y * METERS_TO_PIXELS); fb.b = std::max(fb.b, fb.b + shift.y * METERS_TO_PIXELS);
        }
        m_TileWorld.Query(fb.l - kTouch, fb.t - kTouch, fb.r + kTouch, fb.b + kTouch, [&](const TileWorld::Rect& rc) {
            if (!(rc.category & m)) return;
            if (type == FixtureType_FootSensor && rc.type != TileWorld::Ground) now |= TileContact_Foot;
            if (type == FixtureType_Projectile) now |= TileContact_Projectile;
            if (rc.type == TileWorld::Death) now |= TileContact_Death;
        });
    }
    if (m_UseLite3 && std::binary_search(m_ConvBodies.begin(), m_ConvBodies.end(), pBody))
    {
        // tiles3: projectile sensors kept outside Box2D, where they went this step
        const b2Vec2 p = pBody->GetPosition();
        for (uint32_t ci : m_Converted)
        {
            const AttachedSensor& a = m_Attached[ci];
            if (a.removed || a.pBody != pBody) continue;
            const uint16 m = (uint16)(a.mask & kTileFlags);
            if (!m) continue;
            if (a.part)
            {
                // tiles4, Claw's fixtures: the foot sensor on a solid / death tile, any of them on a death tile
                const float x = p.x * METERS_TO_PIXELS, y = p.y * METERS_TO_PIXELS;
                const PxBox fb = a.circle ? PxBox{ x + a.l - a.r, y + a.t - a.r, x + a.l + a.r, y + a.t + a.r }
                                          : PxBox{ x + a.l - 0.75f, y + a.t - 0.75f, x + a.r + 0.75f, y + a.b + 0.75f };
                m_TileWorld.Query(fb.l - kTouch, fb.t - kTouch, fb.r + kTouch, fb.b + kTouch, [&](const TileWorld::Rect& rc) {
                    if (!(rc.category & m)) return;
                    if (a.type == FixtureType_FootSensor && rc.type != TileWorld::Ground) now |= TileContact_Foot;
                    if (rc.type == TileWorld::Death) now |= TileContact_Death;
                });
                continue;
            }
            if (a.type != FixtureType_Projectile) continue;
            const float x = p.x * METERS_TO_PIXELS, y = p.y * METERS_TO_PIXELS;
            PxBox fb = a.circle ? PxBox{ x + a.l - a.r, y + a.t - a.r, x + a.l + a.r, y + a.t + a.r }
                                : PxBox{ x + a.l - 0.75f, y + a.t - 0.75f, x + a.r + 0.75f, y + a.b + 0.75f };
            fb.l = std::min(fb.l, fb.l + shift.x * METERS_TO_PIXELS); fb.r = std::max(fb.r, fb.r + shift.x * METERS_TO_PIXELS);
            fb.t = std::min(fb.t, fb.t + shift.y * METERS_TO_PIXELS); fb.b = std::max(fb.b, fb.b + shift.y * METERS_TO_PIXELS);
            m_TileWorld.Query(fb.l - kTouch, fb.t - kTouch, fb.r + kTouch, fb.b + kTouch, [&](const TileWorld::Rect& rc) {
                if (rc.category & m) now |= TileContact_Projectile;
            });
        }
    }
    if (pLite)
    {
        // no fixtures: its box meets the death tiles, and stands on a platform or not
        const b2Vec2 p = pBody->GetPosition();
        const PxBox nb{ p.x * METERS_TO_PIXELS + pLite->l, p.y * METERS_TO_PIXELS + pLite->t,
                        p.x * METERS_TO_PIXELS + pLite->r, p.y * METERS_TO_PIXELS + pLite->b };
        if (pLite->mask & CollisionFlag_Death)
        {
            m_TileWorld.Query(nb.l - kTouch, nb.t - kTouch, nb.r + kTouch, nb.b + kTouch, [&](const TileWorld::Rect& rc) {
                if (rc.type == TileWorld::Death) now |= TileContact_Death;
            });
        }
        if (pLite->type == FixtureType_Projectile)
        {
            // tiles3: dynamite on a tile (Box2D: the projectile branch, static body)
            const uint16 m = (uint16)(pLite->mask & kTileFlags);
            m_TileWorld.Query(nb.l - kTouch, nb.t - kTouch, nb.r + kTouch, nb.b + kTouch, [&](const TileWorld::Rect& rc) {
                if (rc.category & m) now |= TileContact_Projectile;
            });
        }
        pLite->platformId = 0;
        if (pCtrl)
        {
            // His 40 px box is what a solid tile stops, but the foot sensor is ~3 px
            // narrower a side: with only the box's edge on a solid top he hung there,
            // neither falling nor on the ground (level 2, x 11084..11086). What holds
            // his box is ground too.
            m_TileWorld.Query(nb.l, nb.b - kTouch, nb.r, nb.b + gap + kTouch, [&](const TileWorld::Rect& rc) {
                if (!(rc.category & pLite->mask) || rc.type == TileWorld::Ground || rc.type == TileWorld::Death) return;
                if (rc.l >= nb.r - eps || rc.r <= nb.l + eps) return;            // (beside it: a wall)
                if (fabs(rc.t - gap - nb.b) <= kTouch) now |= TileContact_Foot;
            });
            // tiles4, Claw: every platform he stands on (Box2D: its contact with
            // his lowest fixture), and the ladder top he climbs through
            std::vector<b2Fixture*>& ground = m_GroundScratch;
            ground.clear();
            if (pBody->GetLinearVelocity().y > -2.0f || !pCtrl->top.IsEnabled())
            {
                const bool through = !pCtrl->top.IsEnabled();
                if (through) pCtrl->top.SetEnabled(true);           // (findPlatforms: the ladder tops too)
                findPlatforms(nb.l - 1, through ? nb.t : nb.b - kOneWayCatch, nb.r + 1, nb.b + kTouch + 1);
                bool onTop = false;
                for (const PlatRect& rc : plats)
                {
                    if (!rc.pFixture || rc.l >= nb.r - eps || rc.r <= nb.l + eps) continue;
                    if (through && rc.type == FixtureType_TopLadderGround)
                    {
                        // climbing through it: kept until he is off it (Box2D: the disabled contact)
                        if (nb.b >= rc.t - gap - kTouch && nb.t <= rc.b + kTouch)
                        {
                            onTop = true;
                            if (std::find(pCtrl->ground.begin(), pCtrl->ground.end(), rc.pFixture) != pCtrl->ground.end())
                                ground.push_back(rc.pFixture);
                        }
                        continue;
                    }
                    if (pBody->GetLinearVelocity().y <= -2.0f) continue;
                    if (rc.oneWay && (rc.l >= nb.r - kFootInset - eps || rc.r <= nb.l + kFootInset + eps)) continue;
                    if (nb.b >= rc.t - gap - kTouch && nb.b <= rc.t + kOneWayCatch)
                    {
                        ground.push_back(rc.pFixture);
                        if (!pLite->platformId) pLite->platformId = rc.actorId;
                    }
                }
                if (through && onTop) pCtrl->top.SetEnabled(false);
            }
            UpdateControllerGround(pBody, *pCtrl, ground);
        }
        else if (pBody->GetLinearVelocity().y > -2.0f)
        {
            auto stoodOn = [&](const PlatRect& rc) {
                return rc.l < nb.r - eps && rc.r > nb.l + eps && nb.b >= rc.t - gap - kTouch && nb.b <= rc.t + kOneWayCatch;
            };
            // The platforms found for its move are used again when that area
            // holds this one (nothing but this body has moved since). With two or
            // more under it the order decides which one carries it: looked up anew.
            const PxBox need{ nb.l - 1, nb.b - kOneWayCatch, nb.r + 1, nb.b + kTouch + 1 };
            if (!platsFilled || need.l < platsArea.l || need.t < platsArea.t || need.r > platsArea.r || need.b > platsArea.b ||
                std::count_if(plats.begin(), plats.end(), stoodOn) > 1)
            {
                findPlatforms(need.l, need.t, need.r, need.b);
            }
            for (const PlatRect& rc : plats)
            {
                if (stoodOn(rc))
                {
                    now |= TileContact_Platform;
                    pLite->platformId = rc.actorId;
                    break;
                }
            }
        }
    }
    if ((mask & CollisionFlag_Ground) && pBody->GetLinearVelocity().y > -2.0f)
    {
        // (where the box is now, after the tiles stopped it)
        const float cx = (pBody->GetPosition().x - endPosition.x) * METERS_TO_PIXELS;
        const float cy = (pBody->GetPosition().y - endPosition.y) * METERS_TO_PIXELS;
        const PxBox nb{ box.l + cx, box.t + cy, box.r + cx, box.b + cy };
        m_TileWorld.Query(nb.l, nb.b - kOneWayCatch, nb.r, nb.b + kTouch, [&](const TileWorld::Rect& rc) {
            if (rc.type != TileWorld::Ground) return;
            const float in = pCtrl ? kFootInset : 0.0f;
            if (rc.l >= nb.r - in - eps || rc.r <= nb.l + in + eps) return;
            if (nb.b >= rc.t - gap - kTouch && nb.b <= rc.t + kOneWayCatch) now |= TileContact_OneWay;
        });
    }

#if defined(RECLAW_NO_BOX2D)
    if (canRest)
    {
        RestMemo& m = pLite->rest[m_RestSlot];
        const b2Vec2 p = pBody->GetPosition(), v = pBody->GetLinearVelocity();
        if (restExpected && (!same(p, startPosition) || !same(v, m.outSpeed) || m.blocked != restBlocked ||
                             m.contacts != now || m.platformAfter != pLite->platformId))
        {
            // (tester, RECLAW_REST=2)
            Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
            if (++m_RestWrong <= 20)
                LOG_ERROR("Rest memo wrong: " + (pActor ? pActor->GetName() : std::string("?")) + " step " + ToStr(g_ReclawPhysicsStep) +
                          " contacts " + ToStr((int)m.contacts) + " / " + ToStr((int)now));
        }
        m.version = 0;
        // (only what stayed exactly where it was, not carried by a platform)
        if (same(p, startPosition) && same(start, startPosition))
        {
            m.in = RestInput(pBody, *pLite, startPosition, restEnd, restSpeed, restPlatform);
            if (m.in)
            {
                m.version = m_pWorld->GetFixtureVersion();
                m.outSpeed = v; m.blocked = restBlocked;
                m.platformAfter = pLite->platformId;
                m.contacts = now;
            }
        }
    }
#endif
    UpdateTileContacts(actorId, pBody, now);
}

#if defined(RECLAW_NO_BOX2D)
uint64_t ClawPhysics::RestInput(b2Body* pBody, const LiteShape& L, const b2Vec2& start, const b2Vec2& end, const b2Vec2& speed, uint32_t platform) const
{
    // all that ResolveTileBody looks at for a body that ends where it started, and a bit more
    const float margin = 4.0f;
    const float l = std::min(start.x, end.x) * METERS_TO_PIXELS + L.l - margin, r = std::max(start.x, end.x) * METERS_TO_PIXELS + L.r + margin;
    const float t = std::min(start.y, end.y) * METERS_TO_PIXELS + L.t - margin, b = std::max(start.y, end.y) * METERS_TO_PIXELS + L.b + margin;
    b2AABB area;
    area.lowerBound = PixelsToMeters(b2Vec2(l, t));
    area.upperBound = PixelsToMeters(b2Vec2(r, b));
    if (m_pWorld->AnyMovingIn(area)) return 0;

    uint64_t h = 1469598103934665603ull;
    auto add = [&h](uint32_t v) { h = (h ^ v) * 1099511628211ull; h ^= h >> 32; };
    auto addf = [&add](float f) { uint32_t v; memcpy(&v, &f, 4); add(v); };
    addf(start.x); addf(start.y); addf(end.x); addf(end.y); addf(speed.x); addf(speed.y); add(platform);
    addf(L.l); addf(L.t); addf(L.r); addf(L.b);
    add(L.category); add(L.mask); add(L.type); addf(L.restitution); addf(L.friction);
    add((uint32_t)m_TileWorld.Count());
    if ((L.mask & m_LiteCatsAll) && (L.category & m_LiteMasksAll))
    {
        // the bodies without fixtures it meets, as in findPlatforms
        const uint32 meet = L.mask & m_LiteCatsAll;
        const float kSlack = 64.0f;
        for (uint32 bits = meet; bits; bits &= bits - 1)
        {
            const std::vector<LitePeer>& bucket = m_LiteBits[LowBit(bits)];
            auto it = std::lower_bound(bucket.begin(), bucket.end(), l - m_LitePeerWidth - kSlack,
                                       [](const LitePeer& p, float v) { return p.l < v; });
            for (; it != bucket.end() && it->l <= r + kSlack; ++it)
            {
                const LiteShape& O = *it->pLite;
                if (LowBit(O.category & meet) != LowBit(bits)) continue;
                if (it->pBody == pBody || !it->pBody->IsActive()) continue;
                if (!(O.category & L.mask) || !(O.mask & L.category)) continue;
                const b2Vec2 op = it->pBody->GetPosition();
                if (op.x * METERS_TO_PIXELS + O.r < l || op.x * METERS_TO_PIXELS + O.l > r ||
                    op.y * METERS_TO_PIXELS + O.b < t || op.y * METERS_TO_PIXELS + O.t > b) continue;
                add(it->pBody->m_createdSeq); addf(op.x); addf(op.y);
                addf(O.l); addf(O.t); addf(O.r); addf(O.b); add(O.type);
            }
        }
    }
    return h ? h : 1;
}
#endif

void ClawPhysics::UpdateTileContacts(uint32_t actorId, b2Body* pBody, uint8_t now)
{
    uint8_t old = 0;
    auto it = m_TileContacts.find(actorId);
    if (it != m_TileContacts.end()) old = it->second;
    if (old == now) return;
    // (the callbacks can remove the actor and with it this entry)
    if (now) m_TileContacts[actorId] = now; else if (it != m_TileContacts.end()) m_TileContacts.erase(it);

    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor) return;
    shared_ptr<PhysicsComponent> pPhysics = pActor->GetPhysicsComponent();
    const uint8_t changed = old ^ now;
    if (pPhysics)
    {
        for (uint8_t bit : { (uint8_t)TileContact_Foot, (uint8_t)TileContact_OneWay, (uint8_t)TileContact_Platform })
        {
            if (!(changed & bit)) continue;
            if (now & bit) pPhysics->OnBeginFootContact();
            else pPhysics->OnEndFootContact();
        }
    }
    if ((now & TileContact_Projectile) && !(old & TileContact_Projectile))
    {
        if (shared_ptr<ProjectileAIComponent> pProjectile = GetProjectileAIComponentFromB2Body(pBody))
        {
            pProjectile->OnCollidedWithSolidTile();
        }
    }
    if ((now & TileContact_Death) && !(old & TileContact_Death))
    {
        if (shared_ptr<HealthComponent> pHealth = MakeStrongPtr(pActor->GetComponent<HealthComponent>(HealthComponent::g_Name)))
        {
            pHealth->AddHealth(-1 * (pHealth->GetHealth() + 1), DamageType_DeathTile, Point(0, 0), INVALID_ACTOR_ID);
        }
    }
}

// PhysicsContactListener.cpp: the listener's actor branches for these sensors
extern void ReclawDispatchSensorContact(bool begin, int typeA, Actor* pActorA, bool staticA, int typeB, Actor* pActorB, bool staticB);

//=====================================================================================================================
// Tiles physics, stage 2: static sensor actors (treasure, health, warps, sound triggers)
//=====================================================================================================================

namespace
{
    bool IsTriggerFixtureType(int t)
    {
        return t == FixtureType_Trigger || t == FixtureType_Trigger_SpawnArea || t == FixtureType_Trigger_GabrielButton ||
               t == FixtureType_Trigger_ChaseEnemyAreaSensor || t == FixtureType_Trigger_RollAreaSensor;
    }
    // what a sensor actor may be made of: triggers, and the pickup box nothing reacts to
    bool IsPlainSensorType(int t) { return IsTriggerFixtureType(t) || t == FixtureType_Pickup; }
    const float kSensorSkin = 0.75f;   // b2_polygonRadius in px
}

ClawPhysics::SensorActor* ClawPhysics::FindSensorActor(uint32_t actorId)
{
    if (m_SensorIndex.empty()) return NULL;
    auto it = m_SensorIndex.find(actorId);
    return it == m_SensorIndex.end() ? NULL : &m_SensorActors[it->second];
}

bool ClawPhysics::TryAddSensorActor(const ActorBodyDef* d)
{
    if (d->bodyType != b2_staticBody || !d->makeSensor || d->makeCapsule || d->addFootSensor ||
        d->collisionShape != "Rectangle" || !IsPlainSensorType((int)d->fixtureType))
        return false;
    for (const ActorFixtureDef& f : d->fixtureList)
    {
        if (!f.isSensor || f.collisionShape != "Rectangle" || !IsPlainSensorType((int)f.fixtureType)) return false;
    }
    StrongActorPtr pActor = MakeStrongPtr(d->pActor);
    if (!pActor || FindBox2DBody(pActor->GetGUID()) || FindSensorActor(pActor->GetGUID())) return false;

    const uint32_t index = (uint32_t)m_SensorActors.size();
    m_SensorIndex[pActor->GetGUID()] = index;
    m_SensorActors.push_back(SensorActor{ pActor->GetGUID(), pActor.get(), (float)d->position.x, (float)d->position.y, true, false });
    AddSensorFix(index, d->size, d->positionOffset, (uint32_t)d->collisionFlag, (uint32_t)d->collisionMask, (int)d->fixtureType);
    for (const ActorFixtureDef& f : d->fixtureList)
    {
        AddSensorFix(index, f.size.IsZeroXY() ? d->size : f.size, f.offset, (uint32_t)f.collisionFlag, (uint32_t)f.collisionMask, (int)f.fixtureType);
    }
    return true;
}

void ClawPhysics::AddSensorFix(uint32_t actorIndex, const Point& size, const Point& offset, uint32_t category, uint32_t mask, int type)
{
    const float hw = (float)size.x / 2, hh = (float)size.y / 2;
    m_SensorFixes.push_back(SensorFix{ (float)offset.x - hw, (float)offset.y - hh, (float)offset.x + hw, (float)offset.y + hh,
                                       category, mask, (uint8_t)type, actorIndex });
    m_SensorGridDirty = true;
}

void ClawPhysics::RemoveSensorActor(uint32_t actorId)
{
    auto it = m_SensorIndex.find(actorId);
    if (it == m_SensorIndex.end()) return;
    const uint32_t a = it->second;
    m_SensorActors[a].removed = true;
    m_SensorActors[a].pActor = NULL;
    m_SensorIndex.erase(it);
    // (Box2D: the body's user data is cleared first, so its contacts end without callbacks)
    m_SensorPairs.erase(std::remove_if(m_SensorPairs.begin(), m_SensorPairs.end(),
                                       [&](const SensorPair& p) { return m_SensorFixes[p.fix].actor == a; }),
                        m_SensorPairs.end());
}

void ClawPhysics::PromoteSensorActor(uint32_t actorId)
{
    SensorActor* pSensor = FindSensorActor(actorId);
    if (!pSensor || !pSensor->pActor) return;
    LOG_WARNING("Physics tiles: sensor actor " + pSensor->pActor->GetName() + " gets a Box2D body");
    const uint32_t a = m_SensorIndex[actorId];
    b2BodyDef bodyDef;
    bodyDef.type = b2_staticBody;
    bodyDef.position = PixelsToMeters(b2Vec2(pSensor->x, pSensor->y));
    bodyDef.fixedRotation = true;
    b2Body* pBody = m_pWorld->CreateBody(&bodyDef);
    pBody->SetUserData(pSensor->pActor);
    for (const SensorFix& f : m_SensorFixes)
    {
        if (f.actor != a) continue;
        b2PolygonShape shape;
        shape.SetAsBox(PixelsToMeters((f.r - f.l) / 2), PixelsToMeters((f.b - f.t) / 2),
                       PixelsToMeters(b2Vec2((f.l + f.r) / 2, (f.t + f.b) / 2)), 0);
        b2FixtureDef fd;
        fd.shape = &shape;
        fd.isSensor = true;
        fd.userData = (void*)(intptr_t)f.type;
        fd.filter.categoryBits = f.category;
        fd.filter.maskBits = f.mask;
        pBody->CreateFixture(&fd);
    }
    pBody->SetActive(pSensor->active);
    RemoveSensorActor(actorId);
    m_ActorToBodyMap.insert(std::make_pair(actorId, pBody));
    m_BodyToActorMap.insert(std::make_pair(pBody, actorId));
    m_ActorIdAndBodyList.push_back(std::make_pair(actorId, pBody));
}

void ClawPhysics::UpdateSensors()
{
    if (m_SensorActors.empty()) return;
    if (m_SensorGridDirty)
    {
        m_SensorGridDirty = false;
        m_SensorGrid.Clear();
        for (uint32_t i = 0; i < (uint32_t)m_SensorFixes.size(); ++i)
        {
            const SensorFix& f = m_SensorFixes[i];
            const SensorActor& a = m_SensorActors[f.actor];
            if (a.removed) continue;
            m_SensorGrid.Add(a.x + f.l - kSensorSkin, a.y + f.t - kSensorSkin, f.r - f.l + 2 * kSensorSkin, f.b - f.t + 2 * kSensorSkin,
                             TileWorld::Solid, 0, i);
        }
    }

    // What the moving bodies overlap now (Box2D: static sensors touch dynamic bodies only)
    m_SensorPairsNew.clear();
    for (const std::pair<uint32, b2Body*>& it : m_ActorIdAndBodyList)
    {
        b2Body* pBody = it.second;
        if (pBody->GetType() != b2_dynamicBody || !pBody->IsActive() || !pBody->GetUserData()) continue;
        const b2Transform& xf = pBody->GetTransform();
        for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext())
        {
            const b2Filter& filter = f->GetFilterData();
            const PxBox fb = FixtureBox(f, xf);
            // the shape's core (Box2D: shapes touch when their cores are closer
            // than both skins: 0.75 px a box, the radius a circle)
            float cx = 0, cy = 0, radius = 0;
            PxBox core = fb;
            const bool circle = f->GetShape()->GetType() == b2Shape::e_circle;
            if (circle)
            {
                const b2CircleShape* c = static_cast<const b2CircleShape*>(f->GetShape());
                const b2Vec2 p = b2Mul(xf, c->m_p);
                cx = p.x * METERS_TO_PIXELS; cy = p.y * METERS_TO_PIXELS; radius = c->m_radius * METERS_TO_PIXELS;
            }
            else
            {
                const float skin = f->GetShape()->m_radius * METERS_TO_PIXELS;
                core = PxBox{ fb.l + skin, fb.t + skin, fb.r - skin, fb.b - skin };
                radius = skin;
            }
            m_SensorGrid.Query(fb.l, fb.t, fb.r, fb.b, [&](const TileWorld::Rect& rc) {
                const SensorFix& sf = m_SensorFixes[rc.id];
                const SensorActor& sa = m_SensorActors[sf.actor];
                if (sa.removed || !sa.active) return;
                if (!(sf.mask & filter.categoryBits) || !(filter.maskBits & sf.category)) return;
                // the sensor's core box (the grid holds it with its skin)
                const float l = rc.l + kSensorSkin, t = rc.t + kSensorSkin, r = rc.r - kSensorSkin, b = rc.b - kSensorSkin;
                float dx, dy;
                if (circle)
                {
                    dx = cx < l ? l - cx : (cx > r ? cx - r : 0.0f);
                    dy = cy < t ? t - cy : (cy > b ? cy - b : 0.0f);
                }
                else
                {
                    dx = std::max(0.0f, std::max(l - core.r, core.l - r));
                    dy = std::max(0.0f, std::max(t - core.b, core.t - b));
                }
                const float reach = kSensorSkin + radius;
                if (dx * dx + dy * dy >= reach * reach) return;
                m_SensorPairsNew.push_back(SensorPair{ rc.id, it.first, f->m_createdSeq, (int)reinterpret_cast<intptr_t>(f->GetUserData()) });
            });
        }
        if (m_UseLite3 && !m_Lite.empty())
        {
            // tiles3: a body without fixtures - its box
            auto lite = m_Lite.find(pBody);
            if (lite == m_Lite.end() || lite->second.parts) continue;
            const LiteShape& L = lite->second;
            const b2Vec2 bp = pBody->GetPosition();
            const PxBox lb{ bp.x * METERS_TO_PIXELS + L.l, bp.y * METERS_TO_PIXELS + L.t, bp.x * METERS_TO_PIXELS + L.r, bp.y * METERS_TO_PIXELS + L.b };
            m_SensorGrid.Query(lb.l, lb.t, lb.r, lb.b, [&](const TileWorld::Rect& rc) {
                const SensorFix& sf = m_SensorFixes[rc.id];
                const SensorActor& sa = m_SensorActors[sf.actor];
                if (sa.removed || !sa.active) return;
                if (!(sf.mask & L.category) || !(L.mask & sf.category)) return;
                const float l = rc.l + kSensorSkin, t = rc.t + kSensorSkin, r = rc.r - kSensorSkin, b = rc.b - kSensorSkin;
                const float dx = std::max(0.0f, std::max(l - (lb.r - kSensorSkin), (lb.l + kSensorSkin) - r));
                const float dy = std::max(0.0f, std::max(t - (lb.b - kSensorSkin), (lb.t + kSensorSkin) - b));
                const float reach = 2 * kSensorSkin;
                if (dx * dx + dy * dy >= reach * reach) return;
                m_SensorPairsNew.push_back(SensorPair{ rc.id, it.first, pBody->m_createdSeq | 0x80000000u, (int)L.type });
            });
        }
    }
    std::sort(m_SensorPairsNew.begin(), m_SensorPairsNew.end());

    // ended / begun, as Box2D's EndContact / BeginContact (the trigger branch)
    std::vector<SensorPair> ended, begun;
    std::set_difference(m_SensorPairs.begin(), m_SensorPairs.end(), m_SensorPairsNew.begin(), m_SensorPairsNew.end(),
                        std::back_inserter(ended));
    std::set_difference(m_SensorPairsNew.begin(), m_SensorPairsNew.end(), m_SensorPairs.begin(), m_SensorPairs.end(),
                        std::back_inserter(begun));
    m_SensorPairs.swap(m_SensorPairsNew);
    if (ended.empty() && begun.empty()) return;

    auto call = [&](const SensorPair& p, bool enter) {
        const SensorFix& sf = m_SensorFixes[p.fix];
        const SensorActor& sa = m_SensorActors[sf.actor];
        if (sa.removed || !sa.pActor) return;
        // (the other one: only while it still has its body, as Box2D's user data)
        b2Body* pOtherBody = FindBox2DBody(p.otherId);
        if (!pOtherBody || !pOtherBody->GetUserData()) return;
        Actor* pOther = static_cast<Actor*>(pOtherBody->GetUserData());
#if !defined(__EMSCRIPTEN__) && !defined(_EE)
        if (getenv("RECLAW_DBG_TRIG") && enter) fprintf(stderr, "[trig] %s <- %s fix=%d\n", sa.pActor->GetName().c_str(), pOther->GetName().c_str(), p.otherType);
#endif
        ReclawDispatchSensorContact(enter, sf.type, sa.pActor, true, p.otherType, pOther, false);
    };
    for (const SensorPair& p : ended) call(p, false);
    for (const SensorPair& p : begun) call(p, true);
}

//=====================================================================================================================
// Tiles physics, stage 2b: sensors of moving bodies
//=====================================================================================================================

namespace
{
    // a shape's core: a box with a skin (Box2D polygons: 0.75 px) or a circle
    struct Core { bool circle; float l, t, r, b, cx, cy, radius; };

    Core FixtureCore(const b2Fixture* f, const b2Transform& xf)
    {
        Core c{};
        if (f->GetShape()->GetType() == b2Shape::e_circle)
        {
            const b2CircleShape* cs = static_cast<const b2CircleShape*>(f->GetShape());
            const b2Vec2 p = b2Mul(xf, cs->m_p);
            c.circle = true; c.cx = p.x * METERS_TO_PIXELS; c.cy = p.y * METERS_TO_PIXELS; c.radius = cs->m_radius * METERS_TO_PIXELS;
            c.l = c.cx - c.radius; c.r = c.cx + c.radius; c.t = c.cy - c.radius; c.b = c.cy + c.radius;
        }
        else
        {
            const PxBox fb = FixtureBox(f, xf);
            const float skin = f->GetShape()->m_radius * METERS_TO_PIXELS;
            c.l = fb.l + skin; c.t = fb.t + skin; c.r = fb.r - skin; c.b = fb.b - skin; c.radius = skin;
        }
        return c;
    }

    bool CoresTouch(const Core& a, const Core& b)
    {
        float dx, dy;
        if (a.circle && b.circle) { dx = a.cx - b.cx; dy = a.cy - b.cy; }
        else if (a.circle || b.circle)
        {
            const Core& c = a.circle ? a : b;
            const Core& r = a.circle ? b : a;
            dx = c.cx < r.l ? r.l - c.cx : (c.cx > r.r ? c.cx - r.r : 0.0f);
            dy = c.cy < r.t ? r.t - c.cy : (c.cy > r.b ? c.cy - r.b : 0.0f);
        }
        else
        {
            dx = std::max(0.0f, std::max(a.l - b.r, b.l - a.r));
            dy = std::max(0.0f, std::max(a.t - b.b, b.t - a.b));
        }
        const float reach = a.radius + b.radius;
        return dx * dx + dy * dy < reach * reach;
    }

    bool IsAttachableType(int t)
    {
        return t == FixtureType_Trigger || t == FixtureType_Trigger_SpawnArea || t == FixtureType_Trigger_GabrielButton ||
               t == FixtureType_Trigger_ChaseEnemyAreaSensor || t == FixtureType_Trigger_RollAreaSensor ||
               t == FixtureType_EnemyAI || t == FixtureType_EnemyAIMeleeSensor || t == FixtureType_EnemyAIDuckMeleeSensor ||
               t == FixtureType_EnemyAIRangedSensor || t == FixtureType_EnemyAIDuckRangedSensor ||
               t == FixtureType_EnemyAIDiveAreaSensor || t == FixtureType_DamageAura;
    }

    struct AttachedQuery : b2QueryCallback
    {
        std::vector<b2Fixture*>* pOut;
        bool ReportFixture(b2Fixture* f) override { pOut->push_back(f); return true; }
    };
}

bool ClawPhysics::TryAttachSensor(b2Body* pBody, const ActorFixtureDef* d)
{
    if (pBody->GetType() != b2_dynamicBody || !d->isSensor || !IsAttachableType((int)d->fixtureType)) return false;
    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    if (!pActor) return false;
    AttachedSensor a{};
    a.ownerId = pActor->GetGUID();
    a.pBody = pBody;
    a.category = d->collisionFlag;
    a.mask = d->collisionMask;
    a.type = (uint8_t)d->fixtureType;
    if (d->collisionShape == "Circle")
    {
        a.circle = true;
        a.l = (float)d->offset.x; a.t = (float)d->offset.y; a.r = (float)d->size.x / 2;
    }
    else if (d->collisionShape == "Rectangle")
    {
        const float hw = (float)d->size.x / 2, hh = (float)d->size.y / 2;
        a.l = (float)d->offset.x - hw; a.r = (float)d->offset.x + hw;
        a.t = (float)d->offset.y - hh; a.b = (float)d->offset.y + hh;
    }
    else return false;
    if (!m_AttachedFree.empty())
    {
        m_Attached[m_AttachedFree.back()] = a;
        m_AttachedFree.pop_back();
    }
    else m_Attached.push_back(a);
    return true;
}

void ClawPhysics::DetachSensors(b2Body* pBody)
{
    for (uint32_t i = 0; i < (uint32_t)m_Attached.size(); ++i)
    {
        AttachedSensor& a = m_Attached[i];
        if (a.removed || a.pBody != pBody) continue;
        if (a.converted) m_Converted.erase(std::remove(m_Converted.begin(), m_Converted.end(), i), m_Converted.end());
        a.removed = true;
        a.converted = false;
        a.pBody = NULL;
        m_AttachedFree.push_back(i);
        // (the body's user data is already cleared: its contacts end silently)
        m_AttachedPairs.erase(std::remove_if(m_AttachedPairs.begin(), m_AttachedPairs.end(),
                                             [i](const AttachedPair& p) { return p.sensor == i; }),
                              m_AttachedPairs.end());
    }
    // pairs of other sensors with this body's fixtures go when the step finds them gone
}

void ClawPhysics::UpdateAttachedSensors()
{
    m_AttachedPairsNew.clear();
    std::vector<b2Fixture*> found;
    AttachedQuery query;
    query.pOut = &found;
    for (uint32_t i = 0; i < (uint32_t)m_Attached.size(); ++i)
    {
        const AttachedSensor& s = m_Attached[i];
        if (s.removed || !s.pBody->IsActive() || !s.pBody->GetUserData()) continue;
        const b2Vec2 bp = s.pBody->GetPosition();
        const float px = bp.x * METERS_TO_PIXELS, py = bp.y * METERS_TO_PIXELS;
        Core sc{};
        if (s.circle)
        {
            sc.circle = true; sc.cx = px + s.l; sc.cy = py + s.t; sc.radius = s.r;
            sc.l = sc.cx - s.r; sc.r = sc.cx + s.r; sc.t = sc.cy - s.r; sc.b = sc.cy + s.r;
        }
        else
        {
            sc.l = px + s.l; sc.r = px + s.r; sc.t = py + s.t; sc.b = py + s.b; sc.radius = kSensorSkin;
        }
        const float reach = sc.circle ? 0.0f : kSensorSkin;

        // Box2D fixtures of other bodies (any type: the owner is dynamic)
        found.clear();
        b2AABB box;
        box.lowerBound = PixelsToMeters(b2Vec2(sc.l - reach, sc.t - reach));
        box.upperBound = PixelsToMeters(b2Vec2(sc.r + reach, sc.b + reach));
        m_pWorld->QueryAABB(&query, box);
        for (b2Fixture* f : found)
        {
            b2Body* pOther = f->GetBody();
            if (pOther == s.pBody || !pOther->IsActive()) continue;
            const b2Filter& filter = f->GetFilterData();
            if (!(s.mask & filter.categoryBits) || !(filter.maskBits & s.category)) continue;
            if (!CoresTouch(sc, FixtureCore(f, pOther->GetTransform()))) continue;
            Actor* pOtherActor = static_cast<Actor*>(pOther->GetUserData());
            m_AttachedPairsNew.push_back(AttachedPair{ i, pOtherActor ? pOtherActor->GetGUID() : 0u, f->m_createdSeq, 0,
                                                      (int)reinterpret_cast<intptr_t>(f->GetUserData()),
                                                      pOther->GetType() == b2_staticBody, f });
        }

        if (m_UseLite3 && (s.mask & m_LiteCats) && (s.category & m_LiteMasks))
        {
            // bodies without fixtures (crates, kegs, enemies, treasure): their box
            // - through RefreshLiteLists' lists by left edge, made just before this
            // (each body once: under its lowest bit the sensor meets)
            const uint32 meet = s.mask & m_LiteCats;
            const float kSlack = 4.0f;      // (more than both skins)
            for (uint32 bits = meet; bits; bits &= bits - 1)
            {
            const std::vector<LitePeer>& bucket = m_LiteBits[LowBit(bits)];
            auto peer = std::lower_bound(bucket.begin(), bucket.end(), sc.l - m_LitePeerWidth - kSlack,
                                         [](const LitePeer& p, float v) { return p.l < v; });
            for (; peer != bucket.end() && peer->l <= sc.r + kSlack; ++peer)
            {
                b2Body* pOther = peer->pBody;
                const LiteShape& L = *peer->pLite;
                if (LowBit(L.category & meet) != LowBit(bits)) continue;
                if (pOther == s.pBody || !pOther->IsActive() || L.parts) continue;   // (Claw: his parts meet it)
                if (!(s.mask & L.category) || !(L.mask & s.category)) continue;
                const b2Vec2 op = pOther->GetPosition();
                Core oc{};
                oc.l = op.x * METERS_TO_PIXELS + L.l + kSensorSkin; oc.t = op.y * METERS_TO_PIXELS + L.t + kSensorSkin;
                // CLAW.EXE 0x473149: Claw's blow meets the whole picture of a crate, 56 px high; its body here is 40
                // (some stand half sunk in the floor: he could not break them)
                if (L.type == FixtureType_Crate && (s.category & CollisionFlag_ClawAttack)) oc.t -= 16.0f;
                oc.r = op.x * METERS_TO_PIXELS + L.r - kSensorSkin; oc.b = op.y * METERS_TO_PIXELS + L.b - kSensorSkin;
                oc.radius = kSensorSkin;
                if (!CoresTouch(sc, oc)) continue;
                Actor* pOtherActor = static_cast<Actor*>(pOther->GetUserData());
                m_AttachedPairsNew.push_back(AttachedPair{ i, pOtherActor ? pOtherActor->GetGUID() : 0u, pOther->m_createdSeq, 2, (int)L.type, false });
            }
            }
        }
        if (m_UseLite3)
        {
            // sensors made from a body's own fixture meet the other attached sensors
            // (as two Box2D sensors would; once for a pair of them)
            if (s.converted)
            {
                for (uint32_t j = 0; j < (uint32_t)m_Attached.size(); ++j)
                {
                    const AttachedSensor& o = m_Attached[j];
                    if (j == i || o.removed || o.pBody == s.pBody || (o.converted && j < i)) continue;
                    if (!o.pBody->IsActive() || !o.pBody->GetUserData()) continue;
                    if (!(s.mask & o.category) || !(o.mask & s.category)) continue;
                    const b2Vec2 op = o.pBody->GetPosition();
                    const float ox = op.x * METERS_TO_PIXELS, oy = op.y * METERS_TO_PIXELS;
                    Core oc{};
                    if (o.circle)
                    {
                        oc.circle = true; oc.cx = ox + o.l; oc.cy = oy + o.t; oc.radius = o.r;
                        oc.l = oc.cx - o.r; oc.r = oc.cx + o.r; oc.t = oc.cy - o.r; oc.b = oc.cy + o.r;
                    }
                    else
                    {
                        oc.l = ox + o.l; oc.r = ox + o.r; oc.t = oy + o.t; oc.b = oy + o.b; oc.radius = kSensorSkin;
                    }
                    if (!CoresTouch(sc, oc)) continue;
                    m_AttachedPairsNew.push_back(AttachedPair{ i, o.ownerId, (uint32_t)(j + 1), 3, (int)o.type, false });
                }
            }
        }

        // sensor actors (static sensors meet dynamic bodies' sensors too)
        if (!m_SensorActors.empty())
        {
            m_SensorGrid.Query(sc.l - reach, sc.t - reach, sc.r + reach, sc.b + reach, [&](const TileWorld::Rect& rc) {
                const SensorFix& sf = m_SensorFixes[rc.id];
                const SensorActor& sa = m_SensorActors[sf.actor];
                if (sa.removed || !sa.active) return;
                if (!(s.mask & sf.category) || !(sf.mask & s.category)) return;
                Core oc{};
                oc.l = rc.l + kSensorSkin; oc.t = rc.t + kSensorSkin; oc.r = rc.r - kSensorSkin; oc.b = rc.b - kSensorSkin;
                oc.radius = kSensorSkin;
                if (!CoresTouch(sc, oc)) return;
                m_AttachedPairsNew.push_back(AttachedPair{ i, sa.id, (uint32_t)(rc.id + 1), 1, sf.type, true });
            });
        }
    }
    std::sort(m_AttachedPairsNew.begin(), m_AttachedPairsNew.end());

    std::vector<AttachedPair> ended, begun;
    std::set_difference(m_AttachedPairs.begin(), m_AttachedPairs.end(), m_AttachedPairsNew.begin(), m_AttachedPairsNew.end(),
                        std::back_inserter(ended));
    std::set_difference(m_AttachedPairsNew.begin(), m_AttachedPairsNew.end(), m_AttachedPairs.begin(), m_AttachedPairs.end(),
                        std::back_inserter(begun));
    m_AttachedPairs.swap(m_AttachedPairsNew);
    if (ended.empty() && begun.empty()) return;

    auto call = [&](const AttachedPair& p, bool begin) {
        if (p.sensor >= m_Attached.size()) return;
        const AttachedSensor& s = m_Attached[p.sensor];
        if (s.removed || !s.pBody) return;
        Actor* pOwner = static_cast<Actor*>(s.pBody->GetUserData());
        if (!pOwner) return;
        const int sensorType = s.type;
        Actor* pOther = NULL;
        if (p.kind == 0 || p.kind == 2 || p.kind == 3)
        {
            // (an actor only while it still has its body; a body with no actor: tiles' leftovers, ladders)
            if (p.otherId)
            {
                b2Body* pOtherBody = FindBox2DBody(p.otherId);
                if (!pOtherBody || !pOtherBody->GetUserData()) return;
                pOther = static_cast<Actor*>(pOtherBody->GetUserData());
            }
        }
        else
        {
            SensorActor* pSensorActor = FindSensorActor(p.otherId);
            if (!pSensorActor || !pSensorActor->pActor) return;
            pOther = pSensorActor->pActor;
        }
        if (s.part && p.kind == 0)
        {
            // tiles4: Claw's fixtures - the listener's foot, ladder and death branches
            b2Fixture* pFixture = p.pFixture;
            if (shared_ptr<PhysicsComponent> pPhysics = pOwner->GetPhysicsComponent())
            {
                if (sensorType == FixtureType_FootSensor && (p.otherType == FixtureType_Solid || p.otherType == FixtureType_Death))
                {
                    if (begin) pPhysics->OnBeginFootContact(); else pPhysics->OnEndFootContact();
                }
                if (p.otherType == FixtureType_Climb)
                {
                    if (begin) pPhysics->AddOverlappingLadder(pFixture); else pPhysics->RemoveOverlappingLadder(pFixture);
                }
            }
            if (begin && p.otherType == FixtureType_Death)
            {
                if (shared_ptr<HealthComponent> pHealth = MakeStrongPtr(pOwner->GetComponent<HealthComponent>(HealthComponent::g_Name)))
                    pHealth->AddHealth(-1 * (pHealth->GetHealth() + 1), DamageType_DeathTile, Point(0, 0), INVALID_ACTOR_ID);
            }
            // (the platforms: UpdateControllerGround)
            if (p.otherType == FixtureType_Ground || p.otherType == FixtureType_TopLadderGround) return;
        }
        ReclawDispatchSensorContact(begin, sensorType, pOwner, false, p.otherType, pOther, p.otherStatic);
    };
    for (const AttachedPair& p : ended) call(p, false);
    for (const AttachedPair& p : begun) call(p, true);
}

//=====================================================================================================================
// Tiles physics, stage 2c (tiles2, experimental): bodies without fixtures
//=====================================================================================================================

void ClawPhysics::TryMakeLite(b2Body* pBody)
{
    if (pBody->GetType() != b2_dynamicBody || !pBody->GetUserData()) return;
    bool controller = false;
    if (m_UseLite4)
    {
        // tiles4: Claw - every fixture becomes an attached part
        for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext())
            if (!f->IsSensor() && (f->GetFilterData().categoryBits & CollisionFlag_Controller)) controller = true;
    }
    // Only bodies whose solid fixtures meet nothing but tiles and platforms
    // ("all" = category 1: elevators, pegs) and that no one else's solid or
    // projectile fixtures look for: what Box2D would do with them is then
    // only stopping them - done in ResolveTiles.
    // tiles3: also crates, kegs and projectiles - what meets them (each other,
    // projectiles, attacks, explosions) is checked here, not in Box2D.
    const uint32 kTileOnly = CollisionFlag_All | CollisionFlag_Solid | CollisionFlag_Ground | CollisionFlag_Death;
    const uint32 kHits = CollisionFlag_Crate | CollisionFlag_PowderKeg | CollisionFlag_Bullet | CollisionFlag_Magic |
                         CollisionFlag_Explosion | CollisionFlag_ClawAttack | CollisionFlag_EnemyAIAttack | CollisionFlag_EnemyAIProjectile;
    const uint32 kSolidMask = m_UseLite3 ? (kTileOnly | kHits) : kTileOnly;
    const uint32 kSolidCategory = CollisionFlag_DynamicActor | CollisionFlag_Pickup |
                                  (m_UseLite3 ? (CollisionFlag_Crate | CollisionFlag_PowderKeg | CollisionFlag_Bullet | CollisionFlag_Magic |
                                                 CollisionFlag_Explosion | CollisionFlag_EnemyAIProjectile) : 0u);
    int solids = 0, sensors = 0;
    bool plain = true;
    for (b2Fixture* f = controller ? NULL : pBody->GetFixtureList(); f && plain; f = f->GetNext())
    {
        const b2Filter& fl = f->GetFilterData();
        const int type = (int)reinterpret_cast<intptr_t>(f->GetUserData());
        if (f->IsSensor())
        {
            // (Box2D sensors left: not this one; tiles3 - projectiles, damage areas)
            if (!m_UseLite3 || !(IsAttachableType(type) || type == FixtureType_Projectile)) plain = false;
            ++sensors;
            continue;
        }
        if ((fl.maskBits & ~kSolidMask) != 0) plain = false;
        if (!m_UseLite3 && (type == FixtureType_Projectile || type == FixtureType_Crate || type == FixtureType_PowderKeg)) plain = false;
        if (!(fl.categoryBits & kSolidCategory)) plain = false;
        ++solids;
    }
    if (!plain)
    {
        // tiles5: no moving body keeps fixtures - the rest (checkpoint flags,
        // rope ends, anything else) become attached parts, as Claw's
        if (!m_UseLite5) return;
        controller = true;
        solids = sensors = 0;
    }
    if (controller)
    {
        for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext()) (f->IsSensor() ? sensors : solids)++;
    }
    if (!solids && !sensors) return;

    LiteShape lite{ FLT_MAX, FLT_MAX, -FLT_MAX, -FLT_MAX, 0, 0, 0, b2Vec2(0, 0), 0, 0.0f, 0.0f, controller };
    const b2Vec2 bp = pBody->GetPosition();
    const float bx = bp.x * METERS_TO_PIXELS, by = bp.y * METERS_TO_PIXELS;
    Actor* pActor = static_cast<Actor*>(pBody->GetUserData());
    for (b2Fixture* f = pBody->GetFixtureList(); f; f = f->GetNext())
    {
        const b2Filter& fl = f->GetFilterData();
        const int type = (int)reinterpret_cast<intptr_t>(f->GetUserData());
        if (f->IsSensor() || controller)
        {
            // an attached sensor (its core, as TryAttachSensor keeps them)
            AttachedSensor a{};
            a.part = controller;
            a.solid = controller && !f->IsSensor();
            a.ownerId = pActor->GetGUID();
            a.pBody = pBody;
            a.category = fl.categoryBits;
            a.mask = fl.maskBits;
            a.type = (uint8_t)type;
            a.converted = true;
            if (f->GetShape()->GetType() == b2Shape::e_circle)
            {
                const b2CircleShape* c = static_cast<const b2CircleShape*>(f->GetShape());
                a.circle = true;
                a.l = c->m_p.x * METERS_TO_PIXELS; a.t = c->m_p.y * METERS_TO_PIXELS; a.r = c->m_radius * METERS_TO_PIXELS;
            }
            else
            {
                const PxBox fb = FixtureBox(f, pBody->GetTransform());
                const float skin = f->GetShape()->m_radius * METERS_TO_PIXELS;
                a.l = fb.l + skin - bx; a.t = fb.t + skin - by; a.r = fb.r - skin - bx; a.b = fb.b - skin - by;
            }
            uint32_t index;
            if (!m_AttachedFree.empty()) { index = m_AttachedFree.back(); m_AttachedFree.pop_back(); m_Attached[index] = a; }
            else { index = (uint32_t)m_Attached.size(); m_Attached.push_back(a); }
            m_Converted.push_back(index);
            if (!a.solid) continue;
        }
        const PxBox fb = FixtureBox(f, pBody->GetTransform());
        lite.l = std::min(lite.l, fb.l - bx); lite.t = std::min(lite.t, fb.t - by);
        lite.r = std::max(lite.r, fb.r - bx); lite.b = std::max(lite.b, fb.b - by);
        lite.category |= fl.categoryBits;
        lite.mask |= fl.maskBits;
        lite.type = (uint8_t)type;
        lite.restitution = std::max(lite.restitution, f->GetRestitution());
        lite.friction = std::max(lite.friction, f->GetFriction());
    }

    // same mass (impulses: thrown gems), no fixtures
    b2MassData mass;
    pBody->GetMassData(&mass);
    while (b2Fixture* f = pBody->GetFixtureList()) pBody->DestroyFixture(f);
    pBody->SetMassData(&mass);
    if (solids) m_Lite[pBody] = lite;
    if (controller) m_Ctrl[pBody];
}

//=====================================================================================================================
// Tiles physics, stage 2e (tiles4, experimental): Claw without fixtures - the platforms he stands on
//=====================================================================================================================


void ClawPhysics::UpdateControllerGround(b2Body* pBody, ControllerLite& c, const std::vector<b2Fixture*>& now)
{
    if (now == c.ground) return;
    std::vector<b2Fixture*> old = c.ground;
    c.ground = now;
    for (b2Fixture* f : old)
    {
        if (std::find(now.begin(), now.end(), f) != now.end()) continue;
        if (!pBody->GetUserData()) return;
        ReclawDispatchGroundContact(false, f, pBody, &c.top, &c.moving);
    }
    for (b2Fixture* f : now)
    {
        if (std::find(old.begin(), old.end(), f) != old.end()) continue;
        if (!pBody->GetUserData()) return;
        if (reinterpret_cast<intptr_t>(f->GetUserData()) == FixtureType_TopLadderGround) c.top.SetEnabled(true);
        if (f->GetBody()->GetType() == b2_kinematicBody) c.moving.SetFriction(100.0f);
        ReclawDispatchGroundContact(true, f, pBody, &c.top, &c.moving);
    }
}

#ifdef RECLAW_ROUTE_SEARCH
void ClawPhysics::DumpForRouteSearch(FILE* f)
{
    m_TileWorld.Prepare();
    m_TileWorld.Query(-1e7f, -1e7f, 1e7f, 1e7f, [&](const TileWorld::Rect& r) {
        fprintf(f, "tile %d %.1f %.1f %.1f %.1f\n", (int)r.type, r.l, r.t, r.r, r.b);
    });
    for (const SensorFix& s : m_SensorFixes)
    {
        const SensorActor& a = m_SensorActors[s.actor];
        fprintf(f, "sensor %d %u %.1f %.1f %.1f %.1f %d\n", (int)s.type, a.id, a.x + s.l, a.y + s.t, a.x + s.r, a.y + s.b, (int)a.active);
    }
    for (b2Body* b = m_pWorld->GetBodyList(); b; b = b->GetNext())
    {
        if (b->GetType() == b2_dynamicBody) continue;
        Actor* pActor = static_cast<Actor*>(b->GetUserData());
        for (b2Fixture* x = b->GetFixtureList(); x; x = x->GetNext())
        {
            b2AABB bb;
            x->GetShape()->ComputeAABB(&bb, b->GetTransform(), 0);
            fprintf(f, "body %d %u %.1f %.1f %.1f %.1f %d %s\n", (int)reinterpret_cast<intptr_t>(x->GetUserData()),
                    pActor ? (unsigned)pActor->GetGUID() : 0u, MetersToPixels(bb.lowerBound.x), MetersToPixels(bb.lowerBound.y),
                    MetersToPixels(bb.upperBound.x), MetersToPixels(bb.upperBound.y), (int)b->GetType(),
                    pActor ? pActor->GetName().c_str() : "-");
        }
    }
}
#endif
