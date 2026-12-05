// Level construction: camera repair shop, service courtyard, Bay Three, security booth.
#include "gameclass.h"

void SetIndoorBoxes(const Vec4* boxes);
void SetSignRect(Vec4 s);

namespace {
// palette (restrained, grounded)
const Surf kPlaster = S(0x6f6a60, M_CONCRETE, .9f), kPlasterDark = S(0x4a4640, M_CONCRETE, .9f), kTile = S(0xb9b2a2, M_TILE, .5f);
const Surf kWood = S(0x6b4a2e, M_WOOD, .6f), kWoodDark = S(0x3e2a1a, M_WOOD, .6f), kRubber = S(0x1d1f1e, M_RUBBER, .95f);
const Surf kSteel = S(0x8a8d8f, M_METAL, .35f, .8f), kSteelDark = S(0x3b3e40, M_METAL, .45f, .7f);
const Surf kPave = S(0x2a2c2e, M_PAVEMENT, .5f), kConcrete = S(0x55534e, M_CONCRETE, .9f), kBrick = S(0x5a3a2e, M_CONCRETE, .85f);
const Surf kPaintGreen = S(0x3c5a4a, M_PAINTED, .55f, .2f, 0, .4f), kPaintYellow = S(0xb8902a, M_PAINTED, .5f, .2f, 0, .5f);
const Surf kPaintBlue = S(0x2f4a66, M_PAINTED, .5f, .2f, 0, .3f), kPaintRed = S(0x8e2b27, M_PAINTED, .45f, .25f, 0, .45f);
const Surf kGlass = S(0x9fb6c4, M_GLASS, .05f), kPaper = S(0xe6dfcc, M_PAPER, .9f), kPhoto = S(0xc8b89a, M_PHOTO, .8f);
const Surf kLine = S(0xd8d2b8, M_LINE, .6f), kLineYellow = S(0xc9a032, M_LINE, .6f), kGrate = S(0x55585a, M_GRATE, .4f, .7f);
const Surf kCable = S(0x111111, M_RUBBER, .6f), kCableRed = S(0x6a1a14, M_RUBBER, .6f);
}

struct LevelBuilder {
    Game& g; MeshBuilder b;
    explicit LevelBuilder(Game& gg) : g(gg) { b.maxCell = 0.35f; }
    // solid axis-aligned box: render + collide + occlude
    void Solid(const Vec3& mn, const Vec3& mx, const Surf& s, PMat m = PMat::Concrete, bool occlude = true, bool collide = true, unsigned mask = 63) {
        Vec3 c = (mn + mx) * .5f, h = (mx - mn) * .5f;
        b.Box(c, h, s, {}, mask);
        if (collide) g.phys.AddStaticBox(c, h, m);
        if (occlude) g.occluders.push_back({mn, mx});
    }
    void Deco(const Vec3& c, const Vec3& h, const Surf& s, const Quat& q = {}) { float mc = b.maxCell; b.maxCell = 0; b.Box(c, h, s, q); b.maxCell = mc; }
    void DecoCol(const Vec3& c, const Vec3& h, const Surf& s, PMat m, const Quat& q = {}) { Deco(c, h, s, q); g.phys.AddStaticBox(c, h, m, q); }
    // wall along X (constant z) from x0..x1 with rectangular openings {x0,x1,y0,y1}
    void WallX(float z, float x0, float x1, float y0, float y1, float th, const Surf& s, std::vector<Vec4> holes = {}, PMat m = PMat::Concrete) {
        std::vector<float> xs{x0, x1}; for (auto& h : holes) { xs.push_back(h.x); xs.push_back(h.y); }
        std::sort(xs.begin(), xs.end());
        for (size_t i = 0; i + 1 < xs.size(); i++) {
            float a = xs[i], c = xs[i + 1]; if (c - a < 1e-3f) continue; float mid = (a + c) * .5f;
            std::vector<float> ys{y0, y1};
            for (auto& h : holes) if (mid > h.x && mid < h.y) { ys.push_back(h.z); ys.push_back(h.w); }
            std::sort(ys.begin(), ys.end());
            for (size_t j = 0; j + 1 < ys.size(); j++) {
                float ym = (ys[j] + ys[j + 1]) * .5f; bool hole = false;
                for (auto& h : holes) if (mid > h.x && mid < h.y && ym > h.z && ym < h.w) hole = true;
                if (!hole && ys[j + 1] - ys[j] > 1e-3f) Solid({a, ys[j], z - th}, {c, ys[j + 1], z + th}, s, m);
            }
        }
    }
    void WallZ(float x, float z0, float z1, float y0, float y1, float th, const Surf& s, std::vector<Vec4> holes = {}, PMat m = PMat::Concrete) {
        std::vector<float> zs{z0, z1}; for (auto& h : holes) { zs.push_back(h.x); zs.push_back(h.y); }
        std::sort(zs.begin(), zs.end());
        for (size_t i = 0; i + 1 < zs.size(); i++) {
            float a = zs[i], c = zs[i + 1]; if (c - a < 1e-3f) continue; float mid = (a + c) * .5f;
            std::vector<float> ys{y0, y1};
            for (auto& h : holes) if (mid > h.x && mid < h.y) { ys.push_back(h.z); ys.push_back(h.w); }
            std::sort(ys.begin(), ys.end());
            for (size_t j = 0; j + 1 < ys.size(); j++) {
                float ym = (ys[j] + ys[j + 1]) * .5f; bool hole = false;
                for (auto& h : holes) if (mid > h.x && mid < h.y && ym > h.z && ym < h.w) hole = true;
                if (!hole && ys[j + 1] - ys[j] > 1e-3f) Solid({x - th, ys[j], a}, {x + th, ys[j + 1], c}, s, m);
            }
        }
    }
    void Light(const Vec3& p, Color c, float range, Vec3 dir = {0, -1, 0}, float cosOuter = -2) { g.staticLights.push_back({p, c, range, dir, cosOuter}); }
};

