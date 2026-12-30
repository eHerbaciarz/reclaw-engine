#include <functional>
#include <set>
#ifndef __CLAWPHYSICS_H__
#define __CLAWPHYSICS_H__

#include "../Interfaces.h"
#include "../SharedDefines.h"

#include <Box2D/Box2D.h>
#include "TileWorld.h"
#include <algorithm>
#include <iterator>

typedef std::map<uint32, b2Body*> ActorIDToBox2DBodyMap;
// Bodies and fixtures in the order they were made. By address (the default) the order - and with
// it who acts first in a step and every random choice after that - was another one in every build.
template <typename T> inline bool CreatedBefore(const T* a, const T* b)
{
    if (a == b || !a || !b) return a != b && !a;
    return a->m_createdSeq < b->m_createdSeq;
}
struct CreationOrder
{
    bool operator()(const b2Body* a, const b2Body* b) const { return CreatedBefore(a, b); }
};
typedef std::map<b2Body*, uint32, CreationOrder> Box2DBodyToActorIDMap;
typedef std::vector<std::pair<uint32, b2Body*>> ActorIdAndBodyList;

class PhysicsContactListener;
class PhysicsDebugDrawer;
class ClawPhysics : public IGamePhysics
{
public:
#ifdef RECLAW_ROUTE_SEARCH
    void DumpForRouteSearch(FILE* f);   // tiles, ladders, platforms, sensors (Util/RouteSearch.cpp)
    b2Body* BodyForRouteSearch(uint32 actorId) { return FindBox2DBody(actorId); }
#endif
    ClawPhysics();
    virtual ~ClawPhysics();

    // Initialization and maintanance of the Physics World
    virtual bool VInitialize() override;
    virtual void VSyncVisibleScene() override;
    virtual void VOnUpdate(const uint32_t msDiff) override;

    // Initialization of Physics Objects
    virtual void VAddCircle(float radius, uint32_t thickness, WeakActorPtr pTargetActor) override;
    virtual void VAddRect(uint32_t thickness, WeakActorPtr pTargetActor) override;
    virtual void VAddLine(Point from, Point to, uint32_t thickness) override;

    virtual void VAddStaticGeometry(const Point& position, const Point& size, CollisionType collisionType, FixtureType fixtureType) override;
    virtual void VAddDynamicActor(WeakActorPtr pActor) override;
    virtual void VAddKinematicBody(WeakActorPtr pActor) override;
    virtual void VAddStaticBody(WeakActorPtr pActor, const Point& bodySize, CollisionType collisionType) override;
    virtual void VRemoveActor(uint32_t actorId) override;

    virtual bool VAddActorBody(const ActorBodyDef* actorBodyDef) override;
    virtual void VAddActorFixtureToBody(uint32_t actorId, const ActorFixtureDef* pFixtureDef) override;

    // Debugging
    virtual void VRenderDiagnostics(SDL_Renderer* pRenderer, shared_ptr<CameraNode> pCamera) override;

    // Physics world modifiers
    virtual void VCreateTrigger(WeakActorPtr pActor, const Point& pos, Point& size, bool isStatic) override;
    virtual void VApplyForce(uint32_t actorId, const Point& force) override;
    virtual void VApplyLinearImpulse(uint32_t actorId, const Point& impulse) override;
    virtual bool VKinematicMove(const Point& pos, uint32_t actorId) override;

    virtual Point GetGravity() const override;

    // Physics actor states
    virtual void VStopActor(uint32_t actorId) override;
    virtual Point VGetVelocity(uint32_t actorId) override;
    virtual void SetVelocity(uint32_t actorId, const Point& velocity) override;
    virtual void VTranslate(uint32_t actorId, const Point& dir) override;
    virtual void VAddLinearSpeed(uint32_t actorId, const Point& speedIncrement) override;
    virtual void VSetLinearSpeed(uint32_t actorId, const Point& speed) override;
    virtual void VSetGravityScale(uint32_t actorId, const float gravityScale) override;
    virtual void VSetLinearSpeedEx(uint32_t actorId, const Point& speed) override;
    virtual bool VIsAwake(uint32_t actorId) override;

    virtual void VChangeCollisionFlag(uint32_t actorId, uint32 fromFlag, uint32 toFlag) override;

    virtual void VActivate(uint32_t actorId) override;
    virtual void VDeactivate(uint32_t actorId) override;
    virtual void VSetFarPaused(uint32_t actorId, bool far) override;

    virtual void VSetPosition(uint32_t actorId, const Point& position) override;
    virtual Point VGetPosition(uint32_t actorId) override;

