// The handheld camera: model, controls, viewfinder, capture, recording and clip analysis.
#include "gameclass.h"

const float kFovPresets[3] = {45.f, 70.f, 95.f};   // horizontal field of view (HFOV), degrees
static const Vec3 kLensLocal{0, 0.006f, -0.136f};
static const float kCapAspect = 16.f / 9.f;

// timestamped, readable and unique within the session (two clips in the same second get _2, _3 ...)
static std::string UniqueClipName(const std::vector<ClipRecord>& clips, const std::string& base) {
    std::string n = base; int k = 2;
    auto taken = [&](const std::string& s) { for (auto& c : clips) if (c.name == s) return true; return false; };
    while (taken(n)) n = base + "_" + std::to_string(k++);
    return n;
}

void Game::BuildCamera() {
    // faded cherry-red casing with worn edges, rubber grips, ambidextrous controls
    Surf red = S(0xa8262e, M_PAINTED, .45f, .1f, 0, .2f), black = S(0x1e1f20, M_RUBBER, .9f), dark = S(0x2a2c2e, M_METAL, .45f, .5f);
    Surf chrome = S(0xb8bcc0, M_METAL, .25f, .9f), glass = S(0x0a1418, M_PLAIN, .05f, .2f);
    MeshBuilder b;
    b.RoundBox({0, 0, 0}, {.035f, .0425f, .085f}, .009f, red);
    b.RoundBox({0, -.03f, .01f}, {.0365f, .014f, .07f}, .006f, black);                 // rubber belly grip
    b.RoundBox({0, .0435f, -.02f}, {.02f, .004f, .04f}, .003f, dark);                  // top plate
    b.Box({0, .015f, .0855f}, {.031f, .023f, .0015f}, S(0x101214, M_PLAIN, .3f));    // screen bezel (screen drawn as a live panel)
    for (int s = -1; s <= 1; s += 2) {
        b.Box({s * .0355f, 0, -.05f}, {.0012f, .03f, .012f}, S(0xc8c0b0, M_PAINTED, .6f, .1f, 0, .2f)); // label plates
        b.Cylinder({s * .036f, .02f, .06f}, {s * .041f, .02f, .06f}, .006f, .006f, dark, 8); // strap lug
    }
    b.Cylinder({0, .006f, -.085f}, {0, .006f, -.092f}, .031f, .031f, dark, 20);       // lens mount
    camBody = std::make_shared<Mesh>(); camBody->Upload(b);
    MeshBuilder l; l.Cylinder({0, 0, 0}, {0, 0, -.04f}, .026f, .028f, dark, 20); // zoom ring (rotates with FOV)
    for (int i = 0; i < 24; i++) { float a = 2 * PI * i / 24; l.Box({std::cos(a) * .0285f, std::sin(a) * .0285f, -.018f}, {.0018f, .0018f, .012f}, black, Quat::AxisAngle({0, 0, 1}, a)); }
    l.Torus({0, 0, -.041f}, {0, 0, 1}, .026f, .0025f, chrome, 20, 6);
    l.Cylinder({0, 0, -.039f}, {0, 0, -.042f}, .024f, .024f, glass, 20);
    l.Sphere({.008f, .008f, -.043f}, .004f, S(0x8090ff, M_GLOW, .1f, 0, .15f), 4);
    camLens = std::make_shared<Mesh>(); camLens->Upload(l);
    MeshBuilder bt; bt.Cylinder({0, 0, 0}, {0, .004f, 0}, .006f, .006f, S(0x8a1a16, M_RUBBER, .5f), 12); camButton = std::make_shared<Mesh>(); camButton->Upload(bt);
    MeshBuilder ld; ld.Sphere({0, 0, 0}, .0035f, S(0xff2a20, M_GLOW, .2f, 0, 1.f), 6); camLed = std::make_shared<Mesh>(); camLed->Upload(ld);
    // stitched fabric wrist straps on both sides (left- and right-handed use)
    MeshBuilder st; Surf web = S(0x2b2f36, M_FABRIC, .95f);
    for (int s = -1; s <= 1; s += 2) {
        std::vector<Vec3> pts; for (int i = 0; i <= 10; i++) { float t = i / 10.f; pts.push_back({s * (.041f + .012f * std::sin(t * PI)), .02f + .012f * std::sin(t * PI) - .045f * t, .06f - .14f * t}); }
        for (auto& p : pts) st.Box(p, {.0018f, .0025f, .009f}, web);
    }
    camStrap = std::make_shared<Mesh>(); camStrap->Upload(st);

    Item it; it.name = "Camera"; it.kind = ItemKind::Camera; it.mat = PMat::Plastic; it.mass = .9f; it.essential = true; it.mesh = camBody;
    ShapeDesc s; s.half = {.036f, .043f, .086f}; ShapeDesc ls; ls.kind = ShapeDesc::Cylinder; ls.half = {.03f, .025f, 0}; ls.local = {{0, .006f, -.11f}, Quat::AxisAngle({1, 0, 0}, PI * .5f)};
    it.shapes = {s, ls};
    // main grip: palm against the side through the strap, index on the top shutter, thumb by the rear controls
    GrabPoint g; g.pose = GP_CAMERA; g.radius = .085f; g.label = "body";
    { Pose ig; ig.q = LookRotation({0, -std::sin(Rad(55)), -std::cos(Rad(55))}, {0, std::cos(Rad(55)), -std::sin(Rad(55))});
      ig.p = Vec3(-.0225f, 0, 0) + (ig.q * Vec3(0, -.012f, .01f)); g.local = ig.Inverse(); }
    // support: free hand cradles the camera from underneath
    GrabPoint sp; sp.pose = GP_SUPPORT; sp.radius = .08f; sp.secondary = true; sp.label = "under";
    { Pose gl; gl.q = LookRotation({0, 0, -1}, {1, 0, 0}); gl.p = {0, -.072f, .015f}; sp.local = gl; }
    it.grabs = {g, sp};
    Pose dock{{-0.78f, 1.08f, 2.9f}, Quat::AxisAngle({0, 1, 0}, .15f)};
    cam.item = AddItem(it, dock);
    items[cam.item].docked = true; phys.SetMotionDynamic(items[cam.item].body, false);
    cam.preview.Create(480, 270); cam.capture.Create(1280, 720); cam.photoRT.Create(1920, 1080);
    cam.fovNow = kFovPresets[set.fovPreset];
}