void Game::AddStatic(MeshBuilder& b, bool glass) {
    if (!glass) BakeLighting(b);
    auto m = std::make_shared<Mesh>(); m->Upload(b);
    (glass ? glassMeshes : staticMeshes).push_back(m);
}

static bool SegBox(const Vec3& a, const Vec3& d, float len, const Vec3& mn, const Vec3& mx) {
    float t0 = 0, t1 = len;
    for (int i = 0; i < 3; i++) {
        if (std::fabs(d[i]) < 1e-7f) { if (a[i] < mn[i] || a[i] > mx[i]) return false; continue; }
        float inv = 1.f / d[i], ta = (mn[i] - a[i]) * inv, tb = (mx[i] - a[i]) * inv;
        if (ta > tb) std::swap(ta, tb);
        t0 = std::max(t0, ta); t1 = std::min(t1, tb); if (t0 > t1) return false;
    }
    return true;
}
bool Game::Occluded(const Vec3& a, const Vec3& b) const {
    Vec3 d = b - a; float len = Length(d); if (len < 1e-4f) return false; d = d / len;
    for (auto& o : occluders) if (SegBox(a, d, len - 0.05f, o.mn, o.mx)) return true;
    return false;
}

void Game::BakeLighting(MeshBuilder& b) {
    // per-light occluder subsets keep the bake fast enough to run at load time on the headset
    std::vector<std::vector<const Occluder*>> sub(staticLights.size());
    for (size_t li = 0; li < staticLights.size(); li++) {
        auto& L = staticLights[li];
        for (auto& o : occluders) {
            Vec3 c{Clamp(L.pos.x, o.mn.x, o.mx.x), Clamp(L.pos.y, o.mn.y, o.mx.y), Clamp(L.pos.z, o.mn.z, o.mx.z)};
            if (Length(c - L.pos) < L.range) sub[li].push_back(&o);
        }
    }
    for (auto& v : b.v) {
        Vec3 p{v.px, v.py, v.pz}, n{v.nx / 127.f, v.ny / 127.f, v.nz / 127.f};
        Vec3 o = p + n * 0.03f, irr{0, 0, 0};
        for (size_t li = 0; li < staticLights.size(); li++) {
            auto& L = staticLights[li]; Vec3 d = L.pos - p; float dist = Length(d); if (dist > L.range || dist < 1e-3f) continue;
            Vec3 l = d / dist; float ndl = Dot(n, l); if (ndl <= 0) continue;
            float att = 1 - dist / L.range; att *= att;
            if (L.cosOuter > -1.5f) { float c = Dot(-l, L.dir); att *= Smooth((c - L.cosOuter) / 0.15f); if (att <= 0) continue; }
            bool blocked = false; Vec3 dir = Normalize(L.pos - o); float len = Length(L.pos - o);
            for (auto* oc : sub[li]) if (SegBox(o, dir, len - 0.05f, oc->mn, oc->mx)) { blocked = true; break; }
            if (blocked) continue;
            irr += Vec3(L.col.r, L.col.g, L.col.b) * (ndl * att);
        }
        // sky visibility for outdoor ambience (rainy night sky + city glow)
        if (n.y > -0.5f) {
            bool sky = !Occluded(o, o + Normalize(Vec3(n.x * .5f, 1, n.z * .5f)) * 12.f);
            if (sky) irr += Vec3(0.035f, 0.04f, 0.06f) * (0.6f + 0.4f * n.y);
        }
        v.br = (uint8_t)Clamp(irr.x / 4.f * 255, 0, 255); v.bg = (uint8_t)Clamp(irr.y / 4.f * 255, 0, 255); v.bb = (uint8_t)Clamp(irr.z / 4.f * 255, 0, 255);
    }
}

Vec3 Game::SampleLight(const Vec3& p) const {
    Vec3 irr{0, 0, 0};
    for (auto& L : staticLights) {
        Vec3 d = L.pos - p; float dist = Length(d); if (dist > L.range) continue;
        float att = 1 - dist / L.range; att *= att;
        if (L.cosOuter > -1.5f) { float c = Dot(-(d / dist), L.dir); att *= Smooth((c - L.cosOuter) / 0.15f); }
        if (att < 0.01f || Occluded(p, L.pos)) continue;
        irr += Vec3(L.col.r, L.col.g, L.col.b) * (att * 0.55f);
    }
    return irr;
}

