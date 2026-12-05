// Articulated hands: mesh, forward kinematics, input poses, grip poses and finger contact.
#include "gameclass.h"

namespace {
// canonical right hand: wrist at origin, fingers along -Z, palm facing -Y, thumb toward -X
struct FingerDef { Vec3 knuckle; float len[3]; float radius; float splay; };
const FingerDef kFingers[4] = {
    {{-0.027f, 0.002f, -0.088f}, {0.043f, 0.025f, 0.021f}, 0.0093f, -0.10f},
    {{-0.008f, 0.004f, -0.093f}, {0.047f, 0.028f, 0.022f}, 0.0096f, -0.02f},
    {{0.011f, 0.002f, -0.089f}, {0.044f, 0.026f, 0.021f}, 0.0091f, 0.06f},
    {{0.028f, -0.003f, -0.079f}, {0.034f, 0.020f, 0.018f}, 0.0080f, 0.14f},
};
const Vec3 kThumbBase{-0.024f, -0.010f, -0.026f};
const float kThumbLen[3] = {0.044f, 0.032f, 0.027f};
const float kMaxFlex[3] = {Rad(88), Rad(100), Rad(70)};
const float kThumbFlex[3] = {Rad(35), Rad(55), Rad(75)};
// grip frame (OpenXR grip pose) from canonical hand frame, derived for a natural controller hold
Pose GripFromHand() {
    Pose p; p.q = LookRotation({0, -0.866f, -0.5f}, {1, 0, 0}); p.p = {0.035f, 0.058f, 0.038f};
    return p;
}
const Color kSkins[4] = {Hex(0xe0b48c), Hex(0xc68e64), Hex(0x8d5a3b), Hex(0x5c3a26)};

float SdShape(const ShapeDesc& d, const Vec3& pw) {
    Vec3 p = d.local.Inverse() * pw;
    switch (d.kind) {
        case ShapeDesc::Box: { Vec3 q{std::fabs(p.x) - d.half.x, std::fabs(p.y) - d.half.y, std::fabs(p.z) - d.half.z};
            Vec3 mq{std::max(q.x, 0.f), std::max(q.y, 0.f), std::max(q.z, 0.f)}; return Length(mq) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.f); }
        case ShapeDesc::Sphere: return Length(p) - d.half.x;
        case ShapeDesc::Capsule: { float y = Clamp(p.y, -d.half.y, d.half.y); return Length(p - Vec3(0, y, 0)) - d.half.x; }
        case ShapeDesc::Cylinder: { float r = std::sqrt(p.x * p.x + p.z * p.z) - d.half.x, h = std::fabs(p.y) - d.half.y;
            return std::min(std::max(r, h), 0.f) + std::sqrt(std::max(r, 0.f) * std::max(r, 0.f) + std::max(h, 0.f) * std::max(h, 0.f)); }
    }
    return 1;
}
}

// forward kinematics for one finger in canonical hand space. joints[0..3] = MCP, PIP, DIP, tip frames
static void FingerChain(int f, const HandShape& s, Pose out[4]) {
    Pose cur;
    if (f < 4) {
        const auto& d = kFingers[f];
        cur.p = d.knuckle; cur.q = Quat::AxisAngle({0, 1, 0}, -(d.splay + s.spread[f]));
        for (int j = 0; j < 3; j++) {
            cur.q = cur.q * Quat::AxisAngle({1, 0, 0}, -s.curl[f * 3 + j] * kMaxFlex[j]);
            out[j] = cur; cur.p = cur.p + cur.q * Vec3(0, 0, -d.len[j]);
        }
        out[3] = cur;
    } else {
        // thumb: base aims forward/left/down, opposition rolls it under the palm
        Quat base = LookRotation(Normalize(Vec3(-0.55f, -0.30f, -0.78f)), {0.2f, 1, 0.3f});
        base = Quat::AxisAngle({0, 0, 1}, -s.thumbOpp * Rad(55)) * base;
        cur.p = kThumbBase; cur.q = base * Quat::AxisAngle({0, 1, 0}, s.spread[4]);
        for (int j = 0; j < 3; j++) {
            cur.q = cur.q * Quat::AxisAngle(Normalize(Vec3(0.35f, 1, 0)), s.curl[12 + j] * kThumbFlex[j] * 0.55f) * Quat::AxisAngle({1, 0, 0}, -s.curl[12 + j] * kThumbFlex[j]);
            out[j] = cur; cur.p = cur.p + cur.q * Vec3(0, 0, -kThumbLen[j]);
        }
        out[3] = cur;
    }
}

