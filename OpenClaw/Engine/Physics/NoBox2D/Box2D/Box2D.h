// ReClaw without Box2D (RECLAW_NO_BOX2D, tile physics "tiles5" only).
//
// The tile physics (ClawPhysics with <PhysicsEngine>tiles5) keeps no moving
// body with fixtures and never needs Box2D's contacts, solver, islands,
// broad-phase tree or joints. What it still uses - bodies (position, speed,
// gravity, mass, sleeping), the fixtures of still and kinematic bodies
// (platforms, ladders, cannons) to look up by area and by ray - is here, with
// Box2D's own names and behaviour, so the game code builds unchanged.
// Box2D's Common/ (math, settings, draw) and Collision/Shapes/ (box and
// circle shapes, b2Collision, b2Distance) are still built from Box2D/.
//
// This header is found before Box2D/Box2D/Box2D.h only in RECLAW_NO_BOX2D
// builds (platform/cmake/OpenClawGame.cmake).
#ifndef RECLAW_NO_BOX2D_H
#define RECLAW_NO_BOX2D_H

#include <Box2D/Common/b2Settings.h>
#include <Box2D/Common/b2Draw.h>
#include <Box2D/Common/b2Timer.h>
#include <Box2D/Collision/b2Collision.h>
#include <Box2D/Collision/Shapes/b2Shape.h>
#include <Box2D/Collision/Shapes/b2CircleShape.h>
#include <Box2D/Collision/Shapes/b2PolygonShape.h>
#include <vector>

#define RECLAW_NO_BOX2D_SHIM 1

class b2Body;
class b2Fixture;
class b2World;
class b2Contact;

// (globals the game sets for Box2D's tree; nothing uses them here)
struct b2TreeNode { char unused[36]; };
extern int32 b2_treeInitialCapacity;
extern void* b2_treeStaticBuffer;
extern int32 b2_treeStaticBytes;
extern bool b2_staticProxiesSkipMove;

enum b2BodyType
{
    b2_staticBody = 0,
    b2_kinematicBody,
    b2_dynamicBody
};

struct b2BodyDef
{
    b2BodyDef()
    {
        userData = NULL;
        position.Set(0.0f, 0.0f);
        angle = 0.0f;
        linearVelocity.Set(0.0f, 0.0f);
        angularVelocity = 0.0f;
        linearDamping = 0.0f;
        angularDamping = 0.0f;
        allowSleep = true;
        awake = true;
        fixedRotation = false;
        bullet = false;
        type = b2_staticBody;
        active = true;
        gravityScale = 1.0f;
    }
    b2BodyType type;
    b2Vec2 position;
    float32 angle;
    b2Vec2 linearVelocity;
    float32 angularVelocity;
    float32 linearDamping;
    float32 angularDamping;
    bool allowSleep;
    bool awake;
    bool fixedRotation;
    bool bullet;
    bool active;
    void* userData;
    float32 gravityScale;
};

struct b2Filter
{
    b2Filter() { categoryBits = 0x00000001; maskBits = 0xFFFFFFFF; groupIndex = 0; }
    uint32 categoryBits;
    uint32 maskBits;
    int16 groupIndex;
};

struct b2FixtureDef
{
    b2FixtureDef() { shape = NULL; userData = NULL; friction = 0.2f; restitution = 0.0f; density = 0.0f; isSensor = false; }
    const b2Shape* shape;
    void* userData;
    float32 friction;
    float32 restitution;
    float32 density;
    bool isSensor;
    b2Filter filter;
};

