// Grabbable items: definitions, grab/release, held-object drive, impacts.
#include "gameclass.h"

namespace {
const float kAimPitch = Rad(55);
// grip-space basis used for "aimed" items: F = forward when the controller is held naturally
inline Vec3 GF() { return {0, -std::sin(kAimPitch), -std::cos(kAimPitch)}; }
inline Vec3 GU() { return {0, std::cos(kAimPitch), -std::sin(kAimPitch)}; }
}

// Pose of the hand grip frame in item space, given where the item sits in the grip.
// itemFwd/itemUp: item axes expressed in grip space; offset: item origin in grip space.
static Pose GrabFromItemInGrip(const Vec3& gripFwdOfItem, const Vec3& gripUpOfItem, const Vec3& itemOriginInGrip) {
    Pose itemInGrip; itemInGrip.q = LookRotation(gripFwdOfItem, gripUpOfItem); itemInGrip.p = itemOriginInGrip;
    return itemInGrip.Inverse();
}
static Vec3 XUF(float x, float u, float f) { return Vec3(x, 0, 0) + GU() * u + GF() * f; }

int Game::AddItem(Item it, const Pose& p) {
    it.id = (int)items.size(); it.home = p;
    it.body = phys.AddDynamic(it.shapes, p, it.mass, it.mat, (uint64_t)(1000 + it.id), L_MOVING,
                              it.mat == PMat::Rubber ? .9f : .55f, it.mat == PMat::Rubber ? .4f : .12f);
    items.push_back(std::move(it));
    return (int)items.size() - 1;
}