void Game::BuildHandMesh() {
    MeshBuilder b; Surf skin = S(0xffffff, M_SKIN, .65f); skin.c = kSkins[set.skinTone & 3];
    Surf nail = skin; nail.c = Mix(skin.c, Hex(0xf0d8d0), .5f); nail.rough = .3f;
    Surf sleeve = S(0x2d3440, M_FABRIC, .9f); Surf cuff = S(0x252b35, M_FABRIC, .9f);
    // bone 0: palm, wrist, sleeve (canonical frame)
    b.bone = 0;
    b.RoundBox({0.001f, -0.004f, -0.047f}, {0.041f, 0.0135f, 0.047f}, 0.012f, skin);
    b.Sphere({-0.019f, -0.014f, -0.032f}, 0.019f, skin, 8, {1.f, .55f, 1.4f});        // thenar pad
    b.Sphere({0.022f, -0.013f, -0.05f}, 0.017f, skin, 8, {1.f, .45f, 1.6f});          // hypothenar pad
    for (int f = 0; f < 4; f++) b.Sphere(kFingers[f].knuckle + Vec3(0, 0.004f, 0.004f), kFingers[f].radius * 1.05f, skin, 6);
    b.Cylinder({0, -0.002f, 0.012f}, {0, -0.002f, -0.012f}, 0.028f, 0.034f, skin, 14, false);
    { size_t s0 = b.v.size(); b.Cylinder({0, -0.002f, 0.07f}, {0, -0.002f, 0.008f}, 0.03f, 0.027f, skin, 14, false);
      for (size_t i = s0; i < b.v.size(); i++) { b.v[i].px *= 1.25f; b.v[i].py *= 0.82f; } }
    // sleeve: ends naturally at the wrist with a thicker cuff
    { size_t s0 = b.v.size(); b.Cylinder({0, -0.002f, 0.17f}, {0, -0.002f, 0.045f}, 0.045f, 0.041f, sleeve, 16, true);
      b.Torus({0, -0.002f, 0.046f}, {0, 0, 1}, 0.040f, 0.0055f, cuff, 18, 6);
      for (size_t i = s0; i < b.v.size(); i++) { b.v[i].px *= 1.18f; b.v[i].py *= 0.9f; } }
    // fingers: bones 1..12 (3 per finger), thumb 13..15. geometry in bone-local space
    for (int f = 0; f < 5; f++) for (int j = 0; j < 3; j++) {
        b.bone = (uint8_t)(1 + f * 3 + j);
        float len = f < 4 ? kFingers[f].len[j] : kThumbLen[j];
        float r = (f < 4 ? kFingers[f].radius : 0.0115f) * (1.f - j * 0.09f);
        float r2 = r * 0.93f;
        b.Capsule({0, 0, 0}, {0, 0, -len + (j == 2 ? r2 * .6f : 0)}, j == 2 ? r2 : r, skin, 10);
        if (j == 2) b.RoundBox({0, r2 * 0.62f, -len * 0.62f}, {r2 * 0.62f, 0.0012f, len * 0.33f}, 0.0011f, nail, {}, 1);
    }
    handMesh = std::make_shared<Mesh>(); handMesh->Upload(b);
}

HandShape Game::InputShape(const Hand& h, const HandInput& hi) const {
    HandShape s;
    float g = Smooth(hi.squeeze), t = hi.trigger;
    for (int f = 1; f < 4; f++) for (int j = 0; j < 3; j++) s.curl[f * 3 + j] = Lerp(0.18f + 0.04f * f, 0.98f, g) * (j == 2 ? .8f : 1.f);
    // index: extended (point) when the trigger is not touched, otherwise follows the trigger
    float idx = hi.triggerTouch ? Lerp(0.32f, 0.95f, t) : 0.04f;
    for (int j = 0; j < 3; j++) s.curl[j] = idx * (j == 0 ? 1.f : 0.9f);
    // thumb: thumbs-up when lifted off the controller, rests on the face buttons otherwise
    bool fist = g > 0.8f && t > 0.8f;
    if (!hi.thumbTouch) { s.curl[12] = 0.f; s.curl[13] = 0.f; s.curl[14] = 0.f; s.thumbOpp = 0.05f; s.spread[4] = -0.2f; }
    else { s.curl[12] = fist ? .7f : .3f; s.curl[13] = fist ? .8f : .35f; s.curl[14] = fist ? .6f : .25f; s.thumbOpp = fist ? .9f : .55f; }
    for (int f = 0; f < 4; f++) s.spread[f] = (1 - g) * 0.04f * (f - 1.5f);
    return s;
}

