#include "physics.h"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSettings.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/StaticCompoundShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <Jolt/Physics/Constraints/SliderConstraint.h>
#include <unordered_map>
#include <thread>

using namespace JPH;
static inline JPH::Vec3 J(const ::Vec3& v) { return JPH::Vec3(v.x, v.y, v.z); }
static inline JPH::Quat J(const ::Quat& q) { return JPH::Quat(q.x, q.y, q.z, q.w).Normalized(); }
static inline ::Vec3 G(JPH::Vec3Arg v) { return ::Vec3(v.GetX(), v.GetY(), v.GetZ()); }
static inline ::Quat G(JPH::QuatArg q) { return ::Quat{q.GetX(), q.GetY(), q.GetZ(), q.GetW()}; }

namespace {
constexpr BroadPhaseLayer BP_STATIC(0), BP_MOVING(1);
class BPImpl final : public BroadPhaseLayerInterface {
public:
    uint GetNumBroadPhaseLayers() const override { return 2; }
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer l) const override { return l == L_STATIC ? BP_STATIC : BP_MOVING; }
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer) const override { return "layer"; }
#endif
};
class OvB final : public ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(ObjectLayer l, BroadPhaseLayer b) const override { return l == L_STATIC ? b == BP_MOVING : true; }
};
class OPair final : public ObjectLayerPairFilter {
public:
    bool ShouldCollide(ObjectLayer a, ObjectLayer b) const override {
        if (a == L_STATIC && b == L_STATIC) return false;
        if (a == L_TRIGGER || b == L_TRIGGER) return a != L_STATIC && b != L_STATIC && a != b;
        if (a == L_DEBRIS && b == L_DEBRIS) return false;
        return true;
    }
};
// filters for the player capsule / ray queries
class CharLayerFilter final : public ObjectLayerFilter {
public:
    bool ShouldCollide(ObjectLayer l) const override { return l == L_STATIC || l == L_MOVING; }
};
class RayLayerFilter final : public ObjectLayerFilter {
public:
    bool held = false;
    bool ShouldCollide(ObjectLayer l) const override { return l != L_TRIGGER && (held || l != L_HELD); }
};
} // namespace

struct PhysicsImpl : public ContactListener {
    BPImpl bp; OvB ovb; OPair pair;
    std::unique_ptr<TempAllocatorImpl> temp; std::unique_ptr<JobSystemThreadPool> jobs;
    PhysicsSystem sys;
    std::unordered_map<uint32_t, PMat> mats;
    std::vector<Ref<Constraint>> constraints;
    std::mutex mtx; std::vector<Impact> impacts;
    Ref<CharacterVirtual> character; float charRadius = .25f;
    BodyID anchor;
    float acc = 0;

    void OnContactAdded(const Body& b1, const Body& b2, const ContactManifold& m, ContactSettings&) override {
        if (b1.IsSensor() || b2.IsSensor()) return;
        RVec3 p = m.GetWorldSpaceContactPointOn1(0);
        JPH::Vec3 rel = b1.GetPointVelocity(p) - b2.GetPointVelocity(p);
        float sp = rel.Dot(m.mWorldSpaceNormal);
        if (sp < 0.35f) return;
        std::lock_guard<std::mutex> lk(mtx);
        if (impacts.size() < 256) impacts.push_back({b1.GetID().GetIndexAndSequenceNumber(), b2.GetID().GetIndexAndSequenceNumber(), G(JPH::Vec3(p)), G(m.mWorldSpaceNormal), sp});
    }
};

Physics::Physics() {}
Physics::~Physics() {}