void Game::BuildItems() {
    // ---------------- coffee mug: handle hook vs. whole-body wrap ----------------
    {
        Item it; it.name = "Mug"; it.kind = ItemKind::Mug; it.mat = PMat::Ceramic; it.mass = .35f;
        MeshBuilder b; Surf cer = S(0xd8d2c4, M_PLAIN, .25f); Surf in = S(0x3a2a1e, M_PLAIN, .2f);
        b.Cylinder({0, -.045f, 0}, {0, .045f, 0}, .041f, .043f, cer, 18, false);
        b.Cylinder({0, .045f, 0}, {0, -.04f, 0}, .037f, .037f, in, 18, false);
        b.Cylinder({0, -.045f, 0}, {0, -.04f, 0}, .041f, .041f, cer, 18, true);
        b.Torus({0, .045f, 0}, {0, 1, 0}, .039f, .004f, cer, 18, 5);
        b.Torus({.055f, 0, 0}, {0, 0, 1}, .022f, .0065f, cer, 14, 6, PI * 1.25f);
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc body; body.kind = ShapeDesc::Cylinder; body.half = {.042f, .045f, 0}; it.shapes.push_back(body);
        ShapeDesc h; h.kind = ShapeDesc::Box; h.half = {.008f, .026f, .006f}; h.local.p = {.068f, 0, 0}; it.shapes.push_back(h);
        GrabPoint handle; handle.pose = GP_NARROW; handle.radius = .06f; handle.label = "handle";
        { // item -X toward grip F (mug body in front of the knuckles), item up = grip U, handle bar at the fist centre
            Quat q = LookRotation(GF(), GU());           // maps item -Z->F, +Y->U
            Quat turn = Quat::AxisAngle({0, 1, 0}, -PI * .5f); // item -X -> item -Z
            Pose ig; ig.q = q * turn; ig.p = -(ig.q * Vec3(.068f, 0, 0)) + Vec3(-.004f, 0, 0);
            handle.local = ig.Inverse();
        }
        GrabPoint wrap; wrap.pose = GP_MUG_WRAP; wrap.radius = .07f; wrap.label = "body";
        { Pose ig; ig.q = LookRotation(GF(), GU()) * Quat::AxisAngle({0, 1, 0}, PI); ig.p = XUF(-.032f, -.005f, .012f); wrap.local = ig.Inverse(); }
        it.grabs = {handle, wrap};
        AddItem(it, {{0.55f, 1.05f, 3.05f}, Quat::AxisAngle({0, 1, 0}, 2.4f)});
    }
    // ---------------- flashlight (thick cylinder) ----------------
    {
        Item it; it.name = "Flashlight"; it.kind = ItemKind::Flashlight; it.mat = PMat::Metal; it.mass = .45f;
        MeshBuilder b; Surf al = S(0x2a2d30, M_PAINTED, .4f, .6f, 0, .6f), knurl = S(0x1c1d1e, M_RUBBER, .8f);
        b.Cylinder({0, 0, .1f}, {0, 0, -.05f}, .021f, .021f, al, 16);
        for (int i = 0; i < 6; i++) b.Torus({0, 0, .07f - i * .018f}, {0, 0, 1}, .0215f, .0025f, knurl, 16, 4);
        b.Cylinder({0, 0, -.05f}, {0, 0, -.1f}, .021f, .03f, al, 16);
        b.Cylinder({0, 0, -.1f}, {0, 0, -.104f}, .028f, .028f, S(0xfff8e0, M_GLOW, .1f, 0, .2f), 16);
        b.Box({0, .022f, -.02f}, {.006f, .003f, .01f}, S(0x8a1a14, M_RUBBER, .6f));   // tail-switch style button
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc c; c.kind = ShapeDesc::Cylinder; c.half = {.024f, .102f, 0}; c.local.q = Quat::AxisAngle({1, 0, 0}, PI * .5f); it.shapes.push_back(c);
        GrabPoint g; g.pose = GP_THICK; g.radius = .08f;
        Vec3 axis = Normalize(Lerp(Vec3(0, 0, -1), GF(), .35f));
        { Pose ig; ig.q = LookRotation(axis, Normalize(Cross(Cross(axis, GU()), axis) * -1.f)); ig.p = ig.q * Vec3(0, 0, -.035f) * -1.f; g.local = ig.Inverse(); }
        it.grabs = {g};
        AddItem(it, {{-3.55f, 0.96f, 1.0f}, Quat::AxisAngle({0, 1, 0}, .4f) * Quat::AxisAngle({0, 0, 1}, PI * .5f)});
    }
    // ---------------- pinchable spare fuse + lens cap ----------------
    for (int k = 0; k < 2; k++) {
        Item it; it.name = k ? "Lens cap" : "Spare fuse"; it.kind = ItemKind::Pinchable; it.mat = k ? PMat::Plastic : PMat::Glass; it.mass = .02f;
        MeshBuilder b;
        if (!k) { b.Cylinder({0, 0, -.015f}, {0, 0, .015f}, .0045f, .0045f, S(0xc8d8e0, M_GLASS, .1f), 10); b.Cylinder({0, 0, -.019f}, {0, 0, -.013f}, .005f, .005f, S(0xb8b8b8, M_METAL, .3f, .9f), 10); b.Cylinder({0, 0, .013f}, {0, 0, .019f}, .005f, .005f, S(0xb8b8b8, M_METAL, .3f, .9f), 10); }
        else { b.Cylinder({0, -.004f, 0}, {0, .004f, 0}, .026f, .026f, S(0x151515, M_PLAIN, .5f), 20); b.Torus({0, .004f, 0}, {0, 1, 0}, .02f, .0015f, S(0x303030), 20, 4); }
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc s; if (!k) { s.kind = ShapeDesc::Cylinder; s.half = {.0055f, .019f, 0}; s.local.q = Quat::AxisAngle({1, 0, 0}, PI * .5f); } else { s.kind = ShapeDesc::Cylinder; s.half = {.026f, .005f, 0}; }
        it.shapes.push_back(s);
        // place the item between the index and thumb tips of the pinch pose
        HandShape ps = GripShape(GP_PINCH, 1, 0, true);
        Vec3 ti = FingerTip({}, ps, 0), tt = FingerTip({}, ps, 4); Vec3 mid = (ti + tt) * .5f;
        GrabPoint g; g.pose = GP_PINCH; g.radius = .05f;
        Pose ig; ig.q = k ? LookRotation(Normalize(ti - tt), GU()) * Quat::AxisAngle({1, 0, 0}, PI * .5f) : LookRotation(GF(), GU()); ig.p = mid;
        g.local = ig.Inverse(); it.grabs = {g};
        AddItem(it, {{k ? -3.45f : -3.6f, 0.94f, k ? 2.05f : 1.85f}, Quat::AxisAngle({0, 1, 0}, k * 1.3f)});
    }
    // ---------------- repair ticket (paper, pinch) ----------------
    {
        Item it; it.name = "Repair ticket"; it.kind = ItemKind::Ticket; it.mat = PMat::Fabric; it.mass = .01f;
        MeshBuilder b; b.Box({0, 0, 0}, {.045f, .0006f, .065f}, S(0xece4cf, M_PAPER, .9f)); b.Box({0, .0007f, -.055f}, {.045f, .0002f, .008f}, S(0xc04a3a, M_PLAIN, .8f));
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc s; s.half = {.045f, .002f, .065f}; it.shapes.push_back(s);
        HandShape ps = GripShape(GP_PINCH, 1, 0, true); Vec3 mid = (FingerTip({}, ps, 0) + FingerTip({}, ps, 4)) * .5f;
        GrabPoint g; g.pose = GP_PINCH; g.radius = .06f;
        Pose ig; ig.q = LookRotation(GF(), GU()) * Quat::AxisAngle({0, 0, 1}, PI * .5f); ig.p = mid + ig.q * Vec3(-.04f, 0, .05f) * -1.f;
        g.local = ig.Inverse(); it.grabs = {g};
        AddItem(it, {{-0.42f, 1.002f, 2.88f}, Quat::AxisAngle({0, 1, 0}, .25f)});
    }
    // ---------------- wrench on the tool cart (narrow handle) ----------------
    {
        Item it; it.name = "Wrench"; it.kind = ItemKind::Wrench; it.mat = PMat::Metal; it.mass = .4f;
        MeshBuilder b; Surf st = S(0x9a9ea2, M_METAL, .3f, .9f);
        b.RoundBox({0, 0, 0}, {.012f, .005f, .1f}, .004f, st);
        b.Torus({0, 0, -.115f}, {0, 1, 0}, .02f, .006f, st, 14, 5, PI * 1.5f);
        b.Torus({0, 0, .11f}, {0, 1, 0}, .016f, .005f, st, 14, 5);
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc s; s.half = {.022f, .006f, .13f}; it.shapes.push_back(s);
        GrabPoint g; g.pose = GP_NARROW; g.radius = .08f; Pose ig; ig.q = LookRotation({0, 0, -1}, {1, 0, 0}) * Quat::AxisAngle({0, 0, 1}, PI * .5f); g.local = ig.Inverse(); it.grabs = {g};
        AddItem(it, {{2.5f, 0.95f, -18.5f}, Quat::AxisAngle({0, 1, 0}, .7f)});
    }
    // ---------------- range equipment: compact sidearm, two-handed launcher, weighted baton ----------------
    {
        Item it; it.name = "Pulse sidearm"; it.kind = ItemKind::Sidearm; it.mat = PMat::Metal; it.mass = .8f; it.ammo = it.maxAmmo = 8;
        MeshBuilder b; Surf body = S(0x34383a, M_PAINTED, .45f, .5f, 0, .5f), grip = S(0x1a1a1a, M_RUBBER, .9f), acc = S(0xb0542a, M_PAINTED, .4f, .3f, 0, .3f);
        b.RoundBox({0, 0, -.03f}, {.015f, .022f, .095f}, .006f, body);                         // slide
        b.Cylinder({0, .005f, -.125f}, {0, .005f, -.14f}, .008f, .008f, S(0x111111), 10);       // muzzle
        b.RoundBox({0, -.065f, .035f}, {.014f, .052f, .022f}, .007f, grip, Quat::AxisAngle({1, 0, 0}, Rad(-16)));
        b.Torus({0, -.03f, -.012f}, {1, 0, 0}, .019f, .003f, body, 12, 4, PI);                  // trigger guard
        b.Box({0, .024f, -.03f}, {.016f, .003f, .06f}, acc);                                    // copper rail (signature)
        b.Box({0, .0f, -.07f}, {.0155f, .006f, .02f}, S(0x40ff90, M_GLOW, .2f, 0, .5f));        // charge window
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc s1; s1.half = {.016f, .024f, .1f}; s1.local.p = {0, 0, -.035f}; ShapeDesc s2; s2.half = {.015f, .055f, .024f}; s2.local = {{0, -.065f, .035f}, Quat::AxisAngle({1, 0, 0}, Rad(-16))};
        it.shapes = {s1, s2};
        GrabPoint g; g.pose = GP_PISTOL; g.radius = .08f;
        { Pose ig; ig.q = LookRotation(GF(), GU()); ig.p = -(ig.q * Vec3(0, -.062f, .036f)) + Vec3(-.002f, 0, 0); g.local = ig.Inverse(); }
        it.grabs = {g};
        AddItem(it, {{4.75f, 1.75f, -19.2f}, Quat::AxisAngle({0, 1, 0}, PI * .5f)});
    }
    {
        Item it; it.name = "Rivet launcher"; it.kind = ItemKind::Launcher; it.mat = PMat::Metal; it.mass = 3.2f; it.ammo = it.maxAmmo = 4;
        MeshBuilder b; Surf body = S(0x4a5a3a, M_PAINTED, .5f, .35f, 0, .55f), dark = S(0x222426, M_METAL, .4f, .7f), grip = S(0x1a1a1a, M_RUBBER, .9f);
        b.Cylinder({0, 0, .2f}, {0, 0, -.38f}, .045f, .045f, body, 18);                          // main tube
        b.Cylinder({0, 0, -.38f}, {0, 0, -.42f}, .055f, .05f, dark, 18);                         // muzzle ring
        b.RoundBox({0, -.03f, .15f}, {.03f, .04f, .14f}, .01f, dark);                            // receiver
        b.RoundBox({0, -.1f, .16f}, {.016f, .055f, .024f}, .007f, grip, Quat::AxisAngle({1, 0, 0}, Rad(-14)));  // rear grip
        b.RoundBox({0, -.1f, -.17f}, {.017f, .055f, .022f}, .007f, grip);                         // fore grip (support hand)
        b.RoundBox({0, .035f, .32f}, {.03f, .03f, .09f}, .01f, dark);                            // stock
        for (int i = 0; i < 4; i++) b.Cylinder({.05f, 0, .1f - i * .05f}, {.062f, 0, .1f - i * .05f}, .012f, .012f, S(0xc08a40, M_METAL, .3f, .9f), 8); // rivet cells (ammo)
        b.Box({0, .05f, -.05f}, {.012f, .01f, .1f}, S(0x40c0ff, M_GLOW, .2f, 0, .4f));
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc t; t.kind = ShapeDesc::Cylinder; t.half = {.05f, .31f, 0}; t.local = {{0, 0, -.1f}, Quat::AxisAngle({1, 0, 0}, PI * .5f)};
        ShapeDesc rg; rg.half = {.018f, .055f, .025f}; rg.local = {{0, -.1f, .16f}, Quat::AxisAngle({1, 0, 0}, Rad(-14))};
        ShapeDesc fg; fg.half = {.018f, .055f, .024f}; fg.local.p = {0, -.1f, -.17f};
        ShapeDesc st; st.half = {.03f, .03f, .09f}; st.local.p = {0, .035f, .32f};
        it.shapes = {t, rg, fg, st};
        GrabPoint g; g.pose = GP_PISTOL; g.radius = .09f; g.label = "rear";
        { Pose ig; ig.q = LookRotation(GF(), GU()); ig.p = -(ig.q * Vec3(0, -.1f, .16f)); g.local = ig.Inverse(); }
        GrabPoint s; s.pose = GP_TWOHAND; s.radius = .09f; s.secondary = true; s.label = "fore";
        { Pose ig; ig.q = LookRotation(GF(), GU()); ig.p = -(ig.q * Vec3(0, -.1f, -.17f)); s.local = ig.Inverse(); }
        it.grabs = {g, s};
        AddItem(it, {{4.7f, 1.35f, -20.4f}, Quat::AxisAngle({0, 1, 0}, PI * .5f)});
    }
    {
        Item it; it.name = "Weighted baton"; it.kind = ItemKind::Baton; it.mat = PMat::Rubber; it.mass = 1.1f;
        MeshBuilder b; Surf rub = S(0x202224, M_RUBBER, .85f), steel = S(0x7a7e80, M_METAL, .35f, .8f);
        b.Cylinder({0, 0, .15f}, {0, 0, -.33f}, .016f, .021f, rub, 14);
        b.Sphere({0, 0, -.34f}, .028f, steel, 10);                                    // weighted tip
        b.Cylinder({0, 0, .155f}, {0, 0, .17f}, .02f, .02f, steel, 14);
        for (int i = 0; i < 5; i++) b.Torus({0, 0, .12f - i * .02f}, {0, 0, 1}, .0165f, .002f, S(0x101010, M_RUBBER, .9f), 12, 4);
        it.mesh = std::make_shared<Mesh>(); it.mesh->Upload(b);
        ShapeDesc c; c.kind = ShapeDesc::Capsule; c.half = {.022f, .24f, 0}; c.local = {{0, 0, -.08f}, Quat::AxisAngle({1, 0, 0}, PI * .5f)};
        ShapeDesc tip; tip.kind = ShapeDesc::Sphere; tip.half = {.028f, 0, 0}; tip.local.p = {0, 0, -.34f};
        it.shapes = {c, tip};
        GrabPoint g; g.pose = GP_NARROW; g.radius = .09f;
        Vec3 axis = Normalize(Lerp(Vec3(0, 0, -1), GF(), .3f));
        { Pose ig; ig.q = LookRotation(axis, GU()); ig.p = ig.q * Vec3(0, 0, -.1f) * -1.f; g.local = ig.Inverse(); }
        it.grabs = {g};
        AddItem(it, {{4.75f, 1.05f, -18.8f}, Quat::AxisAngle({0, 1, 0}, PI * .5f)});
    }
}

