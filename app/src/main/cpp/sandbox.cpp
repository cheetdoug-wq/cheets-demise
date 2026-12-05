// Shutter encounter, interactables, maintenance robot internals, range targets, weapons, effects.
#include "gameclass.h"

namespace { enum RB { RB_TORSO = 0, RB_HEAD, RB_LUA, RB_LFA, RB_RUA, RB_RFA, RB_PUMP, RB_BELL_L, RB_BELL_R, RB_COUNT }; }
static const Pose kRobotHome{{-1.f, 0.12f, -21.5f}, {}};

static MeshPtr Upload(MeshBuilder& b, bool keep = false) { auto m = std::make_shared<Mesh>(); m->Upload(b, keep); return m; }

void Game::BuildSandbox() {
    Surf steel = S(0x8a8d8f, M_METAL, .35f, .8f), dark = S(0x2a2c2e, M_METAL, .45f, .6f);
    // ---------------- Bay Three shutter (segmented slats) ----------------
    {
        MeshBuilder b; Surf slat = S(0x7a7e78, M_PAINTED, .5f, .5f, 0, .6f);
        for (int i = 0; i < 44; i++) { float y = i * .08f; b.Box({0, y + .04f, 0}, {2.f, .036f, .025f}, slat); b.Box({0, y + .078f, .018f}, {2.f, .004f, .008f}, S(0x4a4c48, M_METAL, .5f, .6f)); }
        b.Box({0, .015f, 0}, {2.02f, .015f, .035f}, S(0x2a2a2a, M_RUBBER, .8f));   // bottom seal
        shutterMesh = Upload(b);
        Interact x; x.kind = InterKind::Shutter; x.name = "shutter"; x.mesh = shutterMesh;
        ShapeDesc d; d.half = {2.f, 1.76f, .04f}; d.local.p = {0, 1.76f, 0};
        x.body = phys.AddKinematic({d}, {{-1.f, shutterH, -16.f}, {}}, PMat::SheetMetal, 0); x.pose = {{-1.f, shutterH, -16.f}, {}};
        inter.push_back(x);
    }
    // ---------------- parts drawer (half open) with a handle you can hook ----------------
    {
        MeshBuilder b; Surf gp = S(0x3c5a4a, M_PAINTED, .55f, .2f, 0, .5f);
        b.Box({0, -.08f, 0}, {.24f, .005f, .3f}, gp); b.Box({-.235f, -.03f, 0}, {.005f, .05f, .3f}, gp); b.Box({.235f, -.0f, 0}, {.006f, .085f, .31f}, gp); // floor, back, front
        b.Box({0, -.03f, -.295f}, {.24f, .05f, .005f}, gp); b.Box({0, -.03f, .295f}, {.24f, .05f, .005f}, gp);
        b.Cylinder({.262f, 0, -.07f}, {.262f, 0, .07f}, .009f, .009f, steel, 10); for (float z : {-.07f, .07f}) b.Cylinder({.24f, 0, z}, {.262f, 0, z}, .006f, .006f, steel, 8);
        for (int i = 0; i < 9; i++) b.Box({-.15f + Hash1(i * 3.f) * .3f, -.07f, -.2f + Hash1(i * 5.f) * .4f}, {.012f, .006f, .02f}, S(i % 3 ? 0x9a9a9a : 0xb08040, M_METAL, .35f, .8f)); // loose screws, springs
        drawerMesh = Upload(b);
        Interact x; x.kind = InterKind::Drawer; x.name = "drawer"; x.mesh = drawerMesh;
        Pose p{{-3.67f + .15f, .5f, 1.6f}, {}};
        std::vector<ShapeDesc> sh; ShapeDesc f; f.half = {.24f, .005f, .3f}; f.local.p = {0, -.08f, 0}; sh.push_back(f);
        ShapeDesc fr; fr.half = {.006f, .085f, .31f}; fr.local.p = {.235f, 0, 0}; sh.push_back(fr);
        ShapeDesc bk; bk.half = {.005f, .05f, .3f}; bk.local.p = {-.235f, -.03f, 0}; sh.push_back(bk);
        for (float z : {-.295f, .295f}) { ShapeDesc s; s.half = {.24f, .05f, .005f}; s.local.p = {0, -.03f, z}; sh.push_back(s); }
        x.body = phys.AddDynamic(sh, p, 2.f, PMat::Metal, 0, L_MOVING, .6f, 0);
        x.constraint = phys.Slider(kNoBody, x.body, {1, 0, 0}, -.15f, .3f, 4.f);
        x.pose = {{-3.67f, .5f, 1.6f}, {}}; x.handleLocal = {{.27f, 0, 0}, {}};
        inter.push_back(x);
    }
    // ---------------- swinging booth door ----------------
    {
        MeshBuilder b; Surf door = S(0x8a8e88, M_PAINTED, .5f, .3f, 0, .6f);
        b.Box({.5f, 1.15f, 0}, {.48f, 1.1f, .025f}, door); b.Box({.5f, 1.7f, 0}, {.38f, .38f, .03f}, S(0x9fb6c4, M_GLASS, .05f));
        b.Cylinder({.88f, 1.05f, -.03f}, {.88f, 1.05f, -.07f}, .012f, .012f, steel, 8); b.Box({.88f, 1.05f, -.075f}, {.06f, .012f, .012f}, steel);
        doorMesh = Upload(b);
        Interact x; x.kind = InterKind::Door; x.name = "booth door"; x.mesh = doorMesh;
        ShapeDesc d; d.half = {.48f, 1.1f, .025f}; d.local.p = {.5f, 1.15f, 0};
        x.body = phys.AddDynamic({d}, {{6.5f, .12f, -6.f}, {}}, 12.f, PMat::SheetMetal, 0, L_MOVING, .5f, .2f);
        x.constraint = phys.Hinge(kNoBody, x.body, {6.5f, 1.f, -6.f}, {0, 1, 0}, -Rad(100), Rad(10), .5f);
        x.pose = {{6.5f, .12f, -6.f}, {}}; x.handleLocal = {{.88f, .93f, -.06f}, {}};
        inter.push_back(x);
    }
    // ---------------- magnifier lamp switch on the bench (visibly toggles) ----------------
    {
        MeshBuilder b; b.Box({0, 0, 0}, {.03f, .045f, .008f}, S(0xd8d0c0, M_PLAIN, .4f)); switchMesh = Upload(b);
        MeshBuilder l; l.Box({0, 0, .012f}, {.008f, .02f, .008f}, S(0x8a1a14, M_PLAIN, .4f)); buttonMesh = Upload(l);
        Interact x; x.kind = InterKind::Switch; x.name = "lamp switch"; x.mesh = switchMesh; x.pose = {{-3.94f, 1.2f, 2.2f}, Quat::AxisAngle({0, 1, 0}, PI * .5f)};
        x.handleLocal = {{0, 0, 0.02f}, {}}; x.on = true; int idx = (int)inter.size();
        x.onPress = [this, idx]() { inter[idx].on = !inter[idx].on; Sfx("fov_click", inter[idx].pose.p, .8f); };
        inter.push_back(x);
    }
    // ---------------- buttons: reset robot (bay workbench), reset range ----------------
    {
        MeshBuilder b; b.Cylinder({0, 0, 0}, {0, 0, .02f}, .03f, .03f, S(0xd03020, M_PLAIN, .4f), 16); b.Cylinder({0, 0, -.01f}, {0, 0, .0f}, .045f, .045f, S(0x222222), 16);
        MeshPtr bm = Upload(b);
        Interact r; r.kind = InterKind::Button; r.name = "RESET UNIT"; r.mesh = bm; r.pose = {{.74f, 1.15f, -21.5f}, Quat::AxisAngle({0, 1, 0}, PI * .5f)};
        r.handleLocal = {{0, 0, .02f}, {}}; r.onPress = [this]() { ResetRobot(); Sfx("status_beep", {.74f, 1.15f, -21.5f}); Toast("Robot reset at the bay workbench"); };
        inter.push_back(r);
        Interact g; g.kind = InterKind::Button; g.name = "RESET RANGE"; g.mesh = bm; g.pose = {{4.9f, 1.f, -17.5f}, Quat::AxisAngle({0, 1, 0}, -PI * .5f)};
        g.handleLocal = {{0, 0, .02f}, {}}; g.onPress = [this]() { ResetRange(); Sfx("status_beep", {4.9f, 1.f, -17.5f}); Toast("Range reset"); };
        inter.push_back(g);
    }
    // ---------------- hanging "BAY 3" sign swinging from its mount ----------------
    {
        MeshBuilder b; b.Box({0, -.25f, 0}, {.45f, .17f, .015f}, S(0xc9a032, M_PAINTED, .5f, .2f, 0, .7f));
        for (int s = -1; s <= 1; s += 2) b.Cylinder({s * .35f, 0, 0}, {s * .35f, -.09f, 0}, .004f, .004f, steel, 5);
        signMesh = Upload(b);
        Interact x; x.kind = InterKind::Sign; x.name = "sign"; x.mesh = signMesh;
        ShapeDesc d; d.half = {.45f, .17f, .02f}; d.local.p = {0, -.25f, 0};
        x.body = phys.AddDynamic({d}, {{-1.f, 3.4f, -17.2f}, {}}, 3.f, PMat::SheetMetal, 0, L_MOVING, .4f, .3f);
        x.constraint = phys.Hinge(kNoBody, x.body, {-1.f, 3.4f, -17.2f}, {1, 0, 0}, -Rad(70), Rad(70), .05f);
        x.pose = {{-1.f, 3.4f, -17.2f}, {}};
        inter.push_back(x);
        MeshBuilder m; m.Box({-1.f, 3.45f, -17.2f}, {.42f, .02f, .03f}, steel); AddStatic(m);
    }
    // ---------------- padded practice dummy (compresses and recovers) ----------------
    {
        MeshBuilder b; Surf pad = S(0x7a2a24, M_FABRIC, .9f), canvas = S(0xb0a080, M_FABRIC, .95f);
        b.Cylinder({0, 0, 0}, {0, .06f, 0}, .3f, .3f, S(0x222222, M_RUBBER, .9f), 16);
        b.Cylinder({0, .06f, 0}, {0, .55f, 0}, .06f, .06f, steel, 10);
        b.group = 1; b.Capsule({0, .75f, 0}, {0, 1.35f, 0}, .2f, pad, 16); b.Sphere({0, 1.68f, 0}, .14f, canvas, 12);
        for (int i = 0; i < 4; i++) b.Torus({0, .8f + i * .16f, 0}, {0, 1, 0}, .201f, .006f, S(0x3a1a14, M_FABRIC, .9f), 20, 4);
        dummyMesh = Upload(b);
        Interact x; x.kind = InterKind::Dummy; x.name = "dummy"; x.mesh = dummyMesh; x.pose = {{-5.6f, 0, -18.4f}, {}};
        ShapeDesc d; d.kind = ShapeDesc::Capsule; d.half = {.2f, .3f, 0}; d.local.p = {0, 1.05f, 0};
        ShapeDesc h; h.kind = ShapeDesc::Sphere; h.half = {.14f, 0, 0}; h.local.p = {0, 1.68f, 0};
        x.body = phys.AddKinematic({d, h}, x.pose, PMat::Soft, 0);
        inter.push_back(x);
    }
    // ---------------- sheet-metal panel (takes visible dents at the contact point) ----------------
    {
        MeshBuilder b; b.maxCell = .03f; b.Box({0, 0, 0}, {.012f, .6f, .9f}, S(0x9a9e9c, M_METAL, .3f, .85f), {}, 1); // only the face toward the room (+X)
        b.maxCell = 0; b.Box({-.006f, 0, 0}, {.006f, .62f, .92f}, S(0x55585a, M_METAL, .4f, .7f), {}, 63 & ~1);
        for (float y : {-.58f, .58f}) for (float z : {-.88f, .88f}) b.Sphere({.014f, y, z}, .01f, S(0x333333, M_METAL, .4f, .8f), 4);
        Interact x; x.kind = InterKind::SheetPanel; x.name = "sheet metal"; x.mesh = std::make_shared<Mesh>(); x.mesh->Upload(b, true);
        x.pose = {{-6.93f, 1.4f, -22.2f}, {}};
        ShapeDesc d; d.half = {.012f, .6f, .9f};
        x.body = phys.AddStatic({d}, x.pose, PMat::SheetMetal, 0);
        inter.push_back(x);
    }
    // ---------------- reactive plates + pop-up robot targets ----------------
    {
        MeshBuilder b; b.Cylinder({0, 0, 0}, {0, 0, -.012f}, .14f, .14f, S(0xd8d4c8, M_PAINTED, .4f, .5f, 0, .3f), 20); b.Cylinder({0, -.2f, -.006f}, {0, -.02f, -.006f}, .015f, .015f, S(0x333333, M_METAL), 6);
        plateMesh = Upload(b);
        for (int i = 0; i < 4; i++) {
            Target t; t.kind = 0; t.mesh = plateMesh; t.home = {{-3.f + i * 1.6f, .95f, -25.2f}, {}};
            ShapeDesc d; d.kind = ShapeDesc::Cylinder; d.half = {.14f, .008f, 0}; d.local = {{0, 0, -.006f}, Quat::AxisAngle({1, 0, 0}, PI * .5f)};
            ShapeDesc post; post.half = {.015f, .09f, .015f}; post.local.p = {0, -.11f, -.006f};
            t.body = phys.AddDynamic({d, post}, t.home, 2.5f, PMat::SheetMetal, 0, L_MOVING, .4f, .2f);
            t.hinge = phys.Hinge(kNoBody, t.body, t.home.p + Vec3(0, -.2f, 0), {1, 0, 0}, -Rad(85), Rad(5), .2f);
            phys.SetHingeMotor(t.hinge, true, 0, 2.f);
            targets.push_back(t);
            MeshBuilder st; st.Box(t.home.p + Vec3(0, -.58f, 0), {.03f, .38f, .03f}, S(0x333333, M_METAL, .5f, .6f)); st.Box(t.home.p + Vec3(0, -.94f, 0), {.2f, .02f, .2f}, S(0x333333, M_METAL, .5f, .6f)); AddStatic(st);
            phys.AddStaticBox(t.home.p + Vec3(0, -.58f, 0), {.03f, .38f, .03f}, PMat::Metal);
        }
        MeshBuilder rb; Surf tan = S(0xb0904a, M_PAINTED, .5f, .4f, 0, .6f);
        rb.RoundBox({0, .35f, 0}, {.16f, .2f, .06f}, .03f, tan); rb.RoundBox({0, .65f, 0}, {.09f, .08f, .07f}, .03f, tan);
        rb.Box({0, .66f, -.072f}, {.06f, .015f, .004f}, S(0xff4020, M_GLOW, .3f, 0, .8f)); rb.Box({0, .35f, -.062f}, {.08f, .08f, .002f}, S(0x222222));
        MeshPtr rmesh = Upload(rb);
        for (int i = 0; i < 3; i++) {
            Target t; t.kind = 1; t.mesh = rmesh; t.home = {{-2.4f + i * 2.f, 0.f, -23.6f}, {}};
            ShapeDesc d; d.half = {.16f, .2f, .06f}; d.local.p = {0, .35f, 0}; ShapeDesc h; h.half = {.09f, .08f, .07f}; h.local.p = {0, .65f, 0};
            t.body = phys.AddDynamic({d, h}, t.home, 6.f, PMat::Metal, 0, L_MOVING, .5f, .1f);
            t.hinge = phys.Hinge(kNoBody, t.body, t.home.p, {1, 0, 0}, -Rad(88), Rad(3), .3f);
            phys.SetHingeMotor(t.hinge, true, 0, 1.5f);
            targets.push_back(t);
        }
    }
    // ---------------- breakaway crates ----------------
    {
        MeshBuilder b; Surf w = S(0x8a6a42, M_WOOD, .8f);
        b.Box({0, 0, 0}, {.2f, .2f, .2f}, w); for (int s = -1; s <= 1; s += 2) { b.Box({0, s * .17f, -.205f}, {.2f, .025f, .006f}, S(0x6a4a2a, M_WOOD, .8f)); b.Box({0, s * .17f, .205f}, {.2f, .025f, .006f}, S(0x6a4a2a, M_WOOD, .8f)); }
        MeshPtr cm = Upload(b);
        MeshBuilder sb; sb.Box({0, 0, 0}, {.09f, .03f, .015f}, w); shardMesh = Upload(sb);
        for (int i = 0; i < 3; i++) {
            Item it; it.name = "Crate"; it.kind = ItemKind::Crate; it.mat = PMat::Wood; it.mass = 4.f; it.mesh = cm;
            ShapeDesc d; d.half = {.2f, .2f, .2f}; it.shapes = {d};
            AddItem(it, {{2.6f + (i % 2) * .45f, .2f + (i / 2) * .41f, -23.2f}, Quat::AxisAngle({0, 1, 0}, i * .3f)});
        }
        for (int i = 0; i < 12; i++) {   // shard pool (debris layer: no shard-shard collisions)
            Item it; it.name = "Shard"; it.kind = ItemKind::CrateShard; it.mat = PMat::Wood; it.mass = .3f; it.mesh = shardMesh; it.alive = false;
            ShapeDesc d; d.half = {.09f, .03f, .015f}; it.shapes = {d};
            int k = AddItem(it, {{0, -40.f - i, 0}, {}}); phys.SetLayer(items[k].body, L_DEBRIS); phys.SetGravityFactor(items[k].body, 0);
        }
    }
    // ---------------- maintenance robot with removable shell panels ----------------
    {
        Surf body = S(0xc8b060, M_PAINTED, .5f, .35f, 0, .65f), frame = S(0x3a3c3e, M_METAL, .45f, .7f), rub = S(0x1a1a1a, M_RUBBER, .8f);
        Surf pumpS = S(0x8a2a2a, M_RUBBER, .35f, 0, .15f), bellowS = S(0x2a2a2a, M_RUBBER, .6f), coolant = S(0x2a90c0, M_PLAIN, .2f, 0, .35f);
        MeshBuilder b;
        b.bone = RB_TORSO;
        // open chassis: spine, ribs, hips, legs
        b.Box({0, .45f, 0}, {.06f, .45f, .06f}, frame);
        for (int s = -1; s <= 1; s += 2) { b.Capsule({s * .12f, 0, 0}, {s * .12f, .45f, 0}, .06f, frame, 10); b.RoundBox({s * .12f, .02f, -.04f}, {.08f, .03f, .14f}, .02f, rub); }
        b.RoundBox({0, .5f, 0}, {.22f, .05f, .14f}, .03f, frame);
        for (int i = 0; i < 4; i++) { float y = .75f + i * .14f; b.Torus({0, y, 0}, {0, 1, 0}, .2f, .012f, frame, 20, 5, PI * 1.25f); }
        b.RoundBox({0, 1.4f, 0}, {.26f, .06f, .15f}, .03f, frame);              // shoulder yoke
        b.RoundBox({0, 1.1f, .14f}, {.22f, .3f, .02f}, .02f, body);             // back shell (fixed)
        // bundled cables + coolant lines (lean in to see them)
        b.Tube({{-.12f, 1.32f, .05f}, {-.15f, 1.15f, -.02f}, {-.05f, .95f, .02f}, {0, .78f, .0f}, {.04f, .6f, .03f}}, .012f, rub, 6);
        b.Tube({{-.1f, 1.33f, .06f}, {-.13f, 1.15f, 0}, {-.03f, .95f, .04f}, {.02f, .78f, .02f}, {.06f, .6f, .05f}}, .009f, S(0x6a1a14, M_RUBBER, .6f), 6);
        b.Tube({{-.08f, 1.34f, .07f}, {-.11f, 1.15f, .02f}, {-.01f, .95f, .06f}, {.04f, .78f, .04f}, {.08f, .6f, .06f}}, .008f, S(0x1a3a6a, M_RUBBER, .6f), 6);
        b.Tube({{.14f, 1.3f, -.02f}, {.1f, 1.08f, -.08f}, {.0f, 1.0f, -.06f}}, .011f, coolant, 8);
        b.Tube({{-.14f, 1.3f, -.02f}, {-.1f, 1.08f, -.08f}, {.0f, 1.0f, -.06f}}, .011f, coolant, 8);
        for (int i = 0; i < 3; i++) b.Sphere({-.06f + i * .06f, 1.36f, -.15f}, .012f, S(0x40ff60, M_GLOW, .2f, 0, 1.f), 5); // status lights (tinted at draw)
        b.bone = RB_HEAD; b.RoundBox({0, .12f, 0}, {.13f, .1f, .12f}, .04f, body); b.Box({0, .13f, -.122f}, {.1f, .025f, .005f}, S(0x60d0ff, M_GLOW, .2f, 0, .7f));
        b.Cylinder({0, 0, 0}, {0, .03f, 0}, .05f, .05f, frame, 10);
        for (int s = -1; s <= 1; s += 2) {
            b.bone = (uint8_t)(s < 0 ? RB_LUA : RB_RUA); b.Sphere({0, 0, 0}, .08f, body, 10); b.Capsule({0, 0, 0}, {0, -.32f, 0}, .05f, frame, 8);
            b.bone = (uint8_t)(s < 0 ? RB_LFA : RB_RFA); b.Capsule({0, 0, 0}, {0, -.3f, 0}, .045f, body, 8);
            for (int f = -1; f <= 1; f++) b.Capsule({f * .03f, -.3f, 0}, {f * .04f, -.38f, -.02f}, .014f, frame, 6);
        }
        b.bone = RB_PUMP; b.Sphere({0, 0, 0}, .075f, pumpS, 12); b.Cylinder({0, .07f, 0}, {0, .11f, 0}, .02f, .02f, frame, 8);
        for (int s = 0; s < 2; s++) { b.bone = (uint8_t)(s ? RB_BELL_R : RB_BELL_L);
            for (int k = 0; k < 7; k++) b.Torus({0, k * .028f, 0}, {0, 1, 0}, .055f + (k % 2) * .008f, .014f, bellowS, 14, 6);
            b.Cylinder({0, -.01f, 0}, {0, .18f, 0}, .05f, .05f, bellowS, 12); }
        robot.core = Upload(b);
        robot.base = kRobotHome;
        ShapeDesc tor; tor.half = {.24f, .45f, .16f}; tor.local.p = {0, 1.0f, 0}; ShapeDesc hd; hd.half = {.13f, .1f, .12f}; hd.local.p = {0, 1.62f, 0};
        ShapeDesc lg; lg.half = {.2f, .25f, .1f}; lg.local.p = {0, .25f, 0};
        robot.body = phys.AddKinematic({tor, hd, lg}, robot.base, PMat::Metal, 0);
        // removable panels: front chest, left side, right side
        for (int i = 0; i < 3; i++) {
            Item it; it.name = "Robot panel"; it.kind = ItemKind::Panel; it.mat = PMat::SheetMetal; it.mass = 1.2f;
            MeshBuilder pb; Vec3 half = i == 0 ? Vec3(.21f, .27f, .012f) : Vec3(.012f, .25f, .13f);
            pb.RoundBox({0, 0, 0}, half, .01f, body);
            for (int k = 0; k < 4; k++) pb.Sphere({(k % 2 ? 1 : -1) * (half.x - .02f) * (i == 0), (k / 2 ? 1 : -1) * (half.y - .02f), (k % 2 ? 1 : -1) * (half.z - .02f) * (i != 0) + (i == 0 ? -half.z : 0)}, .008f, frame, 4);
            if (i == 0) pb.Box({0, .12f, -.013f}, {.12f, .025f, .002f}, S(0x222222, M_PLAIN, .6f));
            it.mesh = Upload(pb); ShapeDesc d; d.half = half; it.shapes = {d};
            GrabPoint g; g.pose = GP_FLAT; g.radius = .12f;
            Pose ig; ig.q = i == 0 ? Quat::AxisAngle({0, 1, 0}, 0) : Quat::AxisAngle({0, 1, 0}, i == 1 ? PI * .5f : -PI * .5f);
            ig.p = {0, 0, 0}; g.local = Pose{{0.045f, 0, -.05f}, {}} ; it.grabs = {g};
            Pose local = i == 0 ? Pose{{0, 1.08f, -.17f}, {}} : Pose{{i == 1 ? -.25f : .25f, 1.08f, -.02f}, {}};
            robot.panelHome[i] = local;
            int k = AddItem(it, robot.base * local);
            phys.SetMotionDynamic(items[k].body, false); robot.panelItems[i] = k;
        }
        PlayParams p; p.pos = robot.base.p + Vec3(0, 1.1f, 0); p.loop = true; p.gain = .5f; p.maxDist = 14;
        robot.breathVoice = mix->Play("sfx/bellows_breath", p);
    }
    // ---------------- projectile / flash meshes ----------------
    { MeshBuilder b; b.Sphere({0, 0, 0}, .03f, S(0xc08a40, M_METAL, .3f, .9f), 6); projMesh = Upload(b);
      MeshBuilder f; f.Sphere({0, 0, 0}, .04f, S(0xffd080, M_GLOW, .2f, 0, 1.f), 6); flashMesh = Upload(f); }
    // ---------------- player's boots (visible when looking down, and on camera) ----------------
    { MeshBuilder b; Surf leather = S(0x3a2a1e, M_PLAIN, .6f), sole = S(0x111111, M_RUBBER, .9f);
      for (int s = -1; s <= 1; s += 2) { b.RoundBox({s * .1f, .055f, -.03f}, {.05f, .05f, .13f}, .03f, leather); b.Box({s * .1f, .012f, -.03f}, {.055f, .012f, .135f}, sole); b.Cylinder({s * .1f, .08f, .05f}, {s * .1f, .32f, .06f}, .055f, .06f, S(0x2a3038, M_FABRIC, .9f), 10, false); }
      bootMesh = Upload(b); }
}