static RefConst<Shape> BuildShape(const std::vector<ShapeDesc>& shapes) {
    auto one = [](const ShapeDesc& d) -> RefConst<Shape> {
        Ref<Shape> s;
        switch (d.kind) {
            case ShapeDesc::Box: s = new BoxShape(J(d.half), std::min(0.02f, std::min(d.half.x, std::min(d.half.y, d.half.z)) * 0.5f)); break;
            case ShapeDesc::Sphere: s = new SphereShape(d.half.x); break;
            case ShapeDesc::Capsule: s = new CapsuleShape(d.half.y, d.half.x); break;
            case ShapeDesc::Cylinder: s = new CylinderShape(d.half.y, d.half.x, std::min(0.02f, d.half.x * .5f)); break;
        }
        return s;
    };
    if (shapes.size() == 1 && Length(shapes[0].local.p) < 1e-6f && std::fabs(shapes[0].local.q.w) > 0.99999f) return one(shapes[0]);
    StaticCompoundShapeSettings cs;
    for (auto& d : shapes) cs.AddShape(J(d.local.p), J(d.local.q), one(d));
    auto r = cs.Create();
    if (r.HasError()) { LOGE("compound shape error: %s", r.GetError().c_str()); return new SphereShape(0.05f); }
    return r.Get();
}

void Physics::Init() {
    RegisterDefaultAllocator();
    Factory::sInstance = new Factory();
    RegisterTypes();
    impl = std::make_unique<PhysicsImpl>();
    impl->temp = std::make_unique<TempAllocatorImpl>(16 * 1024 * 1024);
    int threads = std::max(1, std::min(3, (int)std::thread::hardware_concurrency() - 2));
    impl->jobs = std::make_unique<JobSystemThreadPool>(cMaxPhysicsJobs, cMaxPhysicsBarriers, threads);
    impl->sys.Init(2048, 0, 4096, 2048, impl->bp, impl->ovb, impl->pair);
    impl->sys.SetContactListener(impl.get());
    PhysicsSettings ps = impl->sys.GetPhysicsSettings(); ps.mPointVelocitySleepThreshold = 0.05f; impl->sys.SetPhysicsSettings(ps);
    impl->anchor = BodyID(AddStaticBox({0, -50, 0}, {.1f, .1f, .1f}, PMat::Concrete));
}

void Physics::Step(float dt) {
    impl->acc += std::min(dt, 0.05f);
    const float h = 1.f / 90.f; int n = 0;
    while (impl->acc >= h && n < 4) { impl->sys.Update(h, 1, impl->temp.get(), impl->jobs.get()); impl->acc -= h; n++; }
    if (n == 4) impl->acc = 0;
}