void Game::CameraControls(int hi, Item& it) {
    Hand& h = hands[hi];
    if (h.trig.Down()) {   // trigger: record start/stop or take a photo
        if (set.cameraMode == 1) { if (cam.recording) StopRecording(); else StartRecording(); }
        else TakePhoto();
        Haptic(hi, .45f, .04f);
    }
    if (h.prim.Down()) {   // A / X: cycle lens preset (allowed while filming)
        set.fovPreset = (set.fovPreset + 1) % 3; cam.fovFlash = 1.2f;
        Sfx("fov_click", phys.GetPose(it.body).p, .7f); Haptic(hi, .25f, .02f); set.Save();
    }
    if (h.sec.Down()) {    // B / Y: photo / video (not while recording)
        if (cam.recording) { cam.status = "Stop recording to switch mode"; cam.statusTime = 2; cam.statusColor = Hex(0xffd080); }
        else { set.cameraMode = 1 - set.cameraMode; Sfx("ui_click", phys.GetPose(it.body).p, .6f); set.Save(); }
    }
}

void Game::StartRecording() {
    if (!svc.recorders) { cam.status = "Recording is not available on this device"; cam.statusTime = 3; return; }
    int64_t free = svc.media ? svc.media->FreeBytes() : (1ll << 40);
    if (free >= 0 && free < 300ll * 1024 * 1024) {
        cam.status = "Storage is almost full. Free up some space on your headset to record."; cam.statusTime = 4; cam.statusColor = Hex(0xff8070);
        Ui("error_buzz", .5f); return;
    }
    std::string name = UniqueClipName(cam.clips, "CheetsDemise_" + Platform::LocalTimestamp() + "_" + std::to_string((int)kFovPresets[set.fovPreset]) + "deg");
    std::unique_ptr<IClipRecorder> r(svc.recorders->Create());
    std::string err;
    int w = set.recordQuality ? 1280 : 960, hgt = set.recordQuality ? 720 : 540;
    if (!r || !r->Begin(name, w, hgt, 30, Mixer::kRate, err)) {
        cam.status = "Could not start recording: " + err; cam.statusTime = 4; cam.statusColor = Hex(0xff8070); return;
    }
    if (cam.capture.w != w) { cam.capture.Destroy(); cam.capture.Create(w, hgt); }
    { std::lock_guard<std::mutex> l(cam.recMtx); cam.rec = std::move(r); }
    cam.recording = true; cam.recStart = time; cam.lastFrameT = -1; cam.cur = ClipStats{};
    ClipRecord cr; cr.name = name; cr.fov = kFovPresets[set.fovPreset]; cr.started = time; cam.clips.push_back(cr);
    cam.status = "REC"; cam.statusTime = 0; Sfx("rec_start", phys.GetPose(items[cam.item].body).p, .5f);
}