void Game::TriggerShutter() {
    if (shutterWarn > 0 || shutterLifting) return;
    shutterWarn = 0.6f;   // half a second of warning: the clunk comes first
    Sfx("shutter_clunk", {-1.f, 3.6f, -16.f}, 1.f); Sfx("servo", {-1.f, 1.5f, -20.5f}, .8f);
    for (size_t i = 0; i < npcs.size(); i++) if (Length(npcs[i].headPos - headWorld.p) < 9 && !(npcs[i].voice && mix->Playing(npcs[i].voice))) { Respond((int)i, "ev_shutter"); break; }
}

void Game::UpdateShutter() {
    auto& x = inter[0];
    if (shutterWarn > 0) { shutterWarn -= dt; if (shutterWarn <= 0) { shutterLifting = true; shutterTarget = 2.7f; PlayParams p; p.pos = {-1.f, 3.4f, -16.f}; p.loop = true; p.gain = .8f; motorV = mix->Play("sfx/shutter_motor", p); } }
    float prev = shutterH;
    float speed = shutterLifting ? .8f : .6f;
    if (std::fabs(shutterTarget - shutterH) > .001f) shutterH += Clamp(shutterTarget - shutterH, -speed * dt, speed * dt);
    if (shutterLifting && shutterH >= shutterTarget - .001f) {
        shutterLifting = false; shutterOpenedOnce = true; shutterCycles++; shutterTimer = 6.f;
        if (motorV) { mix->Stop(motorV, .1f); motorV = 0; } Sfx("shutter_stop", {-1.f, 3.4f, -16.f});
        robot.walking = true; robot.stepT = 0;
    }
    if (!shutterLifting && shutterTimer > 0) {
        shutterTimer -= dt;
        if (shutterTimer <= 0) {
            // after the first job the bay stays open as the sandbox range
            if (mission >= MissionState::Captured) { shutterTarget = 2.7f; }
            else { shutterTarget = .45f; PlayParams p; p.pos = {-1.f, 3.4f, -16.f}; p.loop = true; p.gain = .6f; motorV = mix->Play("sfx/shutter_motor", p); }
        }
    }
    if (motorV && !shutterLifting && std::fabs(shutterTarget - shutterH) < .001f) { mix->Stop(motorV, .1f); motorV = 0; Sfx("shutter_stop", {-1.f, 3.4f, -16.f}, .7f); }
    x.pose.p.y = shutterH; phys.MoveKinematic(x.body, x.pose, dt); (void)prev;
}