    virtual SDL_Rect VGetAABB(uint32_t actorId, bool discardSensors) override;
    virtual void VSetBoxSize(uint32_t actorId, const Point& size) override;
    virtual bool VIsActorOverlap(uint32_t actorId, FixtureType overlapType) override;
    virtual bool VTryStandOnLadderTop(uint32_t actorId, float ladderTopY) override;
    virtual void VDumpMap(const char* file) override;

    virtual RaycastResult VRayCast(const Point& fromPoint, const Point& toPoint, uint32 filterMask) override;

    virtual void VScaleActor(uint32_t actorId, double scale) override;

private:
    virtual void VSerializeBodyState(uint32_t actorId, class StateArchive& ar) override;
    virtual void VFlushPendingChanges() override;
    virtual bool VHasBody(uint32_t actorId) override { return FindBox2DBody(actorId) != NULL || FindSensorActor(actorId) != NULL; }

    b2Body* FindBox2DBody(uint32 actorId);
    void ProcessPendingChanges();

    // (de)activations asked for while Box2D steps (from a contact callback,
    // e.g. Claw dying of a hit) wait until the step is over
    std::vector<std::pair<uint32_t, bool>> m_PendingActivations;
    std::vector<std::pair<uint32_t, Point>> m_PendingPositions;
    // Body creation / fixture changes asked for while the world steps
    // (contact callbacks: Claw's death, spawned pickups...) run after Step.
    std::vector<std::function<void()>> m_PendingCalls;
    uint32 FindActorId(b2Body* pBody);
    void ScheduleActorForRemoval(uint32 actorId) { m_ActorsToBeDestroyed.push_back(actorId); }
    void AddActorFixtureToBody(b2Body* pBody, const ActorFixtureDef* pFixtureDef);
    
    unique_ptr<b2World> m_pWorld;
    unique_ptr<PhysicsDebugDrawer> m_pDebugDrawer;
    unique_ptr<PhysicsContactListener> m_pPhysicsContactListener;

    b2Body* m_pTiles;

    std::vector<uint32> m_ActorsToBeDestroyed;
    std::vector<const ActorBodyDef*> m_ActorBodiesToBeCreated;
    std::vector<std::pair<uint32, const ActorFixtureDef*>> m_FixturesToBeCreated;
    std::vector<std::pair<uint32, const Point>> m_DeferredAppliedForce;
    
    ActorIDToBox2DBodyMap m_ActorToBodyMap;
    Box2DBodyToActorIDMap m_BodyToActorMap;
    ActorIdAndBodyList m_ActorIdAndBodyList;
    std::set<uint32_t> m_FarPaused;   // bodies VSetFarPaused switched off

    // <PhysicsEngine>tiles: solid / one-way / death tiles are not in Box2D;
    // after every step each moving body is moved against them here.
    bool m_UseTiles = false;
    bool m_StatsLogged = false;
    bool m_UseSensors = false;     // stage 2: still sensor actors outside Box2D
    TileWorld m_TileWorld;
    struct TileBodyStart { uint32_t actorId; b2Body* pBody; b2Vec2 position; uint32_t order; };
    uint32_t m_LiteMasks = 0, m_LiteMasksAll = 0;   // (their masks)
    struct LiteShape;
    struct LitePeer { b2Body* pBody; LiteShape* pLite; float l, r; };   // (l, r: px at the start of the step)
    float m_LitePeerWidth = 0.0f;
    std::vector<LitePeer> m_LiteBits[32];           // bodies without fixtures by category bit (each step)
    void RefreshLiteLists();
    uint32_t m_LiteCats = 0, m_LiteCatsAll = 0;     // categories of the bodies without fixtures (not Claw's / all)
    std::vector<b2Body*> m_ConvBodies;              // (bodies with converted sensors, sorted)
    std::vector<TileBodyStart> m_TileBodies;
    std::map<uint32_t, uint8_t> m_TileContacts;   // actor -> TileContact_* bits
    void ResolveTiles();
    void ResolveTileBody(uint32_t actorId, b2Body* pBody, const b2Vec2& startPosition);
#if defined(RECLAW_NO_BOX2D)
    // all that decides what happens to a standing body, 0: a moving platform is near (nothing is kept then)
    uint64_t RestInput(b2Body* pBody, const LiteShape& L, const b2Vec2& start, const b2Vec2& end, const b2Vec2& speed, uint32_t platform) const;
    int m_RestSlot = 0;
    uint64_t m_RestHits = 0, m_RestMisses = 0;
    int m_RestCheck = 0;           // RECLAW_REST: 0 off, 2 both ways and compare (tester)
    int m_RestWrong = 0;
#endif
    void UpdateTileContacts(uint32_t actorId, b2Body* pBody, uint8_t now);