BodyHandle Physics::AddStatic(const std::vector<ShapeDesc>& shapes, const Pose& pose, PMat m, uint64_t user) {
    BodyCreationSettings s(BuildShape(shapes), RVec3(J(pose.p)), J(pose.q), EMotionType::Static, L_STATIC);
    s.mUserData = user; s.mFriction = 0.8f;
    BodyID id = impl->sys.GetBodyInterface().CreateAndAddBody(s, EActivation::DontActivate);
    impl->mats[id.GetIndexAndSequenceNumber()] = m; return id.GetIndexAndSequenceNumber();
}
BodyHandle Physics::AddStaticBox(const ::Vec3& c, const ::Vec3& half, PMat m, const ::Quat& q) {
    ShapeDesc d; d.half = half; return AddStatic({d}, {c, q}, m);
}
BodyHandle Physics::AddDynamic(const std::vector<ShapeDesc>& shapes, const Pose& pose, float mass, PMat m, uint64_t user, Layer layer, float friction, float restitution) {
    BodyCreationSettings s(BuildShape(shapes), RVec3(J(pose.p)), J(pose.q), EMotionType::Dynamic, layer);
    s.mUserData = user; s.mFriction = friction; s.mRestitution = restitution; s.mAllowDynamicOrKinematic = true;
    s.mOverrideMassProperties = EOverrideMassProperties::CalculateInertia; s.mMassPropertiesOverride.mMass = mass;
    s.mMotionQuality = mass < 2.f ? EMotionQuality::LinearCast : EMotionQuality::Discrete;
    s.mLinearDamping = 0.05f; s.mAngularDamping = 0.08f;
    BodyID id = impl->sys.GetBodyInterface().CreateAndAddBody(s, EActivation::Activate);
    impl->mats[id.GetIndexAndSequenceNumber()] = m; return id.GetIndexAndSequenceNumber();
}
BodyHandle Physics::AddKinematic(const std::vector<ShapeDesc>& shapes, const Pose& pose, PMat m, uint64_t user) {
    BodyCreationSettings s(BuildShape(shapes), RVec3(J(pose.p)), J(pose.q), EMotionType::Kinematic, L_MOVING);
    s.mUserData = user;
    BodyID id = impl->sys.GetBodyInterface().CreateAndAddBody(s, EActivation::Activate);
    impl->mats[id.GetIndexAndSequenceNumber()] = m; return id.GetIndexAndSequenceNumber();
}
BodyHandle Physics::AddTriggerBox(const ::Vec3& c, const ::Vec3& half, uint64_t user) {
    BodyCreationSettings s(new BoxShape(J(half)), RVec3(J(c)), JPH::Quat::sIdentity(), EMotionType::Kinematic, L_TRIGGER);
    s.mIsSensor = true; s.mUserData = user;
    return impl->sys.GetBodyInterface().CreateAndAddBody(s, EActivation::Activate).GetIndexAndSequenceNumber();
}
void Physics::Remove(BodyHandle b) { auto& bi = impl->sys.GetBodyInterface(); BodyID id(b); bi.RemoveBody(id); bi.DestroyBody(id); impl->mats.erase(b); }
Pose Physics::GetPose(BodyHandle b) const { RVec3 p; JPH::Quat q; impl->sys.GetBodyInterface().GetPositionAndRotation(BodyID(b), p, q); return {G(JPH::Vec3(p)), G(q)}; }
::Vec3 Physics::GetCOM(BodyHandle b) const { return G(JPH::Vec3(impl->sys.GetBodyInterface().GetCenterOfMassPosition(BodyID(b)))); }
void Physics::SetPose(BodyHandle b, const Pose& p, bool act) { impl->sys.GetBodyInterface().SetPositionAndRotation(BodyID(b), RVec3(J(p.p)), J(p.q), act ? EActivation::Activate : EActivation::DontActivate); }
void Physics::MoveKinematic(BodyHandle b, const Pose& t, float dt) { impl->sys.GetBodyInterface().MoveKinematic(BodyID(b), RVec3(J(t.p)), J(t.q), std::max(dt, 1e-3f)); }
::Vec3 Physics::LinVel(BodyHandle b) const { return G(impl->sys.GetBodyInterface().GetLinearVelocity(BodyID(b))); }
::Vec3 Physics::AngVel(BodyHandle b) const { return G(impl->sys.GetBodyInterface().GetAngularVelocity(BodyID(b))); }
void Physics::SetVel(BodyHandle b, const ::Vec3& l, const ::Vec3& a) { impl->sys.GetBodyInterface().SetLinearAndAngularVelocity(BodyID(b), J(l), J(a)); }
void Physics::AddImpulse(BodyHandle b, const ::Vec3& imp, const ::Vec3& at) { impl->sys.GetBodyInterface().AddImpulse(BodyID(b), J(imp), RVec3(J(at))); }
void Physics::SetLayer(BodyHandle b, Layer l) { impl->sys.GetBodyInterface().SetObjectLayer(BodyID(b), l); }
void Physics::SetGravityFactor(BodyHandle b, float g) { impl->sys.GetBodyInterface().SetGravityFactor(BodyID(b), g); }
void Physics::SetMotionDynamic(BodyHandle b, bool d) { impl->sys.GetBodyInterface().SetMotionType(BodyID(b), d ? EMotionType::Dynamic : EMotionType::Kinematic, EActivation::Activate); }
float Physics::Mass(BodyHandle b) const {
    BodyLockRead lock(impl->sys.GetBodyLockInterface(), BodyID(b));
    if (!lock.Succeeded() || !lock.GetBody().GetMotionPropertiesUnchecked()) return 0;
    float inv = lock.GetBody().GetMotionPropertiesUnchecked()->GetInverseMass(); return inv > 0 ? 1.f / inv : 0;
}
uint64_t Physics::User(BodyHandle b) const { return impl->sys.GetBodyInterface().GetUserData(BodyID(b)); }
PMat Physics::Material(BodyHandle b) const { auto it = impl->mats.find(b); return it == impl->mats.end() ? PMat::Concrete : it->second; }
bool Physics::Valid(BodyHandle b) const { return b != kNoBody && impl->sys.GetBodyInterface().IsAdded(BodyID(b)); }
bool Physics::Sleeping(BodyHandle b) const { return !impl->sys.GetBodyInterface().IsActive(BodyID(b)); }