int Game::ZoneAt(const Vec3& p) const {
    for (auto& z : zones) if (p.x > z.mn.x && p.x < z.mx.x && p.z > z.mn.z && p.z < z.mx.z && p.y < z.mx.y) return z.id;
    return 1;
}

void Game::BuildWorld() {
    // ---------------- lights (static, baked) ----------------
    LevelBuilder L(*this);
    L.Light({-3.45f, 1.55f, 1.6f}, Hex(0xffb062), 3.2f, Normalize(Vec3(.3f, -1, 0)), 0.35f);   // workbench lamp
    L.Light({-3.45f, 1.7f, 1.6f}, Scale(Hex(0xffa050), .25f), 4.5f);                          // lamp spill
    L.Light({0.95f, 1.45f, 3.05f}, Scale(Hex(0xffb870), 1.1f), 3.0f);                          // counter battery lamp
    L.Light({-1.6f, 2.75f, -0.5f}, Scale(Hex(0xff3a6a), 1.2f), 7.f);                           // neon spill (lit half)
    L.Light({3.6f, 2.6f, 4.8f}, Scale(Hex(0x3aff7a), .25f), 2.5f);                             // exit sign
    L.Light({-5.6f, 1.3f, -1.1f}, Scale(Hex(0x9fd4ff), .9f), 4.f);                             // vending machine glow
    L.Light({8.f, 2.45f, -7.5f}, Scale(Hex(0xbfdcff), 1.4f), 5.5f);                            // booth fluorescent
    L.Light({8.f, 2.6f, -9.4f}, Scale(Hex(0xbfdcff), .5f), 6.f);                               // booth light spill through glass
    L.Light({-1.f, 3.2f, -20.5f}, Scale(Hex(0xff7a30), .9f), 7.5f);                            // bay test-rig work light
    L.Light({-1.f, 1.0f, -17.2f}, Scale(Hex(0xff9040), .5f), 4.5f);                            // light leaking under shutter
    L.Light({3.f, 4.2f, -23.f}, Scale(Hex(0x9fb0c0), .6f), 8.f);                               // bay range light
    L.Light({-8.f, 2.4f, -8.f}, Scale(Hex(0xffc070), .45f), 5.f);                              // walkway bulb
    L.Light({0.f, 6.f, -8.f}, Scale(Hex(0x40506a), .35f), 18.f);                               // city sky glow

    // ================= SHOP (x -4..4, z 0..5, y 0..3) =================
    L.Solid({-4.2f, -0.2f, -0.1f}, {4.2f, 0.f, 5.2f}, kTile, PMat::Tile, false);                // floor
    L.Solid({-4.2f, 3.f, -0.15f}, {4.2f, 3.2f, 5.2f}, kPlasterDark, PMat::Concrete);            // ceiling
    L.WallX(0.f, -4.2f, 4.2f, 0.f, 3.f, 0.1f, kPlaster, {{-3.6f, -0.3f, 0.9f, 2.4f}, {0.35f, 1.55f, 0.02f, 2.25f}, {1.95f, 3.6f, 0.9f, 2.4f}});
    L.WallX(5.f, -4.2f, 4.2f, 0.f, 3.f, 0.1f, kPlaster);
    L.WallZ(-4.1f, 0.f, 5.f, 0.f, 3.f, 0.1f, kPlaster);
    L.WallZ(4.1f, 0.f, 5.f, 0.f, 3.f, 0.1f, kPlaster);
    L.Solid({0.33f, 0.f, -0.15f}, {1.57f, 0.022f, 0.15f}, S(0x5a5045, M_METAL, .5f, .6f), PMat::Metal, false); // door threshold (2 cm)
    L.Deco({-1.95f, 0.88f, -0.02f}, {1.7f, 0.04f, 0.14f}, kWoodDark); L.Deco({2.78f, 0.88f, -0.02f}, {0.87f, 0.04f, 0.14f}, kWoodDark); // sills
    // counter (player side z<2.7, mechanic side z>3.3)
    L.Solid({-2.4f, 0.f, 2.72f}, {1.1f, 0.96f, 3.28f}, kWood, PMat::Wood);
    L.Solid({-2.45f, 0.96f, 2.68f}, {1.15f, 1.0f, 3.32f}, S(0x2e2a26, M_WOOD, .35f), PMat::Wood);  // counter top
    L.Deco({-2.4f + 1.75f, 0.5f, 2.70f}, {1.7f, 0.42f, 0.005f}, S(0x5a3e26, M_WOOD, .7f));         // front panel inset
    // workbench along left wall (fine detail lives here)
    L.Solid({-4.0f, 0.86f, 0.7f}, {-3.2f, 0.92f, 2.7f}, S(0x5b5045, M_WOOD, .55f), PMat::Wood);   // bench top
    for (float z : {0.75f, 2.65f}) L.Solid({-3.95f, 0.f, z - .04f}, {-3.88f, 0.86f, z + .04f}, kSteelDark, PMat::Metal), L.Solid({-3.3f, 0.f, z - .04f}, {-3.23f, 0.86f, z + .04f}, kSteelDark, PMat::Metal);
    L.Solid({-4.0f, 0.86f, 0.7f}, {-3.95f, 1.6f, 2.7f}, S(0x6b5a40, M_WOOD, .8f), PMat::Wood);     // pegboard
    for (int i = 0; i < 14; i++) for (int j = 0; j < 4; j++) L.Deco({-3.945f, 1.0f + j * .17f, 0.85f + i * .135f}, {.004f, .006f, .006f}, S(0x222222));
    // pinned faded sample photos above the counter (back wall) and above the bench
    for (int i = 0; i < 9; i++) {
        float x = -2.3f + i * 0.48f + Hash1(i * 3.f) * .1f, y = 1.75f + Hash1(i * 7.f) * .35f; float w = .1f + Hash1(i) * .05f;
        MeshBuilder pb; pb.Box({0, 0, 0}, {w, w * .72f, .002f}, kPhoto); pb.xf = {};
        Quat q = Quat::AxisAngle({0, 0, 1}, (Hash1(i * 11.f) - .5f) * .2f);
        for (auto& vv : pb.v) { Vec3 p = q * Vec3(vv.px, vv.py, vv.pz); vv.px = x + p.x; vv.py = y + p.y; vv.pz = 4.89f + p.z; }
        uint32_t base = (uint32_t)L.b.v.size(); L.b.v.insert(L.b.v.end(), pb.v.begin(), pb.v.end()); for (auto ix : pb.idx) L.b.idx.push_back(base + ix);
        L.Deco({x, y + w * .6f, 4.886f}, {.006f, .006f, .004f}, S(0xb02020, M_PLAIN, .3f));       // pin
    }
    for (int i = 0; i < 5; i++) L.Deco({-3.94f, 1.95f + Hash1(i * 5.f) * .3f, 0.95f + i * .38f}, {.002f, .07f, .1f}, kPhoto);
    // the dark rectangle where an old sign used to hang (cleaner, darker plaster + screw holes)
    L.Deco({1.9f, 2.35f, 4.895f}, {1.0f, 0.28f, .002f}, S(0x8a8476, M_CONCRETE, .9f));
    L.Deco({1.9f, 2.35f, 4.893f}, {0.97f, 0.25f, .002f}, S(0x3a3630, M_CONCRETE, .95f));
    for (float x : {1.0f, 2.8f}) L.Deco({x, 2.55f, 4.89f}, {.008f, .008f, .004f}, S(0x111111));
    // shelving behind mechanic with boxed cameras
    L.Solid({-1.8f, 0.f, 4.55f}, {1.6f, 1.25f, 4.95f}, kSteelDark, PMat::Metal);
    for (int i = 0; i < 7; i++) L.Deco({-1.6f + i * .48f, 1.36f, 4.75f}, {.18f, .11f + Hash1(i) * .05f, .15f}, S(i % 2 ? 0x8a7a5a : 0x6a6050, M_PAPER, .9f));
    // cable coils & parts on the bench
    for (int i = 0; i < 3; i++) L.b.Torus({-3.55f + i * .02f, 0.93f + i * .012f, 2.35f}, {0, 1, 0}, .09f - i * .01f, .007f, i == 1 ? kCableRed : kCable, 18, 5);
    L.b.Torus({-3.4f, 1.15f, 2.55f}, {1, 0, 0}, .12f, .008f, kCable, 18, 5);
    for (int i = 0; i < 8; i++) L.Deco({-3.75f + Hash1(i * 2.f) * .4f, 0.925f, 1.1f + Hash1(i * 9.f) * .7f}, {.012f, .006f, .02f}, S(0x777777, M_METAL, .4f, .8f), Quat::AxisAngle({0, 1, 0}, Hash1(i) * 3));
    // desk lamp on bench (articulated arm + shade)
    L.Deco({-3.75f, 0.935f, 1.6f}, {.07f, .015f, .07f}, kSteelDark);
    L.b.Cylinder({-3.75f, .95f, 1.6f}, {-3.7f, 1.45f, 1.6f}, .008f, .008f, kSteelDark, 6);
    L.b.Cylinder({-3.7f, 1.45f, 1.6f}, {-3.45f, 1.6f, 1.6f}, .008f, .008f, kSteelDark, 6);
    L.b.Cylinder({-3.45f, 1.62f, 1.6f}, {-3.38f, 1.5f, 1.6f}, .03f, .08f, S(0x2c4a3a, M_PAINTED, .4f, .3f), 12);
    L.b.Sphere({-3.41f, 1.53f, 1.6f}, .025f, S(0xfff0c0, M_GLOW, .2f, 0, 1.f), 6);
    // counter battery lamp
    L.b.Cylinder({0.95f, 1.0f, 3.05f}, {0.95f, 1.35f, 3.05f}, .05f, .035f, S(0x3a3a3a, M_PLAIN, .6f), 10);
    L.b.Cylinder({0.95f, 1.35f, 3.05f}, {0.95f, 1.48f, 3.05f}, .09f, .05f, S(0xe8d8b0, M_GLOW, .5f, 0, .8f), 12);
    // rubber mat + camera charging dock on the counter
    L.Deco({-0.78f, 1.004f, 2.9f}, {.17f, .004f, .13f}, kRubber);
    for (int i = -4; i <= 4; i++) L.Deco({-0.78f + i * .035f, 1.009f, 2.9f}, {.006f, .001f, .12f}, S(0x2a2c2b, M_RUBBER, .9f));
    L.DecoCol({-0.78f, 1.02f, 2.98f}, {.07f, .012f, .035f}, S(0x2b2b2b, M_PLAIN, .5f), PMat::Plastic);
    // exit sign + emergency light
    L.Deco({3.6f, 2.6f, 4.88f}, {.2f, .08f, .02f}, S(0x20ff60, M_GLOW, .3f, 0, .7f));
    // parts drawer cabinet under bench (drawer itself is an interactable)
    L.Solid({-3.95f, 0.f, 1.25f}, {-3.4f, 0.62f, 1.95f}, kPaintGreen, PMat::Metal);
    // ceiling fixtures (dead) and conduit
    for (float x : {-2.f, 2.f}) { L.Deco({x, 2.95f, 2.5f}, {.6f, .04f, .1f}, S(0xcfcfcf, M_PLAIN, .4f)); }
    L.b.Cylinder({-4.f, 2.85f, 4.8f}, {4.f, 2.85f, 4.8f}, .02f, .02f, kSteel, 6, false);
    // stool on player side
    L.b.Cylinder({1.6f, 0.f, 2.2f}, {1.6f, .7f, 2.2f}, .02f, .02f, kSteel, 6); L.DecoCol({1.6f, .72f, 2.2f}, {.17f, .025f, .17f}, S(0x6a2a24, M_FABRIC, .9f), PMat::Fabric);

    // ================= COURTYARD (x -12..12, z -16..0) =================
    L.Solid({-12.5f, -0.2f, -16.f}, {12.5f, 0.f, -0.1f}, kPave, PMat::Concrete, false);
    // other buildings framing the courtyard (north face, with shop facade in the middle)
    L.Solid({-12.5f, 0.f, -0.2f}, {-4.2f, 5.f, 0.4f}, kBrick); L.Solid({4.2f, 0.f, -0.2f}, {12.5f, 4.4f, 0.4f}, kBrick);
    L.Solid({-4.2f, 3.0f, -0.25f}, {4.2f, 3.6f, 0.1f}, S(0x3b3a38, M_CONCRETE, .8f));           // shop parapet
    L.Solid({-12.6f, 0.f, -16.f}, {-12.2f, 4.5f, 0.f}, kBrick); L.Solid({12.2f, 0.f, -16.f}, {12.6f, 3.f, 0.f}, S(0x4a4a48, M_CONCRETE, .8f));
    // painted parking lines (east side) and a lane edge line
    for (int i = 0; i < 5; i++) L.Deco({3.f + i * 1.8f, 0.004f, -2.2f}, {.05f, .002f, 1.4f}, kLine);
    L.Deco({7.2f, 0.004f, -3.6f}, {3.75f, .002f, .05f}, kLine);
    L.Deco({-1.f, 0.004f, -14.6f}, {2.6f, .002f, .08f}, kLineYellow);   // keep-clear line in front of shutter
    for (int i = 0; i < 6; i++) L.Deco({-3.2f + i * 0.9f + .35f, 0.004f, -15.f}, {.08f, .002f, .3f}, kLineYellow, Quat::AxisAngle({0, 1, 0}, .6f));
    // puddle reflecting the neon sign (mesh written to the glass/transparent list with M_PUDDLE)
    {
        MeshBuilder pb; Surf pud = S(0x101418, M_PUDDLE, .05f);
        int N = 28; uint32_t c = pb.Add({-1.3f, 0.006f, -3.4f}, {0, 1, 0}, pud);
        for (int i = 0; i <= N; i++) { float a = 2 * PI * i / N; float r = 1.f + .25f * std::sin(a * 3) + .15f * std::cos(a * 5); pb.Add({-1.3f + std::cos(a) * r * 1.3f, 0.006f, -3.4f + std::sin(a) * r * .8f}, {0, 1, 0}, pud); }
        for (int i = 0; i < N; i++) pb.Tri(c, c + 2 + i, c + 1 + i);
        BakeLighting(pb); auto m = std::make_shared<Mesh>(); m->Upload(pb); staticMeshes.push_back(m);
    }
    // vending machine (humming, glowing)
    L.Solid({-6.2f, 0.f, -1.3f}, {-5.f, 1.95f, -0.45f}, S(0x7a1e1e, M_PAINTED, .4f, .3f, 0, .5f), PMat::Metal);
    L.Deco({-5.6f, 1.25f, -1.31f}, {.45f, .55f, .01f}, S(0xbfe6ff, M_GLOW, .2f, 0, .9f));
    for (int r = 0; r < 4; r++) for (int c = 0; c < 5; c++) L.Deco({-5.95f + c * .17f, .85f + r * .24f, -1.33f}, {.05f, .07f, .02f}, S(c % 2 ? 0xd04030 : 0x3080c0, M_PLAIN, .4f, 0, .25f));
    L.Deco({-5.6f, 0.32f, -1.33f}, {.4f, .1f, .02f}, S(0x111111, M_PLAIN, .3f));
    // covered walkway along the west side (landmark: roof + posts + warm bulb)
    L.Solid({-9.6f, 2.6f, -15.f}, {-6.4f, 2.72f, -0.5f}, S(0x50555a, M_METAL, .45f, .6f), PMat::Metal);
    for (float z = -14.5f; z <= -1.f; z += 3.f) { L.Solid({-6.6f, 0.f, z - .06f}, {-6.48f, 2.6f, z + .06f}, kPaintGreen, PMat::Metal); }
    L.b.Sphere({-8.f, 2.5f, -8.f}, .06f, S(0xfff0c0, M_GLOW, .2f, 0, 1.f), 6);
    L.Solid({-12.2f, 0.f, -15.f}, {-9.6f, 0.15f, -0.5f}, kConcrete);  // raised walkway slab (15 cm step, auto step-up)
    // overhead wires on poles (sagging catenaries)
    for (auto px : {-10.5f, 10.5f}) for (auto pz : {-2.5f, -13.5f}) { L.b.Cylinder({px, 0, pz}, {px, 6.f, pz}, .09f, .07f, S(0x4a3c2c, M_WOOD, .8f), 8); phys.AddStaticBox({px, 3.f, pz}, {.09f, 3.f, .09f}, PMat::Wood); L.Deco({px, 5.7f, pz}, {.5f, .04f, .04f}, kWoodDark); }
    auto wire = [&](Vec3 a, Vec3 c, float sag) { std::vector<Vec3> pts; for (int i = 0; i <= 16; i++) { float t = i / 16.f; Vec3 p = Lerp(a, c, t); p.y -= sag * 4 * t * (1 - t); pts.push_back(p); } L.b.Tube(pts, .007f, kCable, 4); };
    for (float dx : {-.4f, 0.f, .4f}) { wire({-10.5f + dx, 5.7f, -2.5f}, {10.5f + dx, 5.7f, -2.5f}, .7f); wire({-10.5f + dx, 5.7f, -13.5f}, {10.5f + dx, 5.7f, -13.5f}, .8f); }
    wire({-10.5f, 5.7f, -2.5f}, {-10.5f, 5.7f, -13.5f}, .5f); wire({10.5f, 5.7f, -13.5f}, {3.f, 4.8f, -16.f}, .4f);
    wire({10.1f, 5.7f, -2.5f}, {8.f, 2.9f, -6.f}, .3f);   // drop to the booth
    // drain, bins, pallets: a few distinctive props
    L.Deco({0.5f, 0.003f, -8.f}, {.3f, .002f, .3f}, kGrate);
    L.DecoCol({10.6f, .55f, -12.f}, {.45f, .55f, .6f}, S(0x2e4a2e, M_PAINTED, .5f, .3f, 0, .6f), PMat::Metal);
    L.DecoCol({-11.4f, .08f, -12.6f}, {.6f, .08f, .5f}, S(0x6a5236, M_WOOD, .8f), PMat::Wood);
    L.DecoCol({-11.4f, .24f, -12.6f}, {.6f, .08f, .5f}, S(0x5e4a30, M_WOOD, .8f), PMat::Wood, Quat::AxisAngle({0, 1, 0}, .1f));
    L.DecoCol({4.5f, .25f, -11.f}, {.3f, .25f, .3f}, S(0x8a8a80, M_CONCRETE, .9f), PMat::Concrete);   // bollard block
    // ================= BAY THREE (x -7..5, z -26..-16, y 0..5) =================
    L.Solid({-7.2f, -0.2f, -26.2f}, {5.2f, 0.f, -16.f}, S(0x4a4844, M_CONCRETE, .7f), PMat::Concrete, false);
    L.Solid({-7.2f, 5.f, -26.2f}, {5.2f, 5.3f, -15.8f}, kSteelDark, PMat::Metal);
    L.WallX(-16.f, -7.2f, 5.2f, 0.f, 5.f, 0.15f, S(0x5c5a55, M_CONCRETE, .85f), {{-3.f, 1.f, 0.f, 3.6f}});
    L.WallX(-26.f, -7.2f, 5.2f, 0.f, 5.f, 0.15f, S(0x55534e, M_CONCRETE, .85f));
    L.WallZ(-7.1f, -26.f, -16.f, 0.f, 5.f, 0.15f, S(0x55534e, M_CONCRETE, .85f));
    L.WallZ(5.1f, -26.f, -16.f, 0.f, 5.f, 0.15f, S(0x55534e, M_CONCRETE, .85f));
    L.Deco({-1.f, 4.1f, -15.82f}, {.7f, .25f, .02f}, S(0xc9a032, M_PAINTED, .5f, .1f, 0, .7f));  // "BAY 3" plate (text drawn on top)
    L.Deco({-1.f, 3.75f, -15.9f}, {2.15f, .15f, .12f}, kSteelDark);                               // shutter housing
    for (float x : {-3.05f, 1.05f}) L.Deco({x, 1.8f, -15.95f}, {.06f, 1.8f, .08f}, kSteel);      // shutter guides
    // maintenance pit (dark void below a walkable grate)
    L.Deco({-4.f, -0.6f, -21.f}, {1.f, .6f, .5f}, S(0x0a0a0a, M_PLAIN, 1.f), {});
    L.Deco({-4.f, 0.01f, -21.f}, {1.05f, .01f, .55f}, kGrate);
    for (int i = 0; i < 4; i++) L.Deco({-4.9f + i * .6f, -.05f, -21.f}, {.02f, .05f, .5f}, kSteelDark);
    // industrial test rig frame (robot mounts here)
    for (float x : {-2.4f, .4f}) for (float z : {-22.6f, -20.4f}) L.Solid({x - .06f, 0.f, z - .06f}, {x + .06f, 3.f, z + .06f}, kPaintYellow, PMat::Metal);
    L.Solid({-2.46f, 2.94f, -22.66f}, {.46f, 3.06f, -20.34f}, kPaintYellow, PMat::Metal, true, false);
    L.Solid({-2.5f, 0.f, -22.7f}, {.5f, .12f, -20.3f}, S(0x3a3c3e, M_METAL, .5f, .7f), PMat::Metal);
    L.b.Tube({{-2.4f, 2.9f, -22.5f}, {-1.6f, 2.6f, -22.f}, {-1.2f, 2.0f, -21.6f}}, .02f, kCable, 6);
    L.b.Tube({{.4f, 2.9f, -22.5f}, {-.4f, 2.5f, -21.9f}, {-.7f, 1.9f, -21.6f}}, .025f, kCableRed, 6);
    L.Deco({.62f, 1.3f, -21.5f}, {.12f, .35f, .25f}, S(0x404448, M_PAINTED, .5f, .4f, 0, .4f));        // control box
    for (int i = 0; i < 3; i++) L.Deco({.75f, 1.45f - i * .1f, -21.5f + .08f * (i - 1)}, {.01f, .02f, .02f}, S(i == 0 ? 0xff3020 : 0x30ff60, M_GLOW, .3f, 0, .6f));
    // weapon rack + range firing line
    L.Solid({4.8f, 0.9f, -21.5f}, {5.f, 1.7f, -18.5f}, kWoodDark, PMat::Wood);
    L.Deco({-1.f, 0.004f, -19.6f}, {5.5f, .002f, .06f}, kLineYellow);
    L.Solid({-6.f, 0.f, -25.9f}, {4.f, 2.6f, -25.6f}, S(0x3a2e22, M_WOOD, .9f), PMat::Wood);           // backstop
    // ================= SECURITY BOOTH (x 6.5..9.5, z -9..-6) =================
    L.Solid({6.4f, 0.f, -9.1f}, {9.6f, .12f, -5.9f}, kConcrete);
    L.Solid({6.3f, 2.6f, -9.2f}, {9.7f, 2.72f, -5.8f}, S(0x6a6e70, M_METAL, .4f, .7f), PMat::Metal);    // metal roof
    // walls: low parapet + glass above on west and south (glass is a separate transparent mesh)
    L.Solid({6.45f, .12f, -9.05f}, {6.55f, 1.f, -5.95f}, S(0x8a8e88, M_PAINTED, .5f, .3f, 0, .5f), PMat::Metal);
    L.Solid({6.45f, .12f, -9.05f}, {9.55f, 1.f, -8.95f}, S(0x8a8e88, M_PAINTED, .5f, .3f, 0, .5f), PMat::Metal);
    L.Solid({9.45f, .12f, -9.05f}, {9.55f, 2.6f, -5.95f}, S(0x8a8e88, M_PAINTED, .5f, .3f, 0, .5f), PMat::Metal);
    L.Solid({7.5f, .12f, -6.05f}, {9.55f, 2.6f, -5.95f}, S(0x8a8e88, M_PAINTED, .5f, .3f, 0, .5f), PMat::Metal);   // north wall (door gap x 6.5..7.5)
    for (auto p : {Vec3(6.5f, 0, -9.f), Vec3(9.5f, 0, -9.f), Vec3(6.5f, 0, -6.f)}) L.Solid({p.x - .05f, .12f, p.z - .05f}, {p.x + .05f, 2.6f, p.z + .05f}, kSteelDark, PMat::Metal);
    phys.AddStaticBox({6.5f, 1.8f, -7.5f}, {.02f, .8f, 1.5f}, PMat::Glass); phys.AddStaticBox({8.f, 1.8f, -9.f}, {1.5f, .8f, .02f}, PMat::Glass);
    L.Solid({7.f, .12f, -8.9f}, {9.3f, .85f, -8.3f}, S(0x6a6050, M_WOOD, .6f), PMat::Wood);              // desk under window facing Bay Three
    L.Deco({8.6f, 1.02f, -8.65f}, {.25f, .17f, .02f}, S(0x101010, M_SCREEN, .2f), Quat::AxisAngle({1, 0, 0}, -.2f));  // dead CCTV monitor
    L.Deco({7.4f, 0.87f, -8.55f}, {.15f, .01f, .2f}, kPaper, Quat::AxisAngle({0, 1, 0}, .2f));         // incident log (text drawn on it)
    L.b.Cylinder({8.1f, .85f, -8.55f}, {8.1f, 1.08f, -8.55f}, .04f, .04f, S(0x6a7a8a, M_METAL, .4f, .6f), 10); // thermos
    L.b.Cylinder({7.4f, 2.55f, -7.5f}, {8.6f, 2.55f, -7.5f}, .03f, .03f, S(0xe0f0ff, M_GLOW, .2f, 0, 1.f), 8); // fluorescent tube
    L.DecoCol({8.0f, .5f, -7.6f}, {.22f, .04f, .22f}, S(0x222222, M_FABRIC, .9f), PMat::Fabric);       // chair seat
    AddStatic(L.b);

    // glass (transparent, rendered after opaque)
    MeshBuilder gb; gb.maxCell = 0;
    gb.Box({-1.95f, 1.65f, 0.f}, {1.65f, .75f, .01f}, kGlass); gb.Box({2.78f, 1.65f, 0.f}, {.83f, .75f, .01f}, kGlass);
    gb.Box({6.5f, 1.8f, -7.5f}, {.01f, .8f, 1.45f}, kGlass); gb.Box({8.f, 1.8f, -9.f}, {1.45f, .8f, .01f}, kGlass);
    phys.AddStaticBox({-1.95f, 1.65f, 0.f}, {1.65f, .75f, .02f}, PMat::Glass); phys.AddStaticBox({2.78f, 1.65f, 0.f}, {.83f, .75f, .02f}, PMat::Glass);
    AddStatic(gb, true);

    // zones (for ambience, rain culling, footsteps)
    zones = {{{-4.1f, -1, 0.f}, {4.1f, 3.f, 5.f}, 0}, {{-7.1f, -1, -26.f}, {5.1f, 5.f, -16.f}, 2}, {{6.5f, -1, -9.f}, {9.5f, 2.6f, -6.f}, 3}, {{-9.6f, -1, -15.f}, {-6.4f, 2.6f, -0.5f}, 4}};
    Vec4 ib[8] = {{-4.2f, -1, -0.05f, 0}, {4.2f, 3.2f, 5.2f, 0}, {-7.2f, -1, -26.2f, 0}, {5.2f, 5.3f, -16.f, 0}, {6.3f, -1, -9.2f, 0}, {9.7f, 2.72f, -5.8f, 0}, {-9.6f, -1, -15.f, 0}, {-6.4f, 2.72f, -0.5f, 0}};
    memcpy(indoorBoxes, ib, sizeof(ib)); SetIndoorBoxes(indoorBoxes);
    SetSignRect({-1.f, 2.75f, -0.13f, 0});
}