void Game::ResetRobot() {
    robot.shoulderDent = robot.bellowsDamage = robot.pumpDamage = 0; robot.armDroop = 0;
    for (int i = 0; i < 3; i++) {
        int k = robot.panelItems[i]; if (k < 0) continue;
        for (int h = 0; h < 2; h++) if (hands[h].heldItem == k) Release(h, false);
        phys.SetMotionDynamic(items[k].body, false); phys.SetPose(items[k].body, robot.base * robot.panelHome[i]); robot.panelAttached[i] = true;
    }
}

void Game::ResetRange() {
    for (auto& t : targets) { phys.SetPose(t.body, t.home); phys.SetVel(t.body, {0, 0, 0}, {0, 0, 0}); t.hit = false; }
    for (auto& it : items) {
        if (it.kind == ItemKind::Crate) { it.alive = true; phys.SetLayer(it.body, L_MOVING); phys.SetGravityFactor(it.body, 1); phys.SetPose(it.body, it.home); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0}); }
        if (it.kind == ItemKind::CrateShard && it.alive) { it.alive = false; phys.SetGravityFactor(it.body, 0); phys.SetPose(it.body, {{0, -40.f - it.id * .5f, 0}, {}}); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0}); }
        if ((it.kind == ItemKind::Sidearm || it.kind == ItemKind::Launcher || it.kind == ItemKind::Baton) && it.heldBy[0] < 0) { phys.SetPose(it.body, it.home); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0}); }
        if (it.maxAmmo) it.ammo = it.maxAmmo;
    }
    for (auto& x : inter) if (x.kind == InterKind::SheetPanel) { // hammer the dents back out
        MeshBuilder b; b.maxCell = .03f; (void)b;
        for (auto& v : x.mesh->cpu) if (v.px > 0) v.px = .012f; x.mesh->UpdateVertices(); x.hits = 0;
    }
    for (auto& p : projectiles) if (p.alive) { p.alive = false; if (p.body != kNoBody) { phys.Remove(p.body); p.body = kNoBody; } }
}

