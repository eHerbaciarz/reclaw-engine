// ReClaw without Box2D (RECLAW_NO_BOX2D): bodies, fixtures and the world of
// NoBox2D/Box2D/Box2D.h. Mass, sleeping and the motion of a body follow
// Box2D 2.3 (b2Body.cpp, b2Island::Solve for a body with no contacts).
#if defined(RECLAW_NO_BOX2D)

#include <Box2D/Box2D.h>
#include <algorithm>
#include <cmath>
#include <new>

int32 b2_treeInitialCapacity = 4096;
void* b2_treeStaticBuffer = NULL;
int32 b2_treeStaticBytes = 0;
bool b2_staticProxiesSkipMove = false;

namespace
{
    const float32 kAabbExtension = b2_aabbExtension;   // (Box2D's fat proxy boxes: 0.1 m)

    // the box Box2D's tree keeps for a fixture (GetAABB gives the tight one)
    inline b2AABB Fat(const b2AABB& a)
    {
        const b2Vec2 r(kAabbExtension, kAabbExtension);
        b2AABB f;
        f.lowerBound = a.lowerBound - r;
        f.upperBound = a.upperBound + r;
        return f;
    }
    const float32 kCell = 4.0f;                        // m (300 px) per index cell

    // floor(v / kCell) without libm's floor (slow on the PS2's EE)
    inline int32 CellOf(float32 v)
    {
        // (custom levels: an object far outside the map or with a broken size must not
        // blow the grid up - it goes to the edge cells, and so do the questions about it)
        const float32 kFirst = -64.0f, kLast = 2560.0f;
        float32 q = v * (1.0f / kCell);
        if (!(q > kFirst)) q = kFirst;
        if (q > kLast) q = kLast;
        const int32 i = (int32)q;
        return (q < (float32)i) ? i - 1 : i;
    }

    // A box over thousands of cells (a custom level's area with a broken size) would
    // be written into each of them: kept aside and always looked at instead
    inline bool IsTooWide(const b2AABB& fat)
    {
        const int64_t w = (int64_t)CellOf(fat.upperBound.x) - CellOf(fat.lowerBound.x) + 1;
        const int64_t h = (int64_t)CellOf(fat.upperBound.y) - CellOf(fat.lowerBound.y) + 1;
        return w * h > 4096;
    }

    b2Shape* CloneShape(const b2Shape* shape)
    {
        switch (shape->GetType())
        {
        case b2Shape::e_circle:
            return new b2CircleShape(*static_cast<const b2CircleShape*>(shape));
        case b2Shape::e_polygon:
            return new b2PolygonShape(*static_cast<const b2PolygonShape*>(shape));
        default:
            b2Assert(false && "RECLAW_NO_BOX2D: only boxes and circles");
            return NULL;
        }
    }
}

//=====================================================================================================================
// b2Fixture
//=====================================================================================================================

bool b2Fixture::TestPoint(const b2Vec2& p) const
{
    return m_shape->TestPoint(m_body->GetTransform(), p);
}

bool b2Fixture::RayCast(b2RayCastOutput* output, const b2RayCastInput& input, int32 childIndex) const
{
    return m_shape->RayCast(output, input, m_body->GetTransform(), childIndex);
}

void b2Fixture::SetSensor(bool sensor)
{
    if (m_isSensor == sensor) return;
    m_isSensor = sensor;
    ++m_body->m_world->m_fixtureVersion;
}

void b2Fixture::SetFilterData(const b2Filter& filter)
{
    m_filter = filter;
    ++m_body->m_world->m_fixtureVersion;
}

const b2AABB& b2Fixture::GetAABB(int32) const
{
    return m_aabb;
}

int32 b2Fixture::GetProxyCount() const
{
    // (Box2D: an inactive body's fixtures have no broad-phase proxy)
    return m_body->IsActive() ? 1 : 0;
}

//=====================================================================================================================
// b2Body
//=====================================================================================================================