class b2Fixture
{
public:
    unsigned int m_createdSeq = 0;   // order of creation (lists go by it, not by addresses)
    b2Shape::Type GetType() const { return m_shape->GetType(); }
    b2Shape* GetShape() { return m_shape; }
    const b2Shape* GetShape() const { return m_shape; }
    void SetSensor(bool sensor);
    bool IsSensor() const { return m_isSensor; }
    void SetFilterData(const b2Filter& filter);
    const b2Filter& GetFilterData() const { return m_filter; }
    void Refilter() {}
    b2Body* GetBody() { return m_body; }
    const b2Body* GetBody() const { return m_body; }
    b2Fixture* GetNext() { return m_next; }
    const b2Fixture* GetNext() const { return m_next; }
    void* GetUserData() const { return m_userData; }
    void SetUserData(void* data) { m_userData = data; }
    bool TestPoint(const b2Vec2& p) const;
    bool RayCast(b2RayCastOutput* output, const b2RayCastInput& input, int32 childIndex) const;
    void GetMassData(b2MassData* massData) const { m_shape->ComputeMass(massData, m_density); }
    void SetDensity(float32 density) { m_density = density; }
    float32 GetDensity() const { return m_density; }
    float32 GetFriction() const { return m_friction; }
    void SetFriction(float32 friction) { m_friction = friction; }
    float32 GetRestitution() const { return m_restitution; }
    void SetRestitution(float32 restitution) { m_restitution = restitution; }
    // (Box2D: the proxy's tight box; the tree's is 0.1 m larger)
    const b2AABB& GetAABB(int32 childIndex) const;
    int32 GetProxyCount() const;

private:
    friend class b2Body;
    friend class b2World;
    b2Fixture() {}
    float32 m_density = 0.0f;
    b2Fixture* m_next = NULL;
    b2Body* m_body = NULL;
    b2Shape* m_shape = NULL;
    float32 m_friction = 0.2f;
    float32 m_restitution = 0.0f;
    b2Filter m_filter;
    bool m_isSensor = false;
    void* m_userData = NULL;
    mutable b2AABB m_aabb;          // (tight box, kept up to date as the body moves)
    mutable uint32 m_queryStamp = 0;
};

class b2Body
{
public:
    unsigned int m_createdSeq = 0;   // (as in b2Fixture)
    b2Fixture* CreateFixture(const b2FixtureDef* def);
    b2Fixture* CreateFixture(const b2Shape* shape, float32 density);
    void DestroyFixture(b2Fixture* fixture);

    void SetTransform(const b2Vec2& position, float32 angle);
    const b2Transform& GetTransform() const { return m_xf; }
    const b2Vec2& GetPosition() const { return m_xf.p; }
    float32 GetAngle() const { return m_sweep.a; }
    const b2Vec2& GetWorldCenter() const { return m_sweep.c; }
    const b2Vec2& GetLocalCenter() const { return m_sweep.localCenter; }

    void SetLinearVelocity(const b2Vec2& v)
    {
        if (m_type == b2_staticBody) return;
        if (b2Dot(v, v) > 0.0f) SetAwake(true);
        m_linearVelocity = v;
    }
    const b2Vec2& GetLinearVelocity() const { return m_linearVelocity; }
    void SetAngularVelocity(float32 w)
    {
        if (m_type == b2_staticBody) return;
        if (w * w > 0.0f) SetAwake(true);
        m_angularVelocity = w;
    }
    float32 GetAngularVelocity() const { return m_angularVelocity; }

    void ApplyForce(const b2Vec2& force, const b2Vec2& point, bool wake);
    void ApplyForceToCenter(const b2Vec2& force, bool wake);
    void ApplyTorque(float32 torque, bool wake);
    void ApplyLinearImpulse(const b2Vec2& impulse, const b2Vec2& point, bool wake);
    void ApplyAngularImpulse(float32 impulse, bool wake);
    void ApplyLinearImpulseToCenter(const b2Vec2& impulse, bool wake)
    {
        if (m_type != b2_dynamicBody) return;
        if (wake && !m_awake) SetAwake(true);
        if (m_awake) m_linearVelocity += m_invMass * impulse;
    }