void Game::StopRecording() {
    if (!cam.recording) return;
    cam.recording = false;
    std::unique_ptr<IClipRecorder> r; { std::lock_guard<std::mutex> l(cam.recMtx); r = std::move(cam.rec); }
    int idx = (int)cam.clips.size() - 1; auto& cr = cam.clips[idx];
    cr.st = cam.cur; cr.verdict = Judge(cam.cur); cr.duration = (float)(time - cr.started); cam.lastClipIndex = idx;
    cam.pendingSaves++;
    cam.status = "Saving..."; cam.statusTime = 30; cam.statusColor = Hex(0xffe0a0);
    Sfx("rec_stop", phys.GetPose(items[cam.item].body).p, .5f);
    IClipRecorder* raw = r.get(); cam.finishing.push_back(std::move(r));
    raw->End([this, idx, raw](MediaResult res) {
        Post([this, idx, raw, res]() {
            cam.pendingSaves--;
            auto& c = cam.clips[idx]; c.saved = res.ok; c.failed = !res.ok; c.where = res.displayPath;
            if (res.ok) { cam.status = "Saved  " + res.displayPath; cam.statusColor = Hex(0x90ffa0); Ui("saved_chime", .6f); Toast("Saved video: " + res.displayPath, 4); }
            else { cam.status = res.error; cam.statusColor = Hex(0xff8070); Ui("error_buzz", .5f); Toast(res.error, 5); }
            cam.statusTime = 5;
            cam.finishing.erase(std::remove_if(cam.finishing.begin(), cam.finishing.end(), [raw](const std::unique_ptr<IClipRecorder>& p) { return p.get() == raw; }), cam.finishing.end());
        });
    });
}

void Game::TakePhoto() { cam.photoQueued = true; Sfx("photo_shutter", phys.GetPose(items[cam.item].body).p, .7f); }

ClipVerdict Game::Judge(const ClipStats& s) const {
    if (s.frames < 5) return ClipVerdict::Missed;
    if (s.liftingFrames >= 15 && s.maxCoverage >= 0.02f) return ClipVerdict::Good;
    if (s.liftingFrames >= 15) return ClipVerdict::Far;
    if (s.shoeFrames > s.frames / 2) return ClipVerdict::Shoes;
    if (s.ceilingFrames > s.frames / 2) return ClipVerdict::Ceiling;
    return ClipVerdict::Missed;
}
const ClipRecord* Game::LatestClip() const {
    for (int i = (int)cam.clips.size() - 1; i >= 0; i--) if (!cam.clips[i].photo && (i != (int)cam.clips.size() - 1 || !cam.recording)) return &cam.clips[i];
    return nullptr;
}