    // Tiles physics, stage 2: static actors made only of sensor boxes
    // (treasure, health, warps, sound triggers) are not Box2D bodies either;
    // every step the moving bodies are checked against them here and the
    // trigger callbacks Box2D's contacts gave are called.
    struct SensorFix { float l, t, r, b; uint32_t category, mask; uint8_t type; uint32_t actor; };   // (box relative to the actor)
    struct SensorActor { uint32_t id; Actor* pActor; float x, y; bool active, removed; };
    struct SensorPair
    {
        uint32_t fix; uint32_t otherId; uint32_t other; int otherType;   // (other: the fixture / body, by its order of creation)
        bool operator<(const SensorPair& o) const
        { return fix != o.fix ? fix < o.fix : (otherId != o.otherId ? otherId < o.otherId : other < o.other); }
        bool operator==(const SensorPair& o) const { return fix == o.fix && otherId == o.otherId && other == o.other; }
    };
    std::vector<SensorFix> m_SensorFixes;
    std::vector<SensorActor> m_SensorActors;
    std::map<uint32_t, uint32_t> m_SensorIndex;   // actor -> m_SensorActors
    TileWorld m_SensorGrid;
    bool m_SensorGridDirty = false;
    std::vector<SensorPair> m_SensorPairs, m_SensorPairsNew;
    int m_SensorMoves = 0;
    SensorActor* FindSensorActor(uint32_t actorId);
    bool TryAddSensorActor(const ActorBodyDef* pDef);
    void AddSensorFix(uint32_t actorIndex, const Point& size, const Point& offset, uint32_t category, uint32_t mask, int type);
    void RemoveSensorActor(uint32_t actorId);
    void PromoteSensorActor(uint32_t actorId);
    void UpdateSensors();

    // Stage 2b: sensor boxes of moving bodies (enemy hit box and attack
    // ranges, damage auras, triggers of falling treasure) are not Box2D
    // fixtures; they follow their body and are checked every step against
    // the Box2D fixtures and the sensor actors.
    struct AttachedSensor
    {
        uint32_t ownerId; b2Body* pBody;
        float l, t, r, b;          // box relative to the body (circle: centre l,t, radius r)
        uint32_t category, mask;
        uint8_t type; bool circle, removed;
        bool converted;            // tiles3: made from a fixture of the body itself (projectiles, damage areas)
        bool part, solid;          // tiles4: one of Claw's fixtures (solid: it stops him at tiles and platforms)
        float duckT;               // the body box's top while standing (it is cut down while he ducks)
        bool ducked;
    };
    struct AttachedPair
    {
        uint32_t sensor; uint32_t otherId; uint32_t other; uint8_t kind;   // kind 0: Box2D fixture, 1: sensor actor box, 2: body without fixtures, 3: attached sensor
        int otherType; bool otherStatic;
        b2Fixture* pFixture;    // (kind 0: that fixture; not compared)
        bool operator<(const AttachedPair& o) const
        {
            if (sensor != o.sensor) return sensor < o.sensor;
            if (kind != o.kind) return kind < o.kind;
            if (otherId != o.otherId) return otherId < o.otherId;
            return other < o.other;
        }
        bool operator==(const AttachedPair& o) const
        { return sensor == o.sensor && kind == o.kind && otherId == o.otherId && other == o.other; }
    };
    bool m_UseAttached = false;
    std::vector<AttachedSensor> m_Attached;
    std::vector<uint32_t> m_AttachedFree;
    std::vector<AttachedPair> m_AttachedPairs, m_AttachedPairsNew;
    bool TryAttachSensor(b2Body* pBody, const ActorFixtureDef* pDef);
    void DetachSensors(b2Body* pBody);
    void UpdateAttachedSensors();