    float32 GetMass() const { return m_mass; }
    float32 GetInertia() const { return m_I + m_mass * b2Dot(m_sweep.localCenter, m_sweep.localCenter); }
    void GetMassData(b2MassData* data) const
    {
        data->mass = m_mass;
        data->I = m_I + m_mass * b2Dot(m_sweep.localCenter, m_sweep.localCenter);
        data->center = m_sweep.localCenter;
    }
    void SetMassData(const b2MassData* data);
    void ResetMassData();

    b2Vec2 GetWorldPoint(const b2Vec2& localPoint) const { return b2Mul(m_xf, localPoint); }
    b2Vec2 GetWorldVector(const b2Vec2& localVector) const { return b2Mul(m_xf.q, localVector); }
    b2Vec2 GetLocalPoint(const b2Vec2& worldPoint) const { return b2MulT(m_xf, worldPoint); }
    b2Vec2 GetLocalVector(const b2Vec2& worldVector) const { return b2MulT(m_xf.q, worldVector); }
    b2Vec2 GetLinearVelocityFromWorldPoint(const b2Vec2& worldPoint) const
    { return m_linearVelocity + b2Cross(m_angularVelocity, worldPoint - m_sweep.c); }
    b2Vec2 GetLinearVelocityFromLocalPoint(const b2Vec2& localPoint) const
    { return GetLinearVelocityFromWorldPoint(GetWorldPoint(localPoint)); }

    float32 GetLinearDamping() const { return m_linearDamping; }
    void SetLinearDamping(float32 d) { m_linearDamping = d; }
    float32 GetAngularDamping() const { return m_angularDamping; }
    void SetAngularDamping(float32 d) { m_angularDamping = d; }
    float32 GetGravityScale() const { return m_gravityScale; }
    void SetGravityScale(float32 scale) { m_gravityScale = scale; }

    void SetType(b2BodyType type);
    b2BodyType GetType() const { return m_type; }
    void SetBullet(bool flag) { m_bullet = flag; }
    bool IsBullet() const { return m_bullet; }
    void SetSleepingAllowed(bool flag) { m_autoSleep = flag; if (!flag) SetAwake(true); }
    bool IsSleepingAllowed() const { return m_autoSleep; }
    void SetAwake(bool flag);
    bool IsAwake() const { return m_awake; }
    void SetActive(bool flag);
    bool IsActive() const { return m_active; }
    void SetFixedRotation(bool flag) { m_fixedRotation = flag; m_angularVelocity = 0.0f; ResetMassData(); }
    bool IsFixedRotation() const { return m_fixedRotation; }

    b2Fixture* GetFixtureList() { return m_fixtureList; }
    const b2Fixture* GetFixtureList() const { return m_fixtureList; }
    b2Contact* GetContactList() { return NULL; }
    b2Body* GetNext() { return m_next; }
    const b2Body* GetNext() const { return m_next; }
    void* GetUserData() const { return m_userData; }
    void SetUserData(void* data);
    b2World* GetWorld() { return m_world; }
    const b2World* GetWorld() const { return m_world; }

private:
    friend class b2World;
    friend class b2Fixture;
    b2Body(const b2BodyDef* bd, b2World* world);
    ~b2Body();
    void SynchronizeTransform()
    {
        m_xf.q.Set(m_sweep.a);
        m_xf.p = m_sweep.c - b2Mul(m_xf.q, m_sweep.localCenter);
    }
    void SynchronizeFixtures();     // (fixture boxes; the world's area index if still)

    b2BodyType m_type;
    b2Transform m_xf;
    b2Sweep m_sweep;
    b2Vec2 m_linearVelocity;
    float32 m_angularVelocity;
    b2Vec2 m_force;
    float32 m_torque;
    b2World* m_world;
    b2Body* m_prev;
    b2Body* m_next;
    b2Fixture* m_fixtureList;
    int32 m_fixtureCount;
    float32 m_mass, m_invMass;
    float32 m_I, m_invI;
    float32 m_linearDamping;
    float32 m_angularDamping;
    float32 m_gravityScale;
    float32 m_sleepTime;
    bool m_autoSleep, m_awake, m_active, m_fixedRotation, m_bullet;
    void* m_userData;
};