void Game::SpawnSparks(const Vec3& p, const Vec3& n, Color c, int count) {
    for (int i = 0; i < count; i++) {
        if (particles.size() > 80) particles.erase(particles.begin());
        Particle q; q.pos = p; Vec3 r{Hash1(time * 13 + i) - .5f, Hash1(time * 7 + i * 3) - .5f, Hash1(time * 5 + i * 7) - .5f};
        q.vel = Normalize(n + r * 1.4f) * (1.5f + Hash1(i + time) * 2.5f); q.life = .35f + Hash1(i * 9 + time) * .3f; q.size = .006f; q.c = c;
        particles.push_back(q);
    }
}

void Game::HitInteract(int idx, const Vec3& p, const Vec3& dir, float strength) {
    auto& x = inter[idx];
    switch (x.kind) {
        case InterKind::Dummy: {
            Vec3 lp = x.pose.Inverse() * p; Vec3 ld = x.pose.q.Conj() * dir; ld.y = 0;
            x.deform = {lp.x, lp.y, lp.z, 0}; x.deformDir = Normalize(ld); x.deformAmt = std::min(1.f, x.deformAmt + strength / 5.f);
            Sfx("impact_soft", p, Clamp(strength / 4, .2f, 1.f)); break;
        }
        case InterKind::SheetPanel: {
            if (strength < 1.2f) break;
            Vec3 lp = x.pose.Inverse() * p; float depth = std::min(.035f, strength * .006f), r = .07f + std::min(.08f, strength * .01f);
            for (auto& v : x.mesh->cpu) if (v.px > 0) {
                float d = std::sqrt((v.py - lp.y) * (v.py - lp.y) + (v.pz - lp.z) * (v.pz - lp.z));
                if (d < r) { float f = .5f + .5f * std::cos(d / r * PI); float nx = .012f - depth * f; if (nx < v.px) v.px = nx;
                    // tilt normals toward the dent centre for visible shading
                    Vec3 n = Normalize(Vec3(1, (lp.y - v.py) * 6.f * f, (lp.z - v.pz) * 6.f * f) ); v.nx = (int8_t)(n.x * 127); v.ny = (int8_t)(n.y * 127); v.nz = (int8_t)(n.z * 127); }
            }
            x.mesh->UpdateVertices(); x.hits++;
            break;
        }
        default: break;
    }
}

