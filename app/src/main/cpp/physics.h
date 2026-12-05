// Cheet's Demise — physics wrapper around Jolt
#pragma once
#include "core.h"
#include <mutex>
#include <memory>

enum class PMat : uint8_t { Concrete, Metal, SheetMetal, Wood, Ceramic, Soft, Plastic, Glass, Rubber, Fabric, Tile };
enum Layer : uint16_t { L_STATIC = 0, L_MOVING = 1, L_HELD = 2, L_DEBRIS = 3, L_TRIGGER = 4, L_COUNT = 5 };

using BodyHandle = uint32_t;  // Jolt BodyID raw value
constexpr BodyHandle kNoBody = 0xffffffff;

struct ShapeDesc {               // simple compound description
    enum Kind { Box, Sphere, Capsule, Cylinder } kind = Box;
    Vec3 half{.1f, .1f, .1f};    // box half extents; sphere: half.x radius; capsule/cylinder: half.x radius, half.y half-height (along local Y)
    Pose local{};
};

struct Impact { BodyHandle a, b; Vec3 point, normal; float speed; };
struct RayHit { BodyHandle body = kNoBody; Vec3 point, normal; float frac = 1; };

struct PhysicsImpl;
struct Physics {
    std::unique_ptr<PhysicsImpl> impl;
    Physics(); ~Physics();
    void Init();
    void Step(float dt);
    BodyHandle AddStatic(const std::vector<ShapeDesc>& shapes, const Pose& pose, PMat m, uint64_t user = 0);
    BodyHandle AddStaticBox(const Vec3& c, const Vec3& half, PMat m, const Quat& q = {});
    BodyHandle AddDynamic(const std::vector<ShapeDesc>& shapes, const Pose& pose, float mass, PMat m, uint64_t user, Layer layer = L_MOVING, float friction = 0.6f, float restitution = 0.15f);
    BodyHandle AddKinematic(const std::vector<ShapeDesc>& shapes, const Pose& pose, PMat m, uint64_t user);
    BodyHandle AddTriggerBox(const Vec3& c, const Vec3& half, uint64_t user);
    void Remove(BodyHandle b);
    Pose GetPose(BodyHandle b) const;
    Vec3 GetCOM(BodyHandle b) const;
    void SetPose(BodyHandle b, const Pose& p, bool activate = true);
    void MoveKinematic(BodyHandle b, const Pose& target, float dt);
    Vec3 LinVel(BodyHandle b) const; Vec3 AngVel(BodyHandle b) const;
    void SetVel(BodyHandle b, const Vec3& lin, const Vec3& ang);
    void AddImpulse(BodyHandle b, const Vec3& imp, const Vec3& at);
    void SetLayer(BodyHandle b, Layer l);
    void SetGravityFactor(BodyHandle b, float g);
    void SetMotionDynamic(BodyHandle b, bool dynamic);
    float Mass(BodyHandle b) const;
    uint64_t User(BodyHandle b) const;
    PMat Material(BodyHandle b) const;
    bool Valid(BodyHandle b) const;
    bool Sleeping(BodyHandle b) const;
    bool RayCast(const Vec3& from, const Vec3& to, RayHit& hit, BodyHandle ignore = kNoBody, bool includeHeld = false) const;
    bool OverlapSphere(const Vec3& c, float r, std::vector<BodyHandle>& out) const;
    // constraints
    uint32_t Hinge(BodyHandle a, BodyHandle b, const Vec3& pivot, const Vec3& axis, float minA, float maxA, float friction = 0.f);
    uint32_t Slider(BodyHandle a, BodyHandle b, const Vec3& axis, float minD, float maxD, float friction = 0.f);
    void SetHingeMotor(uint32_t c, bool on, float targetAngle, float freq = 4.f);
    float HingeAngle(uint32_t c) const;
    void SetSliderLimits(uint32_t c, float mn, float mx);
    // impacts gathered during Step()
    std::vector<Impact> TakeImpacts();
    // player capsule
    void CreateCharacter(const Vec3& feet, float radius, float height);
    void SetCharacterHeight(float height);
    // desired horizontal velocity; returns new feet position. Handles steps (<= stepUp) and gravity
    Vec3 MoveCharacter(const Vec3& desiredVel, float dt, bool& grounded);
    Vec3 CharacterFeet() const;
    void TeleportCharacter(const Vec3& feet);
};