b2Body::b2Body(const b2BodyDef* bd, b2World* world)
{
    m_type = bd->type;
    m_xf.p = bd->position;
    m_xf.q.Set(bd->angle);
    m_sweep.localCenter.SetZero();
    m_sweep.c0 = m_xf.p;
    m_sweep.c = m_xf.p;
    m_sweep.a0 = bd->angle;
    m_sweep.a = bd->angle;
    m_sweep.alpha0 = 0.0f;
    m_linearVelocity = bd->linearVelocity;
    m_angularVelocity = bd->angularVelocity;
    m_force.SetZero();
    m_torque = 0.0f;
    m_world = world;
    m_prev = m_next = NULL;
    m_fixtureList = NULL;
    m_fixtureCount = 0;
    m_linearDamping = bd->linearDamping;
    m_angularDamping = bd->angularDamping;
    m_gravityScale = bd->gravityScale;
    m_sleepTime = 0.0f;
    m_autoSleep = bd->allowSleep;
    m_awake = bd->awake;
    m_active = bd->active;
    m_fixedRotation = bd->fixedRotation;
    m_bullet = bd->bullet;
    m_userData = bd->userData;
    static unsigned int s_createdSeq = 0;
    m_createdSeq = ++s_createdSeq;
    if (m_type == b2_dynamicBody) { m_mass = 1.0f; m_invMass = 1.0f; }
    else { m_mass = 0.0f; m_invMass = 0.0f; }
    m_I = 0.0f;
    m_invI = 0.0f;
}

b2Body::~b2Body()
{
    b2Fixture* f = m_fixtureList;
    while (f)
    {
        b2Fixture* next = f->m_next;
        delete f->m_shape;
        delete f;
        f = next;
    }
}

b2Fixture* b2Body::CreateFixture(const b2FixtureDef* def)
{
    b2Assert(m_world->IsLocked() == false);
    b2Fixture* f = new b2Fixture();
    static unsigned int s_createdSeq = 0;
    f->m_createdSeq = ++s_createdSeq;
    f->m_userData = def->userData;
    f->m_friction = def->friction;
    f->m_restitution = def->restitution;
    f->m_body = this;
    f->m_filter = def->filter;
    f->m_isSensor = def->isSensor;
    f->m_shape = CloneShape(def->shape);
    f->m_density = def->density;
    f->m_next = m_fixtureList;
    m_fixtureList = f;
    ++m_fixtureCount;
    ++m_world->m_fixtureCount;
    SynchronizeFixtures();
    if (f->m_density > 0.0f) ResetMassData();
    if (m_type != b2_staticBody) m_world->m_moving.push_back(f);
    m_world->IndexDirty();
    return f;
}

b2Fixture* b2Body::CreateFixture(const b2Shape* shape, float32 density)
{
    b2FixtureDef def;
    def.shape = shape;
    def.density = density;
    return CreateFixture(&def);
}

void b2Body::DestroyFixture(b2Fixture* fixture)
{
    b2Assert(m_world->IsLocked() == false);
    b2Fixture** node = &m_fixtureList;
    while (*node && *node != fixture) node = &(*node)->m_next;
    if (!*node) return;
    *node = fixture->m_next;
    --m_fixtureCount;
    --m_world->m_fixtureCount;
    std::vector<b2Fixture*>& moving = m_world->m_moving;
    moving.erase(std::remove(moving.begin(), moving.end(), fixture), moving.end());
    delete fixture->m_shape;
    delete fixture;
    m_world->IndexDirty();
    ResetMassData();
}

void b2Body::SetUserData(void* data)
{
    m_userData = data;
    if (m_fixtureList) ++m_world->m_fixtureVersion;
}