void Game::Explode(const Vec3& p, float radius, float impulse) {
    std::vector<BodyHandle> bodies; phys.OverlapSphere(p, radius, bodies);
    for (auto b : bodies) {
        if (!phys.Valid(b) || phys.Mass(b) <= 0) continue;
        Vec3 c = phys.GetCOM(b); Vec3 d = c - p; float dist = Length(d);
        float f = impulse * (1 - Saturate(dist / radius)); phys.AddImpulse(b, Normalize(d + Vec3(0, .3f, 0)) * f, c);
    }
    for (size_t k = 0; k < inter.size(); k++) if (inter[k].kind == InterKind::Dummy || inter[k].kind == InterKind::SheetPanel) {
        Vec3 c = inter[k].pose.p + Vec3(0, 1.f, 0); if (Length(c - p) < radius * 1.3f) HitInteract((int)k, p, Normalize(c - p), 6.f);
    }
    Pose rp = phys.GetPose(robot.body); if (Length(rp.p + Vec3(0, 1, 0) - p) < radius * 1.5f) { robot.pumpDamage = std::min(1.f, robot.pumpDamage + .35f); robot.bellowsDamage = std::min(1.f, robot.bellowsDamage + .3f); }
    for (auto& it : items) if (it.kind == ItemKind::Crate && it.alive && Length(phys.GetPose(it.body).p - p) < radius) it.lastImpact = 9.f;
    SpawnSparks(p, {0, 1, 0}, Hex(0xffb050), 16); Sfx("slug_burst", p, 1.f);
    R->lights.push_back({p, {3, 2, 1, 1}, 4});
}