HandShape Game::GripShape(GripPoseId id, float squeeze, float trig, bool thumbTouch) const {
    HandShape s; auto set3 = [&](int f, float a, float b_, float c) { s.curl[f * 3] = a; s.curl[f * 3 + 1] = b_; s.curl[f * 3 + 2] = c; };
    switch (id) {
        case GP_NARROW: for (int f = 0; f < 4; f++) set3(f, .82f, .95f, .75f); set3(4, .5f, .6f, .45f); s.thumbOpp = .75f; break;
        case GP_THICK: for (int f = 0; f < 4; f++) set3(f, .62f, .74f, .55f); set3(4, .3f, .4f, .3f); s.thumbOpp = .8f; break;
        case GP_CAMERA: set3(0, .34f + trig * .12f, .42f + trig * .18f, .28f + trig * .15f); for (int f = 1; f < 4; f++) set3(f, .62f, .72f, .55f); set3(4, .15f, .1f, .05f); s.thumbOpp = .25f; break;
        case GP_PINCH: set3(0, .45f, .55f, .35f); for (int f = 1; f < 4; f++) set3(f, .72f + f * .03f, .85f, .65f); set3(4, .45f, .3f, .25f); s.thumbOpp = .95f; break;
        case GP_TWOHAND: for (int f = 0; f < 4; f++) set3(f, .66f, .78f, .58f); set3(4, .1f, .1f, .05f); s.thumbOpp = .55f; break;
        case GP_MUG_WRAP: for (int f = 0; f < 4; f++) { set3(f, .32f, .42f, .3f); s.spread[f] = .05f * (f - 1.5f); } set3(4, .18f, .2f, .1f); s.thumbOpp = .65f; break;
        case GP_PISTOL: set3(0, .3f + trig * .3f, .42f + trig * .3f, .3f); for (int f = 1; f < 4; f++) set3(f, .74f, .86f, .6f); set3(4, .42f, .4f, .3f); s.thumbOpp = .72f; break;
        case GP_SUPPORT: for (int f = 0; f < 4; f++) set3(f, .22f, .32f, .22f); set3(4, .1f, .1f, 0); s.thumbOpp = .2f; break;
        case GP_HOOK: for (int f = 0; f < 4; f++) set3(f, .5f, .85f, .6f); set3(4, .1f, .15f, .1f); s.thumbOpp = .15f; break;
        case GP_FLAT: default: break;
    }
    (void)squeeze; (void)thumbTouch;
    return s;
}

Vec3 Game::FingerTip(const Pose& frame, const HandShape& s, int finger, Pose* jointOut) const {
    Pose ch[4]; FingerChain(finger, s, ch);
    Pose G = GripFromHand();
    if (jointOut) *jointOut = ch[3];
    return frame * (G * ch[3].p);
}

// close each finger until it touches the item's collision shapes (cached once per grab)
HandShape Game::ContactAdjust(const Hand& h, const Item& it, const GrabPoint& gp, const HandShape& target) {
    HandShape s = target;
    Pose local = h.side == 0 ? Mirror(gp.local) : gp.local;  // hand frame in item space
    Pose G = GripFromHand();
    for (int f = 0; f < 5; f++) {
        float best = 1.f;
        for (int step = 1; step <= 8; step++) {
            float t = step / 8.f; HandShape tr = target;
            for (int j = 0; j < 3; j++) tr.curl[f * 3 + j] = target.curl[f * 3 + j] * t;
            Pose ch[4]; FingerChain(f, tr, ch);
            bool hit = false;
            for (int j = 1; j < 4 && !hit; j++) {
                Vec3 pc = G * ch[j].p; if (h.side == 0) pc.x = -pc.x;
                Vec3 p = local * pc;
                float r = (f < 4 ? kFingers[f].radius : 0.011f) * 0.9f;
                for (auto& d : it.shapes) if (SdShape(d, p) < r) { hit = true; break; }
            }
            if (hit) { best = std::min(1.f, t + 0.06f); break; }
        }
        for (int j = 0; j < 3; j++) s.curl[f * 3 + j] = target.curl[f * 3 + j] * best;
    }
    return s;
}

void Game::HandFK(Hand& h, const Pose& frame, const HandShape& s) {
    Pose G = GripFromHand();
    float sc = set.handSize;
    Mat4 model = Mat4::FromPose(frame) * Mat4::FromPose({}, {h.side == 0 ? -sc : sc, sc, sc}) * Mat4::FromPose(G);
    h.bones[0] = model;
    for (int f = 0; f < 5; f++) {
        Pose ch[4]; FingerChain(f, s, ch);
        for (int j = 0; j < 3; j++) h.bones[1 + f * 3 + j] = model * Mat4::FromPose(ch[j]);
    }
    // index tip for poke interactions (mirrored for left hand)
    Pose ch[4]; FingerChain(0, s, ch); Vec3 tip = G * ch[3].p; tip = tip * sc; if (h.side == 0) tip.x = -tip.x;
    h.indexTip = frame * tip;
}