void b2Body::SynchronizeFixtures()
{
    for (b2Fixture* f = m_fixtureList; f; f = f->m_next)
    {
        f->m_shape->ComputeAABB(&f->m_aabb, m_xf, 0);
    }
    if (m_type == b2_staticBody) { if (m_fixtureList) m_world->IndexDirty(); }
    else if (m_fixtureList) m_world->m_movingDirty = true;
}

void b2Body::SetTransform(const b2Vec2& position, float32 angle)
{
    b2Assert(m_world->IsLocked() == false);
    m_xf.q.Set(angle);
    m_xf.p = position;
    m_sweep.c = b2Mul(m_xf, m_sweep.localCenter);
    m_sweep.a = angle;
    m_sweep.c0 = m_sweep.c;
    m_sweep.a0 = angle;
    SynchronizeFixtures();
}

void b2Body::ApplyForce(const b2Vec2& force, const b2Vec2& point, bool wake)
{
    if (m_type != b2_dynamicBody) return;
    if (wake && !m_awake) SetAwake(true);
    if (m_awake)
    {
        m_force += force;
        m_torque += b2Cross(point - m_sweep.c, force);
    }
}

void b2Body::ApplyForceToCenter(const b2Vec2& force, bool wake)
{
    if (m_type != b2_dynamicBody) return;
    if (wake && !m_awake) SetAwake(true);
    if (m_awake) m_force += force;
}

void b2Body::ApplyTorque(float32 torque, bool wake)
{
    if (m_type != b2_dynamicBody) return;
    if (wake && !m_awake) SetAwake(true);
    if (m_awake) m_torque += torque;
}

void b2Body::ApplyLinearImpulse(const b2Vec2& impulse, const b2Vec2& point, bool wake)
{
    if (m_type != b2_dynamicBody) return;
    if (wake && !m_awake) SetAwake(true);
    if (m_awake)
    {
        m_linearVelocity += m_invMass * impulse;
        m_angularVelocity += m_invI * b2Cross(point - m_sweep.c, impulse);
    }
}

void b2Body::ApplyAngularImpulse(float32 impulse, bool wake)
{
    if (m_type != b2_dynamicBody) return;
    if (wake && !m_awake) SetAwake(true);
    if (m_awake) m_angularVelocity += m_invI * impulse;
}

void b2Body::SetMassData(const b2MassData* massData)
{
    b2Assert(m_world->IsLocked() == false);
    if (m_type != b2_dynamicBody) return;
    m_invMass = 0.0f;
    m_I = 0.0f;
    m_invI = 0.0f;
    m_mass = massData->mass;
    if (m_mass <= 0.0f) m_mass = 1.0f;
    m_invMass = 1.0f / m_mass;
    if (massData->I > 0.0f && !m_fixedRotation)
    {
        m_I = massData->I - m_mass * b2Dot(massData->center, massData->center);
        b2Assert(m_I > 0.0f);
        m_invI = 1.0f / m_I;
    }
    const b2Vec2 oldCenter = m_sweep.c;
    m_sweep.localCenter = massData->center;
    m_sweep.c0 = m_sweep.c = b2Mul(m_xf, m_sweep.localCenter);
    m_linearVelocity += b2Cross(m_angularVelocity, m_sweep.c - oldCenter);
}