Pose Game::GrabPoseWorld(const Item& it, const GrabPoint& gp, int side) const {
    Pose body = phys.GetPose(it.body);
    return body * (side == 0 ? Mirror(gp.local) : gp.local);
}

void Game::TryGrab(int hi) {
    Hand& h = hands[hi];
    if (h.hoverInteract >= 0) {   // drawer / door handle / switch
        auto& x = inter[h.hoverInteract];
        if (x.kind == InterKind::Drawer || x.kind == InterKind::Door) { h.heldConstraintBody = h.hoverInteract; Haptic(hi, .3f, .03f); Sfx("grab_cloth", h.world.p, .4f); }
        else if (x.kind == InterKind::Switch || x.kind == InterKind::Button) { if (x.onPress) x.onPress(); Haptic(hi, .5f, .04f); }
        return;
    }
    if (h.hoverItem < 0) return;
    Item& it = items[h.hoverItem]; const GrabPoint& gp = it.grabs[h.hoverPoint];
    int other = 1 - hi;
    if (gp.secondary) {
        if (it.heldBy[0] < 0) return;      // a support grip needs someone holding the main grip
        it.heldBy[1] = hi; h.support = true;
    } else {
        if (it.heldBy[0] == other) Release(other, false);   // hand-to-hand pass
        it.heldBy[0] = hi; h.support = false;
        phys.SetLayer(it.body, L_HELD); phys.SetGravityFactor(it.body, 0);
        if (it.docked) { it.docked = false; phys.SetMotionDynamic(it.body, true); }
        if (it.kind == ItemKind::Panel) phys.SetMotionDynamic(it.body, true);
    }
    h.heldItem = h.hoverItem; h.grabPoint = h.hoverPoint; h.grabBlend = 0; it.lastHandSide = hi; it.wedgeTime = 0;
    Haptic(hi, .35f, .03f); Sfx(it.mat == PMat::Metal ? "fov_click" : "grab_cloth", it.lastHeldPos = phys.GetPose(it.body).p, .35f);
    // a camera support hand from underneath counts as steadying
    if (it.kind == ItemKind::Camera && gp.secondary) Toast("Steadying the camera");
}