void Game::Fire(int hi, Item& it) {
    Pose body = phys.GetPose(it.body);
    if (it.ammo <= 0) { Sfx("empty_click", body.p, .7f); Haptic(hi, .1f, .02f); return; }
    if (it.kind == ItemKind::Launcher) {
        bool steady = it.heldBy[1] >= 0;
        Vec3 muzzle = body * Vec3(0, 0, -.44f), dir = body.Fwd();
        Projectile pr; pr.alive = true; pr.life = 4; pr.pos = muzzle;
        ShapeDesc d; d.kind = ShapeDesc::Sphere; d.half = {.03f, 0, 0};
        pr.body = phys.AddDynamic({d}, {muzzle, body.q}, .4f, PMat::Metal, 9999, L_MOVING, .5f, .1f);
        Vec3 spread = steady ? Vec3(0, 0, 0) : Vec3(Hash1(time) - .5f, Hash1(time * 3) - .5f, 0) * .05f;
        phys.SetVel(pr.body, Normalize(dir + spread) * 26.f, {0, 0, 0});
        projectiles.push_back(pr);
        Sfx("launcher_thump", muzzle, 1.f); Haptic(hi, 1.f, .12f); if (it.heldBy[1] >= 0) Haptic(it.heldBy[1], .7f, .1f);
        it.recoil = 1.f; it.ammo--;
        phys.AddImpulse(it.body, -dir * 3.f, muzzle);
    } else {
        Vec3 muzzle = body * Vec3(0, .005f, -.14f), dir = body.Fwd();
        RayHit hit;
        if (phys.RayCast(muzzle, muzzle + dir * 60.f, hit, it.body)) {
            if (phys.Mass(hit.body) > 0) phys.AddImpulse(hit.body, dir * 5.f, hit.point);
            SpawnSparks(hit.point, hit.normal, Hex(0x80ffb0), 6);
            ImpactSound(phys.Material(hit.body), hit.point, 4.f);
            for (size_t k = 0; k < inter.size(); k++) if (inter[k].body == hit.body) HitInteract((int)k, hit.point, dir, 5.f);
            bool robotHit = hit.body == robot.body;   // shots that land on an attached shell panel still hurt the robot
            for (int i = 0; i < 3; i++) if (robot.panelAttached[i] && robot.panelItems[i] >= 0 && items[robot.panelItems[i]].body == hit.body) robotHit = true;
            if (robotHit) { Pose rp = phys.GetPose(robot.body); Vec3 lp = rp.Inverse() * hit.point;
                if (lp.y > 1.25f && std::fabs(lp.x) > .15f) robot.shoulderDent = std::min(1.f, robot.shoulderDent + .25f);
                else if (lp.y > .85f) robot.bellowsDamage = std::min(1.f, robot.bellowsDamage + .2f); else robot.pumpDamage = std::min(1.f, robot.pumpDamage + .2f); }
            for (auto& c : items) if (c.kind == ItemKind::Crate && c.body == hit.body) c.lastImpact = 9.f;
        }
        Sfx("sidearm_shot", muzzle, 1.f); Haptic(hi, .8f, .06f);
        R->lights.push_back({muzzle, {2.f, 3.f, 2.f, 1}, 2.5f});
        it.recoil = 1.f; it.ammo--;
        phys.AddImpulse(it.body, Vec3(0, .6f, 0) + (-dir * .6f), body * Vec3(0, .03f, -.1f));
    }
}