void b2Body::ResetMassData()
{
    if (m_fixtureList) ++m_world->m_fixtureVersion;     // (called after a shape is changed in place, too)
    m_mass = 0.0f;
    m_invMass = 0.0f;
    m_I = 0.0f;
    m_invI = 0.0f;
    m_sweep.localCenter.SetZero();
    if (m_type == b2_staticBody || m_type == b2_kinematicBody)
    {
        m_sweep.c0 = m_xf.p;
        m_sweep.c = m_xf.p;
        m_sweep.a0 = m_sweep.a;
        return;
    }
    b2Vec2 localCenter = b2Vec2_zero;
    for (b2Fixture* f = m_fixtureList; f; f = f->m_next)
    {
        if (f->m_density == 0.0f) continue;
        b2MassData massData;
        f->GetMassData(&massData);
        m_mass += massData.mass;
        localCenter += massData.mass * massData.center;
        m_I += massData.I;
    }
    if (m_mass > 0.0f)
    {
        m_invMass = 1.0f / m_mass;
        localCenter *= m_invMass;
    }
    else
    {
        m_mass = 1.0f;
        m_invMass = 1.0f;
    }
    if (m_I > 0.0f && !m_fixedRotation)
    {
        m_I -= m_mass * b2Dot(localCenter, localCenter);
        m_invI = 1.0f / m_I;
    }
    else
    {
        m_I = 0.0f;
        m_invI = 0.0f;
    }
    const b2Vec2 oldCenter = m_sweep.c;
    m_sweep.localCenter = localCenter;
    m_sweep.c0 = m_sweep.c = b2Mul(m_xf, m_sweep.localCenter);
    m_linearVelocity += b2Cross(m_angularVelocity, m_sweep.c - oldCenter);
}

void b2Body::SetType(b2BodyType type)
{
    if (m_type == type) return;
    std::vector<b2Fixture*>& moving = m_world->m_moving;
    for (b2Fixture* f = m_fixtureList; f; f = f->m_next)
    {
        moving.erase(std::remove(moving.begin(), moving.end(), f), moving.end());
        if (type != b2_staticBody) moving.push_back(f);
    }
    m_type = type;
    ResetMassData();
    if (m_type == b2_staticBody)
    {
        m_linearVelocity.SetZero();
        m_angularVelocity = 0.0f;
        m_sweep.a0 = m_sweep.a;
        m_sweep.c0 = m_sweep.c;
        SynchronizeFixtures();
    }
    SetAwake(true);
    m_force.SetZero();
    m_torque = 0.0f;
    if (m_fixtureList) m_world->IndexDirty();
}

void b2Body::SetAwake(bool flag)
{
    if (flag)
    {
        if (!m_awake)
        {
            m_awake = true;
            m_sleepTime = 0.0f;
        }
    }
    else
    {
        m_awake = false;
        m_sleepTime = 0.0f;
        m_linearVelocity.SetZero();
        m_angularVelocity = 0.0f;
        m_force.SetZero();
        m_torque = 0.0f;
    }
}

void b2Body::SetActive(bool flag)
{
    if (flag == m_active) return;
    m_active = flag;
    if (flag) SynchronizeFixtures();
    // (enemies and crates far from the view are switched on and off all the time: no fixtures)
    if (m_fixtureList) m_world->IndexDirty();
}

//=====================================================================================================================
// b2Contact (never made here)
//=====================================================================================================================

void b2Contact::GetWorldManifold(b2WorldManifold* worldManifold) const
{
    worldManifold->normal.SetZero();
    for (int32 i = 0; i < b2_maxManifoldPoints; ++i) worldManifold->points[i].SetZero();
}

//=====================================================================================================================
// b2World
//=====================================================================================================================

b2World::b2World(const b2Vec2& gravity) : m_gravity(gravity)
{
}

b2World::~b2World()
{
    b2Body* b = m_bodyList;
    while (b)
    {
        b2Body* next = b->m_next;
        delete b;
        b = next;
    }
}

b2Body* b2World::CreateBody(const b2BodyDef* def)
{
    b2Assert(IsLocked() == false);
    if (IsLocked()) return NULL;
    b2Body* b = new b2Body(def, this);
    b->m_prev = NULL;
    b->m_next = m_bodyList;
    if (m_bodyList) m_bodyList->m_prev = b;
    m_bodyList = b;
    ++m_bodyCount;
    return b;
}