void Game::Release(int hi, bool throwIt) {
    Hand& h = hands[hi];
    if (h.heldConstraintBody >= 0) { h.heldConstraintBody = -1; return; }
    if (h.heldItem < 0) return;
    Item& it = items[h.heldItem];
    if (h.support) { it.heldBy[1] = -1; h.support = false; }
    else {
        it.heldBy[0] = -1;
        if (it.heldBy[1] >= 0) { // support hand takes over? it cannot hold a secondary-only point: drop the support grip too
            int s = it.heldBy[1]; it.heldBy[1] = -1; hands[s].heldItem = -1; hands[s].support = false;
        }
        phys.SetLayer(it.body, L_MOVING); phys.SetGravityFactor(it.body, 1);
        if (throwIt) {
            // release velocity from the controller history; gentle releases stay gentle
            Vec3 v = h.vel; if (Length(v) < 0.25f) v = v * 0.5f;
            Vec3 w = h.angVel; if (Length(w) > 20) w = Normalize(w) * 20.f;
            phys.SetVel(it.body, v * 1.05f, w);
        } else phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0});
        it.releasedAt = time;
    }
    h.heldItem = -1; h.grabPoint = -1;
}

void Game::RecoverEssential(int idx, bool toHand) {
    Item& it = items[idx];
    for (int i = 0; i < 2; i++) if (hands[i].heldItem == idx) Release(i, false);
    it.docked = false; phys.SetMotionDynamic(it.body, true);
    Pose p = it.home;
    if (toHand) { p.p = headWorld.p + Normalize(Flat(headWorld.Fwd())) * .45f - Vec3(0, .35f, 0); p.q = Quat::AxisAngle({0, 1, 0}, YawOf(headWorld.q)); }
    phys.SetPose(it.body, p); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0});
    phys.SetLayer(it.body, L_MOVING); phys.SetGravityFactor(it.body, toHand ? 0.f : 1.f);
    if (toHand) { it.releasedAt = time; it.stillTime = -2; }   // floats briefly in front of you
}