bool Physics::RayCast(const ::Vec3& from, const ::Vec3& to, RayHit& hit, BodyHandle ignore, bool includeHeld) const {
    RRayCast ray{RVec3(J(from)), J(to - from)}; RayCastResult r;
    RayLayerFilter lf; lf.held = includeHeld;
    IgnoreSingleBodyFilter bf(ignore == kNoBody ? BodyID() : BodyID(ignore));
    if (!impl->sys.GetNarrowPhaseQuery().CastRay(ray, r, BroadPhaseLayerFilter(), lf, bf)) return false;
    hit.body = r.mBodyID.GetIndexAndSequenceNumber(); hit.frac = r.mFraction;
    RVec3 p = ray.GetPointOnRay(r.mFraction); hit.point = G(JPH::Vec3(p));
    BodyLockRead lock(impl->sys.GetBodyLockInterface(), r.mBodyID);
    if (lock.Succeeded()) hit.normal = G(lock.GetBody().GetWorldSpaceSurfaceNormal(r.mSubShapeID2, p));
    return true;
}
bool Physics::OverlapSphere(const ::Vec3& c, float r, std::vector<BodyHandle>& out) const {
    AllHitCollisionCollector<CollideShapeBodyCollector> col;
    impl->sys.GetBroadPhaseQuery().CollideSphere(J(c), r, col);
    for (auto& h : col.mHits) out.push_back(h.GetIndexAndSequenceNumber());
    return !out.empty();
}

uint32_t Physics::Hinge(BodyHandle a, BodyHandle b, const ::Vec3& pivot, const ::Vec3& axis, float mn, float mx, float friction) {
    HingeConstraintSettings s; s.mSpace = EConstraintSpace::WorldSpace;
    s.mPoint1 = s.mPoint2 = RVec3(J(pivot)); s.mHingeAxis1 = s.mHingeAxis2 = J(Normalize(axis));
    ::Vec3 n = Normalize(Cross(axis, std::fabs(axis.y) < .9f ? ::Vec3(0, 1, 0) : ::Vec3(1, 0, 0)));
    s.mNormalAxis1 = s.mNormalAxis2 = J(n); s.mLimitsMin = mn; s.mLimitsMax = mx; s.mMaxFrictionTorque = friction;
    BodyID ia = a == kNoBody ? impl->anchor : BodyID(a);
    Ref<Constraint> c = impl->sys.GetBodyInterface().CreateConstraint(&s, ia, BodyID(b));
    impl->sys.AddConstraint(c); impl->constraints.push_back(c); return (uint32_t)impl->constraints.size() - 1;
}
uint32_t Physics::Slider(BodyHandle a, BodyHandle b, const ::Vec3& axis, float mn, float mx, float friction) {
    SliderConstraintSettings s; s.mAutoDetectPoint = true; s.SetSliderAxis(J(Normalize(axis)));
    s.mLimitsMin = mn; s.mLimitsMax = mx; s.mMaxFrictionForce = friction;
    BodyID ia = a == kNoBody ? impl->anchor : BodyID(a);
    Ref<Constraint> c = impl->sys.GetBodyInterface().CreateConstraint(&s, ia, BodyID(b));
    impl->sys.AddConstraint(c); impl->constraints.push_back(c); return (uint32_t)impl->constraints.size() - 1;
}
void Physics::SetHingeMotor(uint32_t ci, bool on, float target, float freq) {
    auto* h = static_cast<HingeConstraint*>(impl->constraints[ci].GetPtr());
    h->GetMotorSettings().mSpringSettings.mFrequency = freq; h->GetMotorSettings().mSpringSettings.mDamping = 1.f;
    h->SetMotorState(on ? EMotorState::Position : EMotorState::Off); h->SetTargetAngle(target);
    impl->sys.GetBodyInterface().ActivateBody(h->GetBody2()->GetID());
}
float Physics::HingeAngle(uint32_t ci) const { return static_cast<HingeConstraint*>(impl->constraints[ci].GetPtr())->GetCurrentAngle(); }
void Physics::SetSliderLimits(uint32_t ci, float mn, float mx) { static_cast<SliderConstraint*>(impl->constraints[ci].GetPtr())->SetLimits(mn, mx); }