void b2World::DestroyBody(b2Body* b)
{
    b2Assert(IsLocked() == false);
    if (IsLocked()) return;
    for (b2Fixture* f = b->m_fixtureList; f; f = f->m_next)
    {
        m_moving.erase(std::remove(m_moving.begin(), m_moving.end(), f), m_moving.end());
        --m_fixtureCount;
    }
    if (b->m_fixtureList) IndexDirty();
    if (b->m_prev) b->m_prev->m_next = b->m_next;
    if (b->m_next) b->m_next->m_prev = b->m_prev;
    if (b == m_bodyList) m_bodyList = b->m_next;
    --m_bodyCount;
    delete b;
}

void b2World::Step(float32 timeStep, int32, int32)
{
    IntegrateOnly(timeStep);
}

void b2World::IntegrateOnly(float32 h)
{
    m_locked = true;
    if (h > 0.0f)
    {
        const float32 linTolSqr = b2_linearSleepTolerance * b2_linearSleepTolerance;
        const float32 angTolSqr = b2_angularSleepTolerance * b2_angularSleepTolerance;
        for (b2Body* b = m_bodyList; b; b = b->m_next)
        {
            if (b->m_type == b2_staticBody || !b->m_awake || !b->m_active) continue;

            // (b2Island::Solve, one body)
            b2Vec2 c = b->m_sweep.c;
            float32 a = b->m_sweep.a;
            b2Vec2 v = b->m_linearVelocity;
            float32 w = b->m_angularVelocity;
            b->m_sweep.c0 = b->m_sweep.c;
            b->m_sweep.a0 = b->m_sweep.a;
            if (b->m_type == b2_dynamicBody)
            {
                v += h * (b->m_gravityScale * m_gravity + b->m_invMass * b->m_force);
                w += h * b->m_invI * b->m_torque;
                v *= 1.0f / (1.0f + h * b->m_linearDamping);
                w *= 1.0f / (1.0f + h * b->m_angularDamping);
            }
            b2Vec2 translation = h * v;
            if (b2Dot(translation, translation) > b2_maxTranslationSquared)
            {
                float32 ratio = b2_maxTranslation / translation.Length();
                v *= ratio;
            }
            float32 rotation = h * w;
            if (rotation * rotation > b2_maxRotationSquared)
            {
                float32 ratio = b2_maxRotation / b2Abs(rotation);
                w *= ratio;
            }
            c += h * v;
            a += h * w;
            b->m_sweep.c = c;
            b->m_sweep.a = a;
            b->m_linearVelocity = v;
            b->m_angularVelocity = w;
            b->SynchronizeTransform();

            if (m_allowSleep)
            {
                if (!b->m_autoSleep || w * w > angTolSqr || b2Dot(v, v) > linTolSqr)
                {
                    b->m_sleepTime = 0.0f;
                }
                else
                {
                    b->m_sleepTime += h;
                    if (b->m_sleepTime >= b2_timeToSleep) b->SetAwake(false);
                }
            }
            if (b->m_fixtureList) b->SynchronizeFixtures();
        }
    }
    if (m_clearForces) ClearForces();
    m_locked = false;
}

void b2World::ClearForces()
{
    for (b2Body* b = m_bodyList; b; b = b->m_next)
    {
        b->m_force.SetZero();
        b->m_torque = 0.0f;
    }
}