void Game::UpdateItems() {
    // ----- hover detection for each free hand
    for (int hi = 0; hi < 2; hi++) {
        Hand& h = hands[hi]; h.hoverItem = h.hoverPoint = h.hoverInteract = -1;
        if (h.heldItem >= 0 || h.heldConstraintBody >= 0 || menuOpen) continue;
        Vec3 palm = h.trackedWorld * Vec3(-0.015f * (hi == 0 ? -1 : 1), 0.0f, 0.0f);
        float best = 1e9f;
        for (auto& it : items) {
            if (!it.alive) continue;
            for (size_t g = 0; g < it.grabs.size(); g++) {
                auto& gp = it.grabs[g];
                if (gp.secondary && it.heldBy[0] < 0) continue;
                if (gp.secondary && it.heldBy[1] >= 0) continue;
                Pose gw = GrabPoseWorld(it, gp, hi);
                float d = Length(gw.p - palm);
                bool moving = Length(phys.LinVel(it.body)) > 2.f;     // catching: bigger window for flying items
                float r = gp.radius * (moving ? 1.6f : 1.f);
                if (d < r && d < best) { best = d; h.hoverItem = it.id; h.hoverPoint = (int)g; }
            }
        }
        for (size_t k = 0; k < inter.size(); k++) {
            auto& x = inter[k]; if (x.body == kNoBody && x.kind != InterKind::Switch && x.kind != InterKind::Button) continue;
            if (x.kind != InterKind::Drawer && x.kind != InterKind::Door && x.kind != InterKind::Switch && x.kind != InterKind::Button) continue;
            Pose bp = x.body != kNoBody ? phys.GetPose(x.body) : x.pose; Vec3 hp = bp * x.handleLocal.p;
            float d = Length(hp - palm);
            if (d < 0.09f && d < best) { best = d; h.hoverInteract = (int)k; h.hoverItem = -1; }
        }
    }
    for (auto& it : items) it.highlight = Lerp(it.highlight, (hands[0].hoverItem == it.id || hands[1].hoverItem == it.id) ? 1.f : 0.f, Damp(15, dt));

    // ----- grab / release input (grip analog with hysteresis)
    for (int hi = 0; hi < 2; hi++) {
        Hand& h = hands[hi]; float g = in.hand[hi].squeeze;
        h.grip.Set(h.grip.cur ? g > 0.35f : g > 0.6f);
        if (h.grip.Down()) { h.gripDownAt = time; TryGrab(hi); }
        else if (h.grip.cur && h.heldItem < 0 && h.heldConstraintBody < 0 && (h.hoverItem >= 0 || h.hoverInteract >= 0) && time - h.gripDownAt < 0.3) TryGrab(hi);
        if (h.grip.Up()) Release(hi, true);
    }

    // ----- drive held items toward the hands
    for (auto& it : items) {
        if (!it.alive) continue;
        if (it.heldBy[0] >= 0) {
            Hand& h = hands[it.heldBy[0]]; const GrabPoint& gp = it.grabs[h.grabPoint];
            Pose local = h.side == 0 ? Mirror(gp.local) : gp.local;
            Pose target = h.trackedWorld * local.Inverse();
            if (it.heldBy[1] >= 0) {
                Hand& s = hands[it.heldBy[1]]; const GrabPoint& sg = it.grabs[s.grabPoint];
                if (it.kind == ItemKind::Launcher) {
                    // two-handed: aim from the rear grip toward the support hand, roll from the main hand
                    Pose sl = s.side == 0 ? Mirror(sg.local) : sg.local;
                    Vec3 rearW = h.trackedWorld * (local.Inverse() * Vec3(0, -.1f, .16f));
                    Vec3 foreTargetW = s.trackedWorld * (sl.Inverse() * Vec3(0, -.1f, -.17f));
                    Vec3 dirItem = Normalize(Vec3(0, -.1f, -.17f) - Vec3(0, -.1f, .16f));
                    Vec3 dirW = Normalize(foreTargetW - rearW);
                    Quat q = FromTo(target.q * dirItem, dirW) * target.q;
                    target.q = q; target.p = rearW - q * Vec3(0, -.1f, .16f);
                } else {
                    // support grip steadies: average position slightly toward the support hand's frame
                    Pose sl = s.side == 0 ? Mirror(sg.local) : sg.local;
                    Pose t2 = s.trackedWorld * sl.Inverse();
                    target.p = Lerp(target.p, t2.p, .3f); target.q = Slerp(target.q, t2.q, .25f);
                }
            }
            Pose cur = phys.GetPose(it.body);
            Vec3 err = target.p - cur.p;
            Vec3 lin = err / std::max(dt, 1e-3f) * 0.85f;
            if (Length(lin) > 18) lin = Normalize(lin) * 18.f;
            Quat dq = Normalize(target.q * cur.q.Conj()); if (dq.w < 0) dq = {-dq.x, -dq.y, -dq.z, -dq.w};
            float ang = 2 * std::acos(Clamp(dq.w, -1, 1)); Vec3 ax{dq.x, dq.y, dq.z};
            Vec3 angv = Length(ax) > 1e-6f ? Normalize(ax) * (ang / std::max(dt, 1e-3f) * 0.85f) : Vec3(0, 0, 0);
            if (Length(angv) > 35) angv = Normalize(angv) * 35.f;
            phys.SetVel(it.body, lin + h.vel * 0.0f, angv);
            // wedged (e.g. stuck in the drawer): keep the hand stable on the item, release cleanly if pulled away
            float d = Length(err);
            it.wedgeTime = d > 0.3f ? it.wedgeTime + dt : 0;
            if (it.wedgeTime > 0.25f) { Release(it.heldBy[0], false); Haptic(h.side, .2f, .05f); }
            it.lastHeldPos = cur.p;
        } else {
            // floating recovery: settle after a moment, then fall
            if (it.stillTime < 0) { it.stillTime += dt; if (it.stillTime >= 0) phys.SetGravityFactor(it.body, 1); }
        }
        // camera dock: snap with a latch when set down gently near the dock
        if (it.kind == ItemKind::Camera && !it.docked && it.heldBy[0] < 0) {
            Pose cur = phys.GetPose(it.body); Pose dock = it.home;
            if (Length(cur.p - dock.p) < 0.07f && Length(phys.LinVel(it.body)) < 0.6f && time - it.releasedAt < 3) {
                it.docked = true; phys.SetMotionDynamic(it.body, false); phys.SetPose(it.body, dock);
                Sfx("dock_latch", dock.p, .8f);
            }
        }
        // essential item fell out of reach: bring it back automatically
        if (it.essential) { Pose cur = phys.GetPose(it.body); if (cur.p.y < -2 || Length(cur.p) > 80) { RecoverEssential(it.id, false); Toast("The camera was recovered to its dock"); } }
    }

    // ----- constrained grabs (drawer slides, door swings) follow the hand
    for (int hi = 0; hi < 2; hi++) {
        Hand& h = hands[hi]; if (h.heldConstraintBody < 0) continue;
        auto& x = inter[h.heldConstraintBody]; Pose bp = phys.GetPose(x.body);
        Vec3 handle = bp * x.handleLocal.p, want = h.trackedWorld.p;
        Vec3 delta = want - handle;
        if (Length(delta) > 0.35f) { h.heldConstraintBody = -1; continue; }
        if (x.kind == InterKind::Drawer) { Vec3 ax = x.pose.q * Vec3(1, 0, 0); float s = Dot(delta, ax); phys.SetVel(x.body, ax * (s / dt * .6f), {0, 0, 0}); }
        else { // door: angular velocity about the hinge (local Y at x.pose)
            Vec3 axis{0, 1, 0}; Vec3 r = handle - x.pose.p; r.y = 0; Vec3 v = delta / dt * .5f;
            float w = Dot(Cross(r, v), axis) / std::max(Dot(r, r), 1e-3f);
            phys.SetVel(x.body, {0, 0, 0}, axis * Clamp(w, -6, 6));
        }
    }

    // ----- item use (context sensitive: the held item decides what each button does on that hand)
    for (int hi = 0; hi < 2; hi++) {
        Hand& h = hands[hi]; const HandInput& x = in.hand[hi];
        h.trig.Set(x.trigger > 0.65f); h.prim.Set(x.primary); h.sec.Set(x.secondary); h.stickc.Set(x.stickClick);
        if (menuOpen || h.heldItem < 0 || h.support) continue;
        Item& it = items[h.heldItem];
        if (it.kind == ItemKind::Camera) CameraControls(hi, it);
        else UseItem(hi, it, h.trig.Down(), h.trig.cur);
    }
}