    // Stage 2c (<PhysicsEngine>tiles2, experimental): moving bodies that only
    // meet tiles and platforms (enemies, falling treasure) keep their Box2D
    // body for its motion but no fixtures - no broad-phase, no contacts. Their
    // box is kept here and ResolveTiles stops it at tiles and at the
    // platforms (elevators, pegs, ladder tops) and carries it on them.
    // What ResolveTileBody did last step for a body that stayed where it was:
    // with the same position, speed and shape, and nothing changed around it, it
    // would do exactly the same again (docs/FIZYKA_KAFELKI.md, stage 2h). Builds without Box2D only.
    struct RestMemo
    {
        uint64_t in;                    // hash of its position, speed, shape and the bodies without fixtures around it
        b2Vec2 outSpeed;                // (it ends where it was)
        uint32_t version = 0;           // b2World::GetFixtureVersion() then (0: nothing kept)
        uint32_t platformAfter;
        uint8_t contacts;
        bool blocked;                   // (position and speed were set)
    };
    struct LiteShape
    {
        float l, t, r, b;          // box relative to the body (px)
        uint32_t category, mask;
        uint32_t platformId;       // actor of the platform it stands on (0: none / not an actor)
        b2Vec2 platformStart;      // where that platform was before the step
        uint8_t type;              // fixture type of its solid fixture (tiles3: Crate, PowderKeg, Projectile)
        float restitution, friction;
        bool parts;                // tiles4: box made from its attached parts (Claw), they meet the rest
#if defined(RECLAW_NO_BOX2D)
        RestMemo rest[2];          // (steps of 16 and 17 ms take turns: one for each)
#endif
    };
    bool m_UseLite = false;
    // Stage 2d (<PhysicsEngine>tiles3, experimental): projectiles, crates,
    // powder kegs and damage areas without fixtures too. Their sensors become
    // attached sensors (m_Converted), checked also against the other attached
    // sensors; crates and kegs stand on each other, bounce and slide here.
    bool m_UseLite3 = false;
    std::vector<uint32_t> m_Converted;        // m_Attached indices made from a body's own fixtures
    std::map<b2Body*, LiteShape, CreationOrder> m_Lite;
    void TryMakeLite(b2Body* pBody);
    struct PlatRect { float l, t, r, b; bool oneWay; uint32_t actorId; b2Fixture* pFixture; uint8_t type; float dy; };   // (dy: px it moved down this step)
    float m_StepSec = 0.0f;                     // (this step's length, for the platforms' moves)

    // Stage 2e (<PhysicsEngine>tiles4, experimental): Claw without fixtures.
    // His fixtures are attached parts; what Box2D's contacts did for him -
    // standing on platforms, elevators carrying him, ladder tops, crumbling
    // pegs, springboards, ladders, the foot sensor - is done here. The
    // contacts PhysicsComponent keeps (ladder top, moving platform) are
    // stand-ins it switches off / sets the friction of, read back here.
    struct StandInContact : b2Contact
    {
        StandInContact() { m_flags = e_enabledFlag; m_friction = 0.0f; }
        void Evaluate(b2Manifold*, const b2Transform&, const b2Transform&) override {}
    };
    struct ControllerLite
    {
        std::vector<b2Fixture*> ground;       // platforms he stands on (AddOverlappingGround)
        StandInContact top, moving;
    };
    bool m_UseLite4 = false;
    bool m_CreatingBody = false;  // (VAddActorBody adding its fixture list)
    bool m_UseLite5 = false;      // stage 2f (tiles5): no moving body has fixtures, no Box2D solver
    std::map<b2Body*, ControllerLite, CreationOrder> m_Ctrl;
    std::vector<b2Fixture*> m_GroundScratch;
    void UpdateControllerGround(b2Body* pBody, ControllerLite& c, const std::vector<b2Fixture*>& now);
    std::vector<PlatRect> m_PlatScratch;      // (reused every step: no allocations)
    std::vector<b2Fixture*> m_PlatFound;
};

class KinematicComponent;
class PhysicsComponent;
class TriggerComponent;
class ProjectileAIComponent;
class PathElevatorComponent;

extern shared_ptr<PhysicsComponent> GetPhysicsComponentFromB2Body(const b2Body* pBody);
extern shared_ptr<KinematicComponent> GetKinematicComponentFromB2Body(const b2Body* pBody);
extern shared_ptr<PathElevatorComponent> GetPathElevatorComponentFromB2Body(const b2Body* pBody);
extern shared_ptr<TriggerComponent> GetTriggerComponentFromB2Body(const b2Body* pBody);
extern shared_ptr<ProjectileAIComponent> GetProjectileAIComponentFromB2Body(const b2Body* pBody);
extern b2AABB GetBodyAABB(b2Body* pBody, bool discardSensors);
extern b2Fixture* GetLowermostFixture(b2Body* pBody, bool discardSensors = true);

extern IGamePhysics* CreateClawPhysics();

const float METERS_TO_PIXELS = 75.0f;

inline b2Vec2 PixelsToMeters(const b2Vec2& pixels)
{
    return b2Vec2(pixels.x / METERS_TO_PIXELS, pixels.y / METERS_TO_PIXELS);
}