void b2World::BuildIndex() const
{
    m_indexDirty = false;
    m_gridWide.clear();
    // the still fixtures' fat boxes, in cells
    int32 x0 = 0x7FFFFFFF, y0 = 0x7FFFFFFF, x1 = -0x7FFFFFFF, y1 = -0x7FFFFFFF;
    for (const b2Body* b = m_bodyList; b; b = b->m_next)
    {
        if (b->m_type != b2_staticBody || !b->m_active) continue;
        for (const b2Fixture* f = b->m_fixtureList; f; f = f->m_next)
        {
            const b2AABB fat = Fat(f->m_aabb);
            if (IsTooWide(fat)) { m_gridWide.push_back(const_cast<b2Fixture*>(f)); continue; }
            x0 = std::min<int32>(x0, CellOf(fat.lowerBound.x)); x1 = std::max<int32>(x1, CellOf(fat.upperBound.x));
            y0 = std::min<int32>(y0, CellOf(fat.lowerBound.y)); y1 = std::max<int32>(y1, CellOf(fat.upperBound.y));
        }
    }
    m_gridItems.clear();
    if (x0 > x1)
    {
        m_gridW = m_gridH = 0;
        m_gridStart.assign(1, 0);
        return;
    }
    m_gridX0 = x0; m_gridY0 = y0;
    m_gridW = x1 - x0 + 1; m_gridH = y1 - y0 + 1;
    m_gridStart.assign((size_t)m_gridW * m_gridH + 1, 0);
    for (int pass = 0; pass < 2; ++pass)
    {
        for (const b2Body* b = m_bodyList; b; b = b->m_next)
        {
            if (b->m_type != b2_staticBody || !b->m_active) continue;
            for (b2Fixture* f = const_cast<b2Fixture*>(b->m_fixtureList); f; f = f->m_next)
            {
                const b2AABB fat = Fat(f->m_aabb);
                if (IsTooWide(fat)) continue;
                const int32 cx0 = CellOf(fat.lowerBound.x) - x0, cx1 = CellOf(fat.upperBound.x) - x0;
                const int32 cy0 = CellOf(fat.lowerBound.y) - y0, cy1 = CellOf(fat.upperBound.y) - y0;
                for (int32 y = cy0; y <= cy1; ++y)
                    for (int32 x = cx0; x <= cx1; ++x)
                    {
                        const size_t c = (size_t)y * m_gridW + x;
                        if (pass == 0) ++m_gridStart[c + 1];
                        else m_gridItems[--m_gridStart[c + 1]] = f;     // (filled from the end of its range)
                    }
            }
        }
        if (pass == 0)
        {
            for (size_t c = 1; c < m_gridStart.size(); ++c) m_gridStart[c] += m_gridStart[c - 1];
            m_gridItems.resize(m_gridStart.back());
        }
    }
    // (pass 1 counted each cell's end, m_gridStart[c + 1], down to its start)
    const size_t n = (size_t)m_gridW * m_gridH;
    for (size_t c = 0; c < n; ++c) m_gridStart[c] = m_gridStart[c + 1];
    m_gridStart[n] = (uint32)m_gridItems.size();
}

void b2World::BuildMovingBoxes() const
{
    if (!m_movingDirty) return;
    m_movingDirty = false;
    m_movingBoxes.clear();
    m_movingMaxWidth = 0.0f;
    for (b2Fixture* fx : m_moving)
    {
        const b2AABB fat = Fat(fx->m_aabb);
        m_movingBoxes.push_back(MovingBox{ fat.lowerBound.x, fat.lowerBound.y, fat.upperBound.x, fat.upperBound.y, fx });
        m_movingMaxWidth = std::max(m_movingMaxWidth, fat.upperBound.x - fat.lowerBound.x);
    }
    std::sort(m_movingBoxes.begin(), m_movingBoxes.end(), [](const MovingBox& p, const MovingBox& q) {
        return p.lx != q.lx ? p.lx < q.lx : p.fixture->m_createdSeq < q.fixture->m_createdSeq;
    });
}

bool b2World::AnyMovingIn(const b2AABB& aabb) const
{
    BuildMovingBoxes();
    auto it = std::lower_bound(m_movingBoxes.begin(), m_movingBoxes.end(), aabb.lowerBound.x - m_movingMaxWidth,
                               [](const MovingBox& p, float32 v) { return p.lx < v; });
    for (; it != m_movingBoxes.end() && it->lx <= aabb.upperBound.x; ++it)
    {
        if (it->ux < aabb.lowerBound.x || it->uy < aabb.lowerBound.y || it->ly > aabb.upperBound.y) continue;
        if (it->fixture->m_body->m_active) return true;
    }
    return false;
}