void Game::UpdateHands() {
    for (int i = 0; i < 2; i++) {
        Hand& h = hands[i]; const HandInput& hi = in.hand[i];
        h.side = i;
        h.trackedWorld = ToWorld(hi.grip);
        // velocity history for throws (world space, includes locomotion)
        h.velHist.push_back({h.trackedWorld.p, time}); h.rotHist.push_back({h.trackedWorld.q, time});
        while (h.velHist.size() > 6) h.velHist.pop_front();
        while (h.rotHist.size() > 6) h.rotHist.pop_front();
        if (h.velHist.size() >= 3) {
            auto& a = h.velHist.front(); auto& b = h.velHist.back(); double d = b.second - a.second;
            if (d > 1e-4) h.vel = (b.first - a.first) / (float)d;
            Quat dq = h.rotHist.back().first * h.rotHist.front().first.Conj(); dq = Normalize(dq); if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
            float ang = 2 * std::acos(Clamp(dq.w, -1, 1)); Vec3 ax{dq.x, dq.y, dq.z};
            h.angVel = Length(ax) > 1e-5f && d > 1e-4 ? Normalize(ax) * (ang / (float)d) : Vec3(0, 0, 0);
        }
        // pick the target shape
        HandShape target = InputShape(h, hi);
        if (h.heldItem >= 0) {
            Item& it = items[h.heldItem]; auto& gp = it.grabs[h.grabPoint];
            HandShape gs = GripShape(gp.pose, hi.squeeze, hi.trigger, hi.thumbTouch);
            HandShape cs = ContactAdjust(h, it, gp, gs);
            // live trigger-driven fingers (camera shutter / pistol trigger)
            if (gp.pose == GP_PISTOL || gp.pose == GP_CAMERA) for (int j = 0; j < 3; j++) cs.curl[j] = gs.curl[j];
            h.grabBlend = std::min(1.f, h.grabBlend + dt / 0.12f);
            target = cs;
        } else if (h.heldConstraintBody >= 0) {
            target = GripShape(GP_HOOK, 1, 0, true); h.grabBlend = std::min(1.f, h.grabBlend + dt / 0.12f);
        } else if (h.hoverItem >= 0 && hi.squeeze > 0.05f && items[h.hoverItem].grabs.size() > (size_t)h.hoverPoint) {
            // pre-shape toward the grip as the controller grip closes
            HandShape gs = GripShape(items[h.hoverItem].grabs[h.hoverPoint].pose, hi.squeeze, 0, true);
            float k = Smooth(hi.squeeze * 1.6f) * 0.7f;
            for (int j = 0; j < kFingerJoints; j++) target.curl[j] = Lerp(target.curl[j], gs.curl[j], k);
            target.thumbOpp = Lerp(target.thumbOpp, gs.thumbOpp, k); h.grabBlend = 0;
        } else h.grabBlend = 0;
        if (menuOpen && h.heldItem < 0 && i == focusHand && !hi.triggerTouch) { /* pointing at UI is natural */ }
        float rate = h.heldItem >= 0 ? 22.f : 30.f;
        float k = Damp(rate, dt);
        for (int j = 0; j < kFingerJoints; j++) h.shape.curl[j] = Lerp(h.shape.curl[j], target.curl[j], k);
        for (int j = 0; j < 5; j++) h.shape.spread[j] = Lerp(h.shape.spread[j], target.spread[j], k);
        h.shape.thumbOpp = Lerp(h.shape.thumbOpp, target.thumbOpp, k);
        h.pointing = !hi.triggerTouch && h.heldItem < 0 && hi.squeeze > 0.5f;
        // rendered frame: follows controller, or the item grip when holding (stable when an item is wedged)
        if (h.heldItem >= 0) {
            Item& it = items[h.heldItem];
            Pose attach = GrabPoseWorld(it, it.grabs[h.grabPoint], i);
            float err = Length(attach.p - h.trackedWorld.p);
            float t = Smooth(h.grabBlend);
            Pose target = err < 0.04f ? Lerp(h.trackedWorld, attach, t) : attach;
            h.world = target;
        } else if (h.heldConstraintBody >= 0) {
            auto& x = inter[h.heldConstraintBody]; Pose bp = phys.GetPose(x.body); Pose att = bp * x.handleLocal;
            h.world = Lerp(h.trackedWorld, {att.p, h.trackedWorld.q}, .8f);
        } else h.world = h.trackedWorld;
        HandFK(h, h.world, h.shape);
    }
}