inline float PixelsToMeters(float pixels)
{
    return pixels / METERS_TO_PIXELS;
}

inline b2Vec2 MetersToPixels(b2Vec2 meters)
{
    return b2Vec2(meters.x * METERS_TO_PIXELS, meters.y * METERS_TO_PIXELS);
}

inline float MetersToPixels(float pixels)
{
    return pixels * METERS_TO_PIXELS;
}

inline Point b2Vec2ToPoint(const b2Vec2& vec)
{
    return Point(vec.x, vec.y);
}

inline b2Vec2 PointToB2Vec2(const Point& point)
{
    return b2Vec2((float)point.x, (float)point.y);
}

//-------------------------------------------------------------------------------------------------
// NullPhysics - everything is stubbed out
//-------------------------------------------------------------------------------------------------

class NullPhysics : public IGamePhysics
{
public:
    NullPhysics() { }
    virtual ~NullPhysics() { }

    // Initialization and maintanance of the Physics World
    virtual bool VInitialize() override { return true; }
    virtual void VSyncVisibleScene() override { }
    virtual void VOnUpdate(const uint32_t msDiff) override { }

    // Initialization of Physics Objects
    virtual void VAddCircle(float radius, uint32_t thickness, WeakActorPtr pTargetActor) override { }
    virtual void VAddRect(uint32_t thickness, WeakActorPtr pTargetActor) override { }
    virtual void VAddLine(Point from, Point to, uint32_t thickness) override { }

    virtual void VAddStaticGeometry(const Point& position, const Point& size, CollisionType collisionType, FixtureType fixtureType) override { }
    virtual void VAddDynamicActor(WeakActorPtr pActor) override { }
    virtual void VAddKinematicBody(WeakActorPtr pActor) override { }
    virtual void VAddStaticBody(WeakActorPtr pActor, const Point& bodySize, CollisionType collisionType) override { }
    virtual void VRemoveActor(uint32_t actorId) override { }

    virtual bool VAddActorBody(const ActorBodyDef* actorBodyDef) override { return true; }
    virtual void VAddActorFixtureToBody(uint32_t actorId, const ActorFixtureDef* pFixtureDef) override { }

    // Debugging
    virtual void VRenderDiagnostics(SDL_Renderer* pRenderer, shared_ptr<CameraNode> pCamera) override { }

    // Physics world modifiers
    virtual void VCreateTrigger(WeakActorPtr pActor, const Point& pos, Point& size, bool isStatic) override { }
    virtual void VApplyForce(uint32_t actorId, const Point& force) override { }
    virtual void VApplyLinearImpulse(uint32_t actorId, const Point& impulse) override { }
    virtual bool VKinematicMove(const Point& pos, uint32_t actorId) override { return false; }

    virtual Point GetGravity() const override { return Point(); }

    // Physics actor states
    virtual void VStopActor(uint32_t actorId) override { }
    virtual Point VGetVelocity(uint32_t actorId) override { return Point(); }
    virtual void SetVelocity(uint32_t actorId, const Point& velocity) override { }
    virtual void VTranslate(uint32_t actorId, const Point& dir) override { }
    virtual void VAddLinearSpeed(uint32_t actorId, const Point& speedIncrement) override { }
    virtual void VSetLinearSpeed(uint32_t actorId, const Point& speed) override { }
    virtual void VSetGravityScale(uint32_t actorId, const float gravityScale) override { }
    virtual void VSetLinearSpeedEx(uint32_t actorId, const Point& speed) override { }
    virtual bool VIsAwake(uint32_t actorId) override { return false; }

    virtual void VChangeCollisionFlag(uint32_t actorId, uint32 fromFlag, uint32 toFlag) override { }

    virtual void VActivate(uint32_t actorId) override { }
    virtual void VDeactivate(uint32_t actorId) override { }

    virtual void VSetPosition(uint32_t actorId, const Point& position) override { }
    virtual Point VGetPosition(uint32_t actorId) override { return Point(); }

    virtual SDL_Rect VGetAABB(uint32_t actorId, bool discardSensors) override  { return{ 0, 0, 0, 0 }; }
    virtual bool VIsActorOverlap(uint32_t actorId, FixtureType overlapType) { return false; }

    virtual RaycastResult VRayCast(const Point& fromPoint, const Point& toPoint, uint32 filterMask) override { return RaycastResult(); }

    virtual void VScaleActor(uint32_t actorId, double scale) override { }
};

inline IGamePhysics* CreateNullPhysics()
{
    return new NullPhysics;
}

#endif