std::vector<Impact> Physics::TakeImpacts() { std::lock_guard<std::mutex> lk(impl->mtx); std::vector<Impact> r; r.swap(impl->impacts); return r; }

void Physics::CreateCharacter(const ::Vec3& feet, float radius, float height) {
    impl->charRadius = radius;
    float halfH = std::max(0.05f, (height - 2 * radius) * .5f);
    CharacterVirtualSettings s;
    s.mShape = RotatedTranslatedShapeSettings(JPH::Vec3(0, halfH + radius, 0), JPH::Quat::sIdentity(), new CapsuleShape(halfH, radius)).Create().Get();
    s.mMaxSlopeAngle = DegreesToRadians(50.f); s.mSupportingVolume = Plane(JPH::Vec3::sAxisY(), -radius);
    s.mMass = 75.f; s.mMaxStrength = 60.f; s.mCharacterPadding = 0.02f; s.mPenetrationRecoverySpeed = 1.f; s.mPredictiveContactDistance = 0.1f;
    impl->character = new CharacterVirtual(&s, RVec3(J(feet)), JPH::Quat::sIdentity(), 0, &impl->sys);
}
void Physics::SetCharacterHeight(float height) {
    if (!impl->character) return;
    float r = impl->charRadius, halfH = std::max(0.05f, (height - 2 * r) * .5f);
    RefConst<Shape> sh = RotatedTranslatedShapeSettings(JPH::Vec3(0, halfH + r, 0), JPH::Quat::sIdentity(), new CapsuleShape(halfH, r)).Create().Get();
    CharLayerFilter lf;
    impl->character->SetShape(sh, 1.5f * impl->sys.GetPhysicsSettings().mPenetrationSlop, BroadPhaseLayerFilter(), lf, BodyFilter(), ShapeFilter(), *impl->temp);
}
::Vec3 Physics::MoveCharacter(const ::Vec3& desired, float dt, bool& grounded) {
    auto& c = *impl->character;
    c.UpdateGroundVelocity();
    JPH::Vec3 v = c.GetLinearVelocity();
    bool onGround = c.GetGroundState() == CharacterBase::EGroundState::OnGround;
    float vy = onGround ? 0.f : v.GetY() - 9.81f * dt;
    c.SetLinearVelocity(JPH::Vec3(desired.x, vy, desired.z));
    CharacterVirtual::ExtendedUpdateSettings us;
    us.mWalkStairsStepUp = JPH::Vec3(0, 0.3f, 0); us.mStickToFloorStepDown = JPH::Vec3(0, -0.35f, 0);
    CharLayerFilter lf;
    c.ExtendedUpdate(std::max(dt, 1e-4f), JPH::Vec3(0, -9.81f, 0), us, BroadPhaseLayerFilter(), lf, BodyFilter(), ShapeFilter(), *impl->temp);
    grounded = c.GetGroundState() == CharacterBase::EGroundState::OnGround;
    return G(JPH::Vec3(c.GetPosition()));
}
::Vec3 Physics::CharacterFeet() const { return G(JPH::Vec3(impl->character->GetPosition())); }
void Physics::TeleportCharacter(const ::Vec3& f) { impl->character->SetPosition(RVec3(J(f))); impl->character->SetLinearVelocity(JPH::Vec3::sZero()); }