// called for every recorded frame: what is actually inside the camera's frame?
void Game::AnalyseCameraFrame() {
    ClipStats& st = cam.cur; st.frames++;
    Pose lp = cam.stabilized; float hf = Rad(cam.fovNow); float tx = std::tan(hf * .5f), ty = tx / kCapAspect;
    Pose inv = lp.Inverse();
    auto project = [&](const Vec3& w, Vec2& out) { Vec3 c = inv * w; if (c.z > -0.05f) return false; out = {c.x / (-c.z) / tx, c.y / (-c.z) / ty}; return true; };
    // shutter opening: corners of the moving shutter edge region and the gap beneath it
    float top = std::min(3.5f, shutterH + 0.6f);
    Vec3 corners[4] = {{-3.f, 0.05f, -16.f}, {1.f, 0.05f, -16.f}, {1.f, top, -16.f}, {-3.f, top, -16.f}};
    float mnx = 9, mny = 9, mxx = -9, mxy = -9; int inFront = 0;
    for (auto& c : corners) { Vec2 p; if (project(c, p)) { inFront++; mnx = std::min(mnx, p.x); mxx = std::max(mxx, p.x); mny = std::min(mny, p.y); mxy = std::max(mxy, p.y); } }
    float cover = 0;
    if (inFront == 4) {
        float x0 = std::max(mnx, -1.f), x1 = std::min(mxx, 1.f), y0 = std::max(mny, -1.f), y1 = std::min(mxy, 1.f);
        if (x1 > x0 && y1 > y0) cover = (x1 - x0) * (y1 - y0) / 4.f;
    }
    bool visible = false;
    if (cover > 0.002f) {
        // line of sight to the middle of the opening (walls, booth glass frame, etc.)
        Vec3 mid{-1.f, std::max(0.3f, shutterH * .5f), -16.05f};
        RayHit hit; visible = !phys.RayCast(lp.p, mid, hit, items[cam.item].body) || Length(hit.point - mid) < 0.6f;
    }
    if (visible) { st.shutterFrames++; st.sumCoverage += cover; st.maxCoverage = std::max(st.maxCoverage, cover); if (shutterLifting) st.liftingFrames++; }
    // what is the camera pointed at? (shoes / ceiling commentary)
    Vec3 f = lp.Fwd(); float pitch = Deg(std::asin(Clamp(f.y, -1, 1)));
    RayHit hit; bool h = phys.RayCast(lp.p, lp.p + f * 3.f, hit, items[cam.item].body);
    if (pitch < -50 && (!h || (hit.point.y < 0.25f && Length(Flat(hit.point - bodyPos)) < 1.0f))) st.shoeFrames++;
    if (pitch > 45 || (h && hit.point.y > 2.6f)) st.ceilingFrames++;
}

void Game::UpdateCamera() {
    Item& it = items[cam.item];
    Pose body = phys.GetPose(it.body);
    cam.lensWorld = body * Pose{kLensLocal, {}};
    // stabilisation: smooth small tremors, follow deliberate pans (speed-adaptive filter)
    float target = kFovPresets[set.fovPreset];
    cam.fovNow = Lerp(cam.fovNow, target, Damp(14, dt));
    if (!cam.stabInit) { cam.stabilized = cam.lensWorld; cam.stabInit = true; }
    if (set.stabilize) {
        float angSpeed = Deg(AngleBetween(cam.stabilized.q, cam.lensWorld.q)) / std::max(dt, 1e-3f);
        float linSpeed = Length(cam.lensWorld.p - cam.stabilized.p) / std::max(dt, 1e-3f);
        float kq = Damp(Lerp(6.f, 40.f, Saturate((angSpeed - 8.f) / 60.f)), dt);
        float kp = Damp(Lerp(10.f, 45.f, Saturate((linSpeed - .08f) / .6f)), dt);
        bool supported = it.heldBy[1] >= 0;   // a steadying hand makes it calmer still
        if (supported) { kq *= .6f; kp *= .7f; }
        cam.stabilized.q = Slerp(cam.stabilized.q, cam.lensWorld.q, kq);
        cam.stabilized.p = Lerp(cam.stabilized.p, cam.lensWorld.p, kp);
    } else cam.stabilized = cam.lensWorld;
    // keep the horizon from rolling wildly when stabilised: limit roll a little
    if (set.stabilize) { Vec3 fw = cam.stabilized.Fwd(); Quat level = LookRotation(fw, {0, 1, 0}); cam.stabilized.q = Slerp(cam.stabilized.q, level, .08f); }
    cam.recBlink += dt; if (cam.statusTime > 0) cam.statusTime -= dt; if (cam.fovFlash > 0) cam.fovFlash -= dt;
    // storage filled up mid-clip: stop gracefully and keep what was filmed
    if (cam.recording) {
        std::string why; bool failed; { std::lock_guard<std::mutex> l(cam.recMtx); failed = cam.rec && cam.rec->Failed(&why); }
        if (failed) { StopRecording(); cam.status = "Storage is full. Recording stopped."; cam.statusTime = 6; cam.statusColor = Hex(0xff8070); }
        else if (svc.media && std::fmod(time - cam.recStart, 2.0) < dt && svc.media->FreeBytes() >= 0 && svc.media->FreeBytes() < 64ll * 1024 * 1024) {
            // stop while there is still room to finish the file properly, so the clip is kept
            StopRecording(); Toast("Storage is almost full. Recording stopped and the clip is being saved.", 5);
        }
        else if (time - cam.recStart > 10 * 60) { StopRecording(); Toast("Clips are limited to 10 minutes. Start another one any time."); }
    }
}