void Game::UseItem(int hi, Item& it, bool down, bool held) {
    Hand& h = hands[hi]; (void)held;
    switch (it.kind) {
        case ItemKind::Flashlight: if (down) { it.lightOn = !it.lightOn; Sfx("flashlight_click", phys.GetPose(it.body).p, .6f); Haptic(hi, .2f, .02f); } break;
        case ItemKind::Sidearm: case ItemKind::Launcher:
            if (down) Fire(hi, it);
            if (h.prim.Down() && it.ammo < it.maxAmmo) { it.ammo = it.maxAmmo; Sfx("reload", phys.GetPose(it.body).p, .7f); Haptic(hi, .4f, .05f); }
            break;
        default: break;
    }
}

void Game::ImpactSound(PMat m, const Vec3& p, float speed) {
    const char* s = "impact_concrete"; float pitch = 1;
    switch (m) {
        case PMat::Metal: s = (frame & 1) ? "impact_metal_0" : "impact_metal_1"; break;
        case PMat::SheetMetal: s = "dent_metal"; break;
        case PMat::Wood: s = "impact_wood"; break;
        case PMat::Ceramic: s = "impact_ceramic"; break;
        case PMat::Soft: case PMat::Fabric: s = "impact_soft"; break;
        case PMat::Plastic: s = "impact_plastic"; break;
        case PMat::Glass: s = "impact_glass"; break;
        case PMat::Rubber: s = "impact_soft"; pitch = 1.4f; break;
        case PMat::Tile: s = "impact_ceramic"; pitch = .7f; break;
        default: break;
    }
    float g = Clamp((speed - 0.3f) / 4.f, 0.05f, 1.f);
    Sfx(s, p, g, pitch * (0.92f + Hash1((float)frame) * .16f));
}