void Game::UpdateSandbox() {
    UpdateShutter();
    // ---- booth door: the broken latch lets it swing in the wind
    for (auto& x : inter) {
        if (x.kind == InterKind::Door) {
            bool held = (hands[0].heldConstraintBody >= 0 && &inter[hands[0].heldConstraintBody] == &x) || (hands[1].heldConstraintBody >= 0 && &inter[hands[1].heldConstraintBody] == &x);
            if (!held) { float gust = std::sin(time * .7f) * .6f + std::sin(time * 1.9f + 1) * .3f; phys.AddImpulse(x.body, Vec3(0, 0, gust * 2.f * dt), phys.GetPose(x.body) * Vec3(.9f, 1.f, 0)); }
            float av = Length(phys.AngVel(x.body));
            x.timer -= dt; if (av > .9f && x.timer <= 0) { Sfx("door_creak", x.pose.p + Vec3(.5f, 1, 0), Clamp(av / 3, .2f, .7f)); x.timer = 1.2f; }
        }
        if (x.kind == InterKind::Sign) { float av = Length(phys.AngVel(x.body)); x.timer -= dt; if (av > 1.2f && x.timer <= 0) { Sfx("sign_creak", x.pose.p, .5f); x.timer = .9f; } }
        if (x.kind == InterKind::Dummy) { x.deformAmt = std::max(0.f, x.deformAmt - dt * 1.8f); }   // padding recovers
        if (x.kind == InterKind::Switch || x.kind == InterKind::Button) { x.anim = Lerp(x.anim, 0.f, Damp(10, dt)); }
    }
    // poke buttons / switches with the index fingertip
    for (int h = 0; h < 2; h++) for (auto& x : inter) {
        if (x.kind != InterKind::Button && x.kind != InterKind::Switch) continue;
        Vec3 c = x.pose * x.handleLocal.p; float d = Length(hands[h].indexTip - c);
        if (d < .03f && x.timer <= 0 && hands[h].heldItem < 0) { if (x.onPress) x.onPress(); x.timer = .6f; x.anim = 1; Haptic(h, .5f, .04f); }
        if (x.timer > 0) x.timer -= dt * .5f;
    }
    // ---- reactive targets: pop back up after a few seconds
    for (auto& t : targets) {
        Pose p = phys.GetPose(t.body); float ang = AngleBetween(p.q, t.home.q);
        if (ang > Rad(35)) { if (!t.hit) { t.hit = true; t.upTimer = 3.f; if (t.kind == 0) Sfx("plate_ding", p.p, .8f); else Sfx("servo", p.p, .6f); } phys.SetHingeMotor(t.hinge, false, 0); }
        if (t.hit) { t.upTimer -= dt; if (t.upTimer <= 0) { phys.SetHingeMotor(t.hinge, true, 0, 1.5f); if (ang < Rad(8)) t.hit = false; } }
    }
    // ---- crates break when hit hard
    for (auto& it : items) {
        if (it.kind != ItemKind::Crate || !it.alive) continue;
        bool hard = it.lastImpact > 8.f || (Length(phys.LinVel(it.body)) > 7.f && it.heldBy[0] < 0);
        if (!hard) continue;
        Pose p = phys.GetPose(it.body); it.alive = false; it.lastImpact = 0;
        phys.SetPose(it.body, {{0, -60.f - it.id, 0}, {}}); phys.SetGravityFactor(it.body, 0); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0});
        int spawned = 0;
        for (auto& s : items) if (s.kind == ItemKind::CrateShard && !s.alive && spawned < 6) {
            s.alive = true; spawned++; phys.SetGravityFactor(s.body, 1);
            Vec3 off{(Hash1(spawned * 3.f) - .5f) * .3f, (Hash1(spawned * 5.f)) * .3f, (Hash1(spawned * 7.f) - .5f) * .3f};
            phys.SetPose(s.body, {p.p + off, Quat::Euler(off.x * 5, off.y * 5, off.z * 5)});
            phys.SetVel(s.body, Normalize(off + Vec3(0, .3f, 0)) * 3.f, off * 10.f);
        }
        Sfx("break_wood", p.p, 1.f);
    }
    // ---- projectiles: burst on first contact
    auto imps = std::vector<Impact>();
    for (auto& pr : projectiles) {
        if (!pr.alive) continue;
        pr.life -= dt; Vec3 v = phys.LinVel(pr.body); Pose p = phys.GetPose(pr.body);
        bool hitSomething = pr.life < 3.95f && Length(v) < 14.f;
        if (hitSomething || pr.life <= 0) { Explode(p.p, 1.6f, 9.f); phys.Remove(pr.body); pr.body = kNoBody; pr.alive = false; }
    }
    projectiles.erase(std::remove_if(projectiles.begin(), projectiles.end(), [](const Projectile& p) { return !p.alive; }), projectiles.end());
    for (auto& it : items) if (it.recoil > 0) it.recoil = std::max(0.f, it.recoil - dt * 6);
    // ---- particles
    for (auto& q : particles) { q.vel.y -= 9.8f * dt; q.pos += q.vel * dt; q.life -= dt; }
    particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& q) { return q.life <= 0; }), particles.end());

    // ---- maintenance robot: pump, bellows, arms, status lights driven by its condition
    Robot& r = robot;
    float pumpRate = 1.2f * (1 + r.pumpDamage * .6f);
    float jitter = r.pumpDamage > .3f ? (Hash1(std::floor(time * 3)) - .5f) * r.pumpDamage * 1.4f : 0;
    float prevPump = r.pumpPhase; r.pumpPhase += dt * pumpRate * (1 + jitter);
    if (std::floor(r.pumpPhase) != std::floor(prevPump)) Sfx("pump_beat", r.base * Vec3(0, 1.0f, 0), .35f + r.pumpDamage * .3f, 1 - r.pumpDamage * .2f);
    r.breathPhase += dt * (0.33f + r.bellowsDamage * .15f);
    r.lightPhase += dt * pumpRate * (r.pumpDamage > .4f ? 1.7f + std::sin(time * 3.3f) : 1.f);
    if (r.breathVoice) { mix->SetPitch(r.breathVoice, 1 - r.bellowsDamage * .2f); }
    static bool wheezing = false;
    if ((r.bellowsDamage > .35f) != wheezing) { wheezing = r.bellowsDamage > .35f; if (r.breathVoice) mix->Stop(r.breathVoice, .3f);
        PlayParams p; p.pos = r.base.p + Vec3(0, 1.1f, 0); p.loop = true; p.gain = .55f; p.maxDist = 14; r.breathVoice = mix->Play(wheezing ? "sfx/bellows_wheeze" : "sfx/bellows_breath", p); }
    r.armDroop = Lerp(r.armDroop, r.shoulderDent, Damp(2, dt));
    // test-rig motion: the "something" behind the shutter
    bool active = shutterLifting || shutterTimer > 0 || (shutterH > 1.5f);
    r.servoT += dt; float swing = active ? std::sin(time * 2.2f) : std::sin(time * .7f) * .3f;
    Pose base = kRobotHome; if (r.walking && active) base.p.z += Smooth(std::min(1.f, (shutterTimer > 0 ? 6.f - shutterTimer : 1.f) / 1.5f)) * .6f;
    r.base = Lerp(r.base, base, Damp(2, dt));
    phys.MoveKinematic(r.body, r.base, dt);
    for (int i = 0; i < 3; i++) { int k = r.panelItems[i]; if (k >= 0 && r.panelAttached[i]) {
        if (items[k].heldBy[0] >= 0) { r.panelAttached[i] = false; Sfx("panel_pop", phys.GetPose(items[k].body).p, .8f); }
        else phys.SetPose(items[k].body, r.base * r.panelHome[i], false); } }
    Mat4 B[RB_COUNT]; Pose rb = r.base;
    B[RB_TORSO] = Mat4::FromPose(rb);
    B[RB_HEAD] = Mat4::FromPose(rb * Pose{{0, 1.48f, 0}, Quat::AxisAngle({0, 1, 0}, std::sin(time * .9f) * .4f * (active ? 1.f : .3f))});
    for (int s = -1; s <= 1; s += 2) {
        float droop = s > 0 ? r.armDroop : 0;
        float lift = (s > 0 ? swing : -swing * .6f) * (1 - droop) * .9f - droop * .1f;
        float twitch = droop > .3f ? std::sin(time * 17.f) * .05f * droop : 0;
        Pose ua = rb * Pose{{s * .3f, 1.38f - droop * .06f, 0}, Quat::AxisAngle({1, 0, 0}, lift + twitch) * Quat::AxisAngle({0, 0, 1}, s * (.15f - droop * .1f))};
        Pose fa = ua * Pose{{0, -.32f, 0}, Quat::AxisAngle({1, 0, 0}, (active ? .6f + .4f * std::sin(time * 2.2f + s) : .3f) * (1 - droop * .8f))};
        B[s < 0 ? RB_LUA : RB_RUA] = Mat4::FromPose(ua); B[s < 0 ? RB_LFA : RB_RFA] = Mat4::FromPose(fa);
    }
    float beat = std::pow(std::max(0.f, std::sin(r.pumpPhase * 2 * PI)), 4.f);
    B[RB_PUMP] = Mat4::FromPose(rb * Pose{{0, 1.0f, -.02f}, {}}, Vec3(1, 1, 1) * (1 + beat * .14f));
    for (int s = 0; s < 2; s++) {
        float ph = r.breathPhase * 2 * PI + (s ? .0f : .0f);
        float amp = s == 1 ? 1 - r.bellowsDamage * .7f : 1.f;            // a damaged bellows moves unevenly
        float uneven = s == 1 && r.bellowsDamage > .2f ? std::sin(time * 9.f) * .08f * r.bellowsDamage : 0;
        float sc = 1 + (std::sin(ph) * .5f + .5f) * .35f * amp + uneven;
        B[s ? RB_BELL_R : RB_BELL_L] = Mat4::FromPose(rb * Pose{{s ? .13f : -.13f, .78f, -.03f}, {}}, {1, sc, 1});
    }
    for (int k = 0; k < RB_COUNT; k++) r.bones[k] = B[k];
    (void)imps;
}