void Game::RenderCameraIfDue(bool force) {
    // the viewfinder and the recording share one render: what you see on the screen is what is saved
    bool recording = cam.recording;
    double interval = 1.0 / 30.0;
    bool due = force || (recording ? (cam.lastFrameT < 0 || time - cam.lastFrameT >= interval - 0.004) : (time - cam.lastPreview >= (set.previewQuality ? 1.0 / 30.0 : 1.0 / 18.0)));
    Item& it = items[cam.item];
    bool visibleToPlayer = Length(phys.GetPose(it.body).p - headWorld.p) < 4.f;
    if (!due || (!recording && !visibleToPlayer && !cam.photoQueued)) return;
    RenderTarget& rt = recording ? cam.capture : cam.preview;
    float hf = Rad(cam.fovNow);
    View v; v.count = 1; v.eye[0] = v.eye[1] = cam.stabilized.p;
    v.viewProj[0] = v.viewProj[1] = Mat4::Perspective(hf, kCapAspect, 0.05f, 80.f) * ViewMatrix(cam.stabilized);
    extern void SetOutputGamma(bool);
    glBindFramebuffer(GL_FRAMEBUFFER, rt.fbo); glViewport(0, 0, rt.w, rt.h);
    SetOutputGamma(true);
    bool saveRain = R->drawRain; R->drawRain = recording;   // rain streaks only in the saved video
    R->skipTex = rt.color; R->Render(v, false, !recording, 0); R->skipTex = 0;
    R->drawRain = saveRain;
    if (recording) {
        cam.lastFrameT = cam.lastFrameT < 0 ? time : cam.lastFrameT + interval;
        if (time - cam.lastFrameT > 0.2) cam.lastFrameT = time;
        AnalyseCameraFrame();
        std::lock_guard<std::mutex> l(cam.recMtx);
        if (cam.rec) cam.rec->SubmitFrame(rt.color, time - cam.recStart);
    }
    cam.lastPreview = time;
    if (cam.photoQueued) {
        cam.photoQueued = false;
        RenderTarget& p = cam.photoRT;
        glBindFramebuffer(GL_FRAMEBUFFER, p.fbo); glViewport(0, 0, p.w, p.h);
        R->skipTex = p.color; R->Render(v, false, false, 0); R->skipTex = 0;
        std::vector<uint8_t> px(p.w * p.h * 4), flip(p.w * p.h * 4);
        glReadPixels(0, 0, p.w, p.h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (int y = 0; y < p.h; y++) memcpy(&flip[(size_t)y * p.w * 4], &px[(size_t)(p.h - 1 - y) * p.w * 4], p.w * 4);
        std::string name = UniqueClipName(cam.clips, "CheetsDemise_" + Platform::LocalTimestamp() + "_" + std::to_string((int)kFovPresets[set.fovPreset]) + "deg");
        ClipRecord cr; cr.name = name; cr.photo = true; cr.fov = kFovPresets[set.fovPreset]; cam.clips.push_back(cr); int idx = (int)cam.clips.size() - 1;
        cam.pendingSaves++; cam.status = "Saving photo..."; cam.statusTime = 10;
        if (svc.media) svc.media->SavePhoto(name, p.w, p.h, std::move(flip), [this, idx](MediaResult r) {
            Post([this, idx, r]() {
                cam.pendingSaves--; cam.clips[idx].saved = r.ok; cam.clips[idx].where = r.displayPath;
                if (r.ok) { cam.status = "Saved  " + r.displayPath; cam.statusColor = Hex(0x90ffa0); Ui("saved_chime", .6f); Toast("Saved photo: " + r.displayPath, 4); }
                else { cam.status = r.error; cam.statusColor = Hex(0xff8070); Ui("error_buzz", .5f); }
                cam.statusTime = 5;
            });
        });
    }
    SetOutputGamma(false);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Game::DrawCamera(const Item& it, const Mat4& m) {
    Pose body = phys.GetPose(it.body);
    Vec3 amb = SampleLight(body.p) + Vec3(.02f, .02f, .025f);
    auto add = [&](const MeshPtr& mesh, const Pose& local, Color tint = {1, 1, 1, 1}) {
        DrawItem d; d.mesh = mesh.get(); d.model = Mat4::FromPose(body * local); d.ambient = amb; d.tint = tint; R->Add(d);
    };
    (void)m;
    Color hl = {1 + it.highlight * .25f, 1 + it.highlight * .25f, 1 + it.highlight * .25f, 1};
    add(camBody, {}, hl); add(camStrap, {});
    float zoom = (cam.fovNow - 45.f) / 50.f;   // lens barrel extends for narrow FOV, ring turns
    add(camLens, {{0, .006f, -.09f - (1 - zoom) * .012f}, Quat::AxisAngle({0, 0, 1}, zoom * 2.5f)});
    // buttons: top shutter (index), rear record buttons (thumbs), lens button, mode switch
    float trigL = 0; for (int h = 0; h < 2; h++) if (hands[h].heldItem == it.id && !hands[h].support) trigL = in.hand[h].trigger;
    add(camButton, {{0, .044f - trigL * .002f, -.045f}, {}});
    for (int s = -1; s <= 1; s += 2) add(camButton, {{s * .024f, -.024f, .0855f}, Quat::AxisAngle({1, 0, 0}, PI * .5f)}, {.6f, .6f, .6f, 1});
    // record light: steady red while recording (blinks), dim when idle, green while charging on the dock
    bool on = cam.recording && std::fmod(cam.recBlink, 1.f) < .7f;
    Color led = cam.recording ? (on ? Color{1.6f, .2f, .15f, 1} : Color{.3f, .05f, .05f, 1}) : (it.docked ? Color{.2f, 1.2f, .3f, 1} : Color{.15f, .05f, .05f, 1});
    add(camLed, {{.026f, .033f, -.084f}, {}}, led); add(camLed, {{.0f, .037f, .086f}, {}}, led);
    if (cam.recording) R->lights.push_back({body * Vec3(0, .04f, -.09f), {.6f * on, .03f, .02f, 1}, 0.9f});
    // live viewfinder screen on the back
    Pose screen = body * Pose{{0, .015f, .0875f}, Quat::AxisAngle({0, 1, 0}, PI)};
    GLuint tex = cam.recording ? cam.capture.color : cam.preview.color;
    R->Panel(screen, .058f, .0326f, {1, 1, 1, 1}, false, tex, .002f);
    // on-screen overlay (drawn just in front of the screen)
    Pose ov = screen; ov.p = ov.p + screen.q * Vec3(0, 0, .0006f);
    auto txt = [&](const std::string& s, float x, float y, float sz, Color c, int al = 0) { Pose p = ov; p.p = ov * Vec3(x, y, 0); R->Text(s, p, sz, c, al); };
    if (cam.recording) {
        int secs = (int)(time - cam.recStart);
        char b[32]; snprintf(b, sizeof b, "REC %02d:%02d", secs / 60, secs % 60);
        txt(b, -.027f, .0145f, .0042f, on ? Color{1, .25f, .2f, 1} : Color{.8f, .8f, .8f, 1});
    } else txt(set.cameraMode ? "VIDEO" : "PHOTO", -.027f, .0145f, .0042f, {.9f, .9f, .9f, 1});
    char fb[24]; snprintf(fb, sizeof fb, "HFOV %d\xC2\xB0", (int)kFovPresets[set.fovPreset]);
    txt(fb, .027f, .0145f, cam.fovFlash > 0 ? .0055f : .0042f, cam.fovFlash > 0 ? Color{1, .9f, .4f, 1} : Color{.9f, .9f, .9f, 1}, 2);
    if (set.stabilize) txt("STAB", .027f, -.012f, .0035f, {.6f, .9f, 1, 1}, 2);
    if (cam.statusTime > 0 && !cam.status.empty() && cam.status != "REC") {
        Pose p = ov; p.p = ov * Vec3(0, -.028f, 0);
        R->Text(cam.status, p, .0034f, cam.statusColor, 1, .075f);
    }
}