void Game::ProcessImpacts() {
    auto imps = phys.TakeImpacts();
    // one convincing impact per collision: keep the strongest event per body pair per frame, then rate-limit per pair
    std::map<uint64_t, Impact> best;
    for (auto& i : imps) {
        uint64_t k = std::min(i.a, i.b) * 0x100000000ull + std::max(i.a, i.b);
        auto it = best.find(k); if (it == best.end() || it->second.speed < i.speed) best[k] = i;
    }
    for (auto& kv : best) {
        auto& i = kv.second; auto cd = impactCooldown.find(kv.first);
        if (cd != impactCooldown.end() && time - cd->second < 0.15 && i.speed < 3.f) continue;
        impactCooldown[kv.first] = time;
        PMat ma = phys.Material(i.a), mb = phys.Material(i.b);
        // the more resonant material defines the sound (a mug on concrete sounds like a mug)
        auto rank = [](PMat m) { switch (m) { case PMat::Ceramic: return 6; case PMat::Glass: return 5; case PMat::SheetMetal: return 5; case PMat::Metal: return 4; case PMat::Wood: return 3; case PMat::Plastic: return 2; default: return 1; } };
        PMat m = rank(ma) >= rank(mb) ? ma : mb;
        ImpactSound(m, i.point, i.speed);
        // haptics for held items
        for (int h = 0; h < 2; h++) if (hands[h].heldItem >= 0) { BodyHandle hb = items[hands[h].heldItem].body; if (hb == i.a || hb == i.b) Haptic(h, Clamp(i.speed / 4.f, .1f, .9f), .03f); }
        // sandbox reactions (dummy, sheet metal, plates, robot, sign)
        for (size_t k = 0; k < inter.size(); k++) if (inter[k].body == i.a || inter[k].body == i.b) {
            BodyHandle other = inter[k].body == i.a ? i.b : i.a;
            Vec3 v = phys.Valid(other) ? phys.LinVel(other) : Vec3(0, 0, 0);
            HitInteract((int)k, i.point, Length(v) > 0.1f ? Normalize(v) : -i.normal, i.speed);
        }
        auto onRobot = [&](BodyHandle bh) { if (bh == robot.body) return true; for (int k = 0; k < 3; k++) if (robot.panelAttached[k] && robot.panelItems[k] >= 0 && items[robot.panelItems[k]].body == bh) return true; return false; };
        if (onRobot(i.a) || onRobot(i.b)) {
            Pose rp = phys.GetPose(robot.body); Vec3 lp = rp.Inverse() * i.point;
            if (i.speed > 2.5f) {
                if (lp.x > .15f && lp.y > 1.1f) robot.shoulderDent = std::min(1.f, robot.shoulderDent + i.speed * .08f);
                else if (lp.y > .8f && lp.y < 1.2f) robot.bellowsDamage = std::min(1.f, robot.bellowsDamage + i.speed * .06f);
                else robot.pumpDamage = std::min(1.f, robot.pumpDamage + i.speed * .05f);
                SpawnSparks(i.point, i.normal, Hex(0xffc060), 8);
            }
        }
    }
    if (impactCooldown.size() > 512) impactCooldown.clear();
}