void Game::DrawSandbox() {
    for (auto& x : inter) {
        if (!x.mesh) continue;
        DrawItem d; d.mesh = x.mesh.get(); Pose p = x.body != kNoBody ? phys.GetPose(x.body) : x.pose;
        if (x.kind == InterKind::Switch) { DrawItem s; s.mesh = buttonMesh.get(); s.model = Mat4::FromPose(x.pose * Pose{{0, 0, 0}, Quat::AxisAngle({1, 0, 0}, x.on ? .5f : -.5f)}); s.ambient = SampleLight(x.pose.p); R->Add(s); }
        if (x.kind == InterKind::Button) p = p * Pose{{0, 0, -x.anim * .012f}, {}};
        d.model = Mat4::FromPose(p); d.ambient = SampleLight(p.p + Vec3(0, .5f, 0)) + Vec3(.02f, .02f, .02f);
        if (x.kind == InterKind::Dummy && x.deformAmt > 0) {
            // compress the padding around the contact point; it springs back over time
            float a = x.deformAmt; float wob = std::sin((1 - a) * 18.f) * .2f * a;
            d.deform = {x.deform.x, x.deform.y, x.deform.z, (a + wob) * .09f}; d.deform2 = {x.deformDir.x, 0, x.deformDir.z, .2f};
        }
        if (x.kind == InterKind::Shutter || x.kind == InterKind::SheetPanel || x.kind == InterKind::Drawer) d.ambient = d.ambient + SampleLight(p.p + Vec3(0, .1f, 0)) * .3f;
        R->Add(d);
        if (x.kind == InterKind::Button) { Pose tp = x.pose * Pose{{0, .07f, .01f}, {}}; R->Text(x.name, tp, .025f, {1, .9f, .6f, 1}, 1); }
    }
    for (auto& t : targets) { DrawItem d; d.mesh = t.mesh.get(); d.model = Mat4::FromPose(phys.GetPose(t.body)); d.ambient = SampleLight(t.home.p); R->Add(d); }
    // robot (status light tint shows pump rhythm)
    DrawItem d; d.mesh = robot.core.get(); d.model = Mat4::Identity(); d.bones = robot.bones; d.boneCount = RB_COUNT; d.ambient = SampleLight(robot.base.p + Vec3(0, 1, 0)) + Vec3(.03f, .03f, .03f);
    float lp = std::sin(robot.lightPhase * 2 * PI) * .5f + .5f;
    d.tint = {1, 1, 1, 1}; R->Add(d);
    R->lights.push_back({robot.base * Vec3(0, 1.36f, -.2f), {robot.pumpDamage > .4f ? 1.2f * lp : .2f * lp, .9f * lp * (1 - robot.pumpDamage * .5f), .3f * lp, 1}, 1.2f});
    // projectiles, particles
    for (auto& pr : projectiles) if (pr.alive) { DrawItem q; q.mesh = projMesh.get(); q.model = Mat4::FromPose(phys.GetPose(pr.body)); q.ambient = {.3f, .3f, .3f}; R->Add(q); }
    for (auto& q : particles) { DrawItem s; s.mesh = flashMesh.get(); s.model = Mat4::FromPose({q.pos, {}}, Vec3(1, 1, 1) * (q.size / .04f) * Saturate(q.life * 3)); s.tint = {q.c.r * 2, q.c.g * 2, q.c.b * 2, 1}; s.dynamicLit = false; R->Add(s); }
    // shutter warning glow and the "BAY 3" lettering
    R->Text("BAY 3", {{-1.f, 4.16f, -15.78f}, {}}, .2f, {.12f, .1f, .08f, 1}, 1);
}