// Box2D's contacts: none are made here; the type stays for the game's code
// (the contact listener, stand-in contacts of the tile physics).
class b2Contact
{
public:
    b2Manifold* GetManifold() { return &m_manifold; }
    const b2Manifold* GetManifold() const { return &m_manifold; }
    void GetWorldManifold(b2WorldManifold* worldManifold) const;
    bool IsTouching() const { return (m_flags & e_touchingFlag) == e_touchingFlag; }
    void SetEnabled(bool flag) { if (flag) m_flags |= e_enabledFlag; else m_flags &= ~e_enabledFlag; }
    bool IsEnabled() const { return (m_flags & e_enabledFlag) == e_enabledFlag; }
    b2Contact* GetNext() { return NULL; }
    b2Fixture* GetFixtureA() { return m_fixtureA; }
    const b2Fixture* GetFixtureA() const { return m_fixtureA; }
    int32 GetChildIndexA() const { return 0; }
    b2Fixture* GetFixtureB() { return m_fixtureB; }
    const b2Fixture* GetFixtureB() const { return m_fixtureB; }
    int32 GetChildIndexB() const { return 0; }
    void SetFriction(float32 friction) { m_friction = friction; }
    float32 GetFriction() const { return m_friction; }
    void ResetFriction() {}
    void SetRestitution(float32 restitution) { m_restitution = restitution; }
    float32 GetRestitution() const { return m_restitution; }
    void SetTangentSpeed(float32 speed) { m_tangentSpeed = speed; }
    float32 GetTangentSpeed() const { return m_tangentSpeed; }
    virtual void Evaluate(b2Manifold* manifold, const b2Transform& xfA, const b2Transform& xfB) = 0;

protected:
    enum
    {
        e_islandFlag = 0x0001,
        e_touchingFlag = 0x0002,
        e_enabledFlag = 0x0004,
        e_filterFlag = 0x0008,
        e_bulletHitFlag = 0x0010,
        e_toiFlag = 0x0020
    };
    b2Contact() : m_flags(e_enabledFlag), m_fixtureA(NULL), m_fixtureB(NULL), m_friction(0.0f), m_restitution(0.0f), m_tangentSpeed(0.0f)
    { m_manifold.pointCount = 0; }
    virtual ~b2Contact() {}
    uint32 m_flags;
    b2Fixture* m_fixtureA;
    b2Fixture* m_fixtureB;
    b2Manifold m_manifold;
    float32 m_friction;
    float32 m_restitution;
    float32 m_tangentSpeed;
};

struct b2ContactImpulse
{
    float32 normalImpulses[b2_maxManifoldPoints];
    float32 tangentImpulses[b2_maxManifoldPoints];
    int32 count;
};

class b2ContactListener
{
public:
    virtual ~b2ContactListener() {}
    virtual void BeginContact(b2Contact* contact) { B2_NOT_USED(contact); }
    virtual void EndContact(b2Contact* contact) { B2_NOT_USED(contact); }
    virtual void PreSolve(b2Contact* contact, const b2Manifold* oldManifold) { B2_NOT_USED(contact); B2_NOT_USED(oldManifold); }
    virtual void PostSolve(b2Contact* contact, const b2ContactImpulse* impulse) { B2_NOT_USED(contact); B2_NOT_USED(impulse); }
};

class b2QueryCallback
{
public:
    virtual ~b2QueryCallback() {}
    virtual bool ReportFixture(b2Fixture* fixture) = 0;
};

class b2RayCastCallback
{
public:
    virtual ~b2RayCastCallback() {}
    virtual float32 ReportFixture(b2Fixture* fixture, const b2Vec2& point, const b2Vec2& normal, float32 fraction) = 0;
};

class b2World
{
public:
    b2World(const b2Vec2& gravity);
    ~b2World();