void Game::UpdateAmbience() {
    auto& m = *mix;
    if (!rainOut) {
        PlayParams p; p.loop = true; p.bus = B_AMBIENCE; p.spatial = false; p.gain = .5f; rainOut = m.Play("sfx/rain_outdoor", p);
        p.spatial = true; p.pos = {-1.f, 1.6f, 0.05f}; p.gain = .9f; p.minDist = 1.5f; rainGlass = m.Play("sfx/rain_glass", p);
        p.pos = {8.f, 2.6f, -7.5f}; p.gain = 1.f; p.minDist = 1.2f; p.maxDist = 18; rainMetal = m.Play("sfx/rain_metal", p);
        p.pos = {-5.6f, 1.f, -1.f}; p.gain = .45f; p.minDist = .8f; p.maxDist = 10; p.bus = B_SFX; hum = m.Play("sfx/vending_hum", p);
        p.pos = {-1.6f, 2.75f, -0.2f}; p.gain = .35f; p.maxDist = 12; neon = m.Play("sfx/neon_buzz", p);
        p.pos = {0.25f, 1.1f, 3.1f}; p.gain = .25f; p.maxDist = 6; radioV = m.Play("sfx/radio_static", p);
    }
    Vec3 h = headWorld.p; int z = ZoneAt(h);
    float outdoor = (z == 1) ? 1.f : (z == 4 ? .8f : .35f);
    m.SetGain(rainOut, .55f * outdoor);
    // walls muffle the outside sounds from inside the shop / bay; booth roof is loud inside the booth
    m.SetOcclusion(rainGlass, z == 0 ? 0.f : .3f); m.SetGain(rainGlass, z == 0 ? 1.0f : .25f);
    m.SetGain(rainMetal, z == 3 ? 1.6f : .35f); m.SetOcclusion(rainMetal, z == 3 ? 0.f : .4f);
    m.SetOcclusion(hum, z == 0 ? .7f : 0.f); m.SetOcclusion(neon, z == 0 ? .5f : 0.f);
    m.SetOcclusion(radioV, z == 0 ? 0.f : .8f);
    m.busGain[B_AMBIENCE] = set.volRain;
}