template<typename F>
void b2World::ForCandidates(const b2AABB& aabb, F&& f) const
{
    if (m_indexDirty) BuildIndex();
    BuildMovingBoxes();
    const uint32 stamp = ++m_queryStamp;
    // (a callback may change the world: collect first)
    m_candidates.clear();
    if (m_gridW > 0)
    {
        const int32 x0 = std::max<int32>(CellOf(aabb.lowerBound.x) - m_gridX0, 0), x1 = std::min<int32>(CellOf(aabb.upperBound.x) - m_gridX0, m_gridW - 1);
        const int32 y0 = std::max<int32>(CellOf(aabb.lowerBound.y) - m_gridY0, 0), y1 = std::min<int32>(CellOf(aabb.upperBound.y) - m_gridY0, m_gridH - 1);
        for (int32 y = y0; y <= y1; ++y)
            for (int32 x = x0; x <= x1; ++x)
            {
                const size_t c = (size_t)y * m_gridW + x;
                for (uint32 i = m_gridStart[c]; i < m_gridStart[c + 1]; ++i)
                {
                    b2Fixture* fx = m_gridItems[i];
                    if (fx->m_queryStamp == stamp) continue;
                    fx->m_queryStamp = stamp;
                    if (b2TestOverlap(Fat(fx->m_aabb), aabb)) m_candidates.push_back(fx);
                }
            }
    }
    for (b2Fixture* fx : m_gridWide)
    {
        if (fx->m_queryStamp == stamp) continue;
        fx->m_queryStamp = stamp;
        if (b2TestOverlap(Fat(fx->m_aabb), aabb)) m_candidates.push_back(fx);
    }
    if (!m_movingBoxes.empty())
    {
        // boxes whose left edge is within [query left - widest, query right]
        const float32 from = aabb.lowerBound.x - m_movingMaxWidth;
        auto it = std::lower_bound(m_movingBoxes.begin(), m_movingBoxes.end(), from,
                                   [](const MovingBox& p, float32 v) { return p.lx < v; });
        for (; it != m_movingBoxes.end() && it->lx <= aabb.upperBound.x; ++it)
        {
            if (it->ux < aabb.lowerBound.x || it->uy < aabb.lowerBound.y || it->ly > aabb.upperBound.y) continue;
            b2Fixture* fx = it->fixture;
            if (!fx->m_body->m_active || fx->m_queryStamp == stamp) continue;
            fx->m_queryStamp = stamp;
            m_candidates.push_back(fx);
        }
    }
    if (m_candidates.empty()) return;
    std::vector<b2Fixture*> found;
    found.swap(m_candidates);
    for (b2Fixture* fx : found)
    {
        if (!f(fx)) break;
    }
    if (m_candidates.empty()) { found.clear(); m_candidates.swap(found); }
}

void b2World::QueryAABB(b2QueryCallback* callback, const b2AABB& aabb) const
{
    ForCandidates(aabb, [&](b2Fixture* fx) { return callback->ReportFixture(fx); });
}

void b2World::RayCast(b2RayCastCallback* callback, const b2Vec2& point1, const b2Vec2& point2) const
{
    b2AABB box;
    box.lowerBound = b2Min(point1, point2);
    box.upperBound = b2Max(point1, point2);
    float32 maxFraction = 1.0f;
    ForCandidates(box, [&](b2Fixture* fx) {
        b2RayCastInput input;
        input.p1 = point1;
        input.p2 = point2;
        input.maxFraction = maxFraction;
        b2RayCastOutput output;
        if (!fx->RayCast(&output, input, 0)) return true;
        const float32 fraction = output.fraction;
        const b2Vec2 point = (1.0f - fraction) * point1 + fraction * point2;
        const float32 value = callback->ReportFixture(fx, point, output.normal, fraction);
        if (value == 0.0f) return false;      // (terminate)
        if (value > 0.0f && value < maxFraction) maxFraction = value;
        return true;
    });
}

#endif