    void SetContactListener(b2ContactListener* listener) { m_contactListener = listener; }
    void SetDebugDraw(b2Draw* debugDraw) { m_debugDraw = debugDraw; }
    b2Body* CreateBody(const b2BodyDef* def);
    void DestroyBody(b2Body* body);

    // (no contacts, no solver: the same as IntegrateOnly)
    void Step(float32 timeStep, int32 velocityIterations, int32 positionIterations);
    void IntegrateOnly(float32 timeStep);
    void ClearForces();
    void DrawDebugData() {}
    void DrawDebugDataInAABB(b2AABB&) {}

    void QueryAABB(b2QueryCallback* callback, const b2AABB& aabb) const;
    void RayCast(b2RayCastCallback* callback, const b2Vec2& point1, const b2Vec2& point2) const;

    // Changes whenever a fixture of a still body does (made, removed, moved,
    // switched on / off, its filter, its actor), and when the set of moving ones does.
    uint32 GetFixtureVersion() const { return m_fixtureVersion; }
    // Is a fixture of a moving (kinematic) body in the area?
    bool AnyMovingIn(const b2AABB& aabb) const;

    b2Body* GetBodyList() { return m_bodyList; }
    const b2Body* GetBodyList() const { return m_bodyList; }
    b2Contact* GetContactList() { return NULL; }
    void SetAllowSleeping(bool flag) { m_allowSleep = flag; }
    bool GetAllowSleeping() const { return m_allowSleep; }
    void SetWarmStarting(bool) {}
    void SetContinuousPhysics(bool) {}
    void SetSubStepping(bool) {}
    int32 GetProxyCount() const { return m_fixtureCount; }
    int32 GetBodyCount() const { return m_bodyCount; }
    int32 GetContactCount() const { return 0; }
    void SetGravity(const b2Vec2& gravity) { m_gravity = gravity; }
    b2Vec2 GetGravity() const { return m_gravity; }
    bool IsLocked() const { return m_locked; }
    void SetAutoClearForces(bool flag) { m_clearForces = flag; }
    bool GetAutoClearForces() const { return m_clearForces; }

private:
    friend class b2Body;
    friend class b2Fixture;
    // Area index of the still bodies' fixtures (rebuilt when they change);
    // the moving ones (elevators) are few and looked through one by one.
    void IndexDirty() { m_indexDirty = true; m_movingDirty = true; ++m_fixtureVersion; }
    void BuildMovingBoxes() const;
    void BuildIndex() const;
    template<typename F> void ForCandidates(const b2AABB& aabb, F&& f) const;

    b2Body* m_bodyList = NULL;
    int32 m_bodyCount = 0;
    int32 m_fixtureCount = 0;
    b2Vec2 m_gravity;
    bool m_allowSleep = true;
    bool m_clearForces = true;
    bool m_locked = false;
    b2ContactListener* m_contactListener = NULL;
    b2Draw* m_debugDraw = NULL;

    uint32 m_fixtureVersion = 1;
    mutable bool m_indexDirty = true;
    mutable bool m_movingDirty = true;
    mutable uint32 m_queryStamp = 0;
    mutable std::vector<b2Fixture*> m_moving;          // fixtures of kinematic / dynamic bodies
    // still fixtures: a grid of cells (CSR: cell -> its fixtures)
    mutable int32 m_gridX0 = 0, m_gridY0 = 0, m_gridW = 0, m_gridH = 0;
    mutable std::vector<uint32> m_gridStart;           // W*H+1
    mutable std::vector<b2Fixture*> m_gridItems;
    mutable std::vector<b2Fixture*> m_gridWide;      // too big for cells (broken sizes in custom levels)
    // moving fixtures: their fat boxes sorted by left edge (rebuilt after they move)
    struct MovingBox { float32 lx, ly, ux, uy; b2Fixture* fixture; };
    mutable std::vector<MovingBox> m_movingBoxes;
    mutable float32 m_movingMaxWidth = 0.0f;
    mutable std::vector<b2Fixture*> m_candidates;
};

#endif
