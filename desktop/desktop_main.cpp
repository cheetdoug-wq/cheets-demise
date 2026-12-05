// Cheet's Demise — desktop test harness (Linux, headless Mesa EGL).
// Runs the real game code with scripted headset/controller input, writes screenshots, the saved photo and
// video clip (H.264 + AAC through ffmpeg), and a pass/fail report. Not shipped in the APK.
#include "gameclass.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <chrono>
#include <thread>
#include <fstream>
#include <sstream>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <ctime>
#include "stb_image_write.h"

static std::string gAssets = "app/src/main/assets", gOut = "desktop_out";
static int64_t gFakeFree = -1;          // test override for free storage
static int gFailAfterFrames = -1;       // test: storage fills up mid-clip
static double gSimTime = 0;

static void MkDirs(const std::string& p) { std::string cur; std::stringstream ss(p); std::string part; while (std::getline(ss, part, '/')) { cur += part + "/"; mkdir(cur.c_str(), 0755); } }
static bool Exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

namespace Platform {
bool LoadAsset(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(gAssets + "/" + path, std::ios::binary); if (!f) return false;
    out.assign(std::istreambuf_iterator<char>(f), {}); return true;
}
std::string DataDir() { std::string d = gOut + "/data"; MkDirs(d); return d; }
double NowSeconds() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::string LocalTimestamp() {
    time_t t = time(nullptr) + (time_t)gSimTime; tm lt; localtime_r(&t, &lt); char b[64]; strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", &lt); return b;
}
}

static std::string Unique(const std::string& dir, const std::string& name, const std::string& ext) {
    static std::mutex m; std::lock_guard<std::mutex> l(m);   // reserve the name so parallel saves never collide
    std::string p = dir + "/" + name + ext; int k = 2;
    while (Exists(p)) p = dir + "/" + name + "_" + std::to_string(k++) + ext;
    fclose(fopen(p.c_str(), "wb"));
    return p;
}

// ---------------------------------------------------------------- media (photos)
struct DeskMedia : IMediaSaver {
    void SavePhoto(const std::string& name, int w, int h, std::vector<uint8_t>&& rgba, std::function<void(MediaResult)> done) override {
        std::string dir = gOut + "/shared/Pictures/Cheets Demise"; MkDirs(dir);
        std::string p = Unique(dir, name, ".jpg");
        MediaResult r; r.ok = stbi_write_jpg(p.c_str(), w, h, 4, rgba.data(), 92) != 0;
        r.displayPath = p.substr(gOut.size() + 8); if (!r.ok) r.error = "Could not save the photo.";
        done(r);
    }
    int64_t FreeBytes() override { if (gFakeFree >= 0) return gFakeFree; struct statvfs s; if (statvfs(".", &s)) return -1; return (int64_t)s.f_bavail * s.f_frsize; }
};

// ---------------------------------------------------------------- video clips via ffmpeg
struct DeskRecorder : IClipRecorder {
    std::string name, tmpVideo, tmpAudio; int w = 0, h = 0, fps = 30, rate = 48000; FILE* pipe = nullptr; GLuint fbo = 0;
    std::vector<int16_t> audio; std::mutex am; int frames = 0; bool failed = false;
    bool Begin(const std::string& n, int w_, int h_, int fps_, int sr, std::string& err) override {
        name = n; w = w_; h = h_; fps = fps_; rate = sr; MkDirs(gOut + "/tmp");
        tmpVideo = gOut + "/tmp/" + n + "_v.mp4"; tmpAudio = gOut + "/tmp/" + n + "_a.wav";
        char cmd[1024]; snprintf(cmd, sizeof cmd, "ffmpeg -loglevel error -y -f rawvideo -pix_fmt rgba -s %dx%d -r %d -i - -vf vflip -c:v libx264 -preset veryfast -pix_fmt yuv420p \"%s\"", w, h, fps, tmpVideo.c_str());
        pipe = popen(cmd, "w"); if (!pipe) { err = "ffmpeg not found"; return false; }
        glGenFramebuffers(1, &fbo); return true;
    }
    void SubmitFrame(unsigned tex, double) override {
        if (failed || !pipe) return;
        if (gFailAfterFrames >= 0 && frames >= gFailAfterFrames) { failed = true; return; }
        std::vector<uint8_t> px((size_t)w * h * 4);
        GLint prev; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glBindFramebuffer(GL_FRAMEBUFFER, prev);
        fwrite(px.data(), 1, px.size(), pipe); frames++;
    }
    void SubmitAudio(const int16_t* st, int n) override { if (failed) return; std::lock_guard<std::mutex> l(am); audio.insert(audio.end(), st, st + n * 2); }
    bool Failed(std::string* why) override { if (failed && why) *why = "storage full"; return failed; }
    void End(std::function<void(MediaResult)> done) override {
        if (fbo) { glDeleteFramebuffers(1, &fbo); fbo = 0; }
        FILE* p = pipe; pipe = nullptr; std::vector<int16_t> a; { std::lock_guard<std::mutex> l(am); a.swap(audio); }
        std::string tv = tmpVideo, ta = tmpAudio, nm = name; int r = rate, fr = frames, fp = fps;
        std::thread([p, a, tv, ta, nm, r, fr, fp, done]() {
            MediaResult res;
            int rc = p ? pclose(p) : -1;
            // trim/pad audio to the video length so both streams match
            size_t want = (size_t)((double)fr / fp * r) * 2; std::vector<int16_t> aa = a; aa.resize(want, 0);
            FILE* f = fopen(ta.c_str(), "wb");
            if (f) {
                uint32_t dataBytes = (uint32_t)(aa.size() * 2), riff = 36 + dataBytes, fmtLen = 16, sr = r, br = r * 4; uint16_t pcm = 1, ch = 2, ba = 4, bits = 16;
                fwrite("RIFF", 1, 4, f); fwrite(&riff, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmtLen, 4, 1, f); fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f);
                fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f); fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
                fwrite(aa.data(), 2, aa.size(), f); fclose(f);
            }
            std::string dir = gOut + "/shared/Movies/Cheets Demise"; MkDirs(dir);
            std::string out = Unique(dir, nm, ".mp4");
            std::string cmd = "ffmpeg -loglevel error -y -i \"" + tv + "\" -i \"" + ta + "\" -c:v copy -c:a aac -b:a 128k -shortest \"" + out + "\"";
            struct stat so; res.ok = rc == 0 && fr > 0 && system(cmd.c_str()) == 0 && stat(out.c_str(), &so) == 0 && so.st_size > 0;
            if (!res.ok) remove(out.c_str());
            res.displayPath = out.substr(gOut.size() + 8);
            if (!res.ok) res.error = "The clip could not be saved.";
            remove(tv.c_str()); remove(ta.c_str());
            done(res);
        }).detach();
    }
};
struct DeskRecFactory : IRecorderFactory { IClipRecorder* Create() override { return new DeskRecorder(); } };

// ---------------------------------------------------------------- scripted speech
struct ScriptSpeech : ISpeech {
    std::vector<std::string> queue; std::vector<SpeechEvent> out; bool on = false; std::string next;
    void Start() override { on = true; }
    void Stop() override { if (!on) return; on = false; if (!next.empty()) { out.push_back({SpeechEvent::Final, next}); next.clear(); } else out.push_back({SpeechEvent::NoMatch, ""}); }
    void Cancel() override { on = false; }
    bool Poll(SpeechEvent& e) override { if (out.empty()) return false; e = out.front(); out.erase(out.begin()); return true; }
    std::string Backend() override { return "Scripted test"; }
    bool MicPermitted() override { return true; }
    void RequestMic() override {}
    float InputLevel() override { return on ? .4f : 0; }
    void PickKeyFile() override {}
    bool HasKey() override { return false; }
};

// ---------------------------------------------------------------- harness
struct Report {
    std::vector<std::string> lines; int fails = 0;
    void Check(bool ok, const std::string& what) { lines.push_back(std::string(ok ? "PASS  " : "FAIL  ") + what); if (!ok) fails++; LOGI("%s %s", ok ? "PASS" : "FAIL", what.c_str()); }
    void Note(const std::string& s) { lines.push_back("NOTE  " + s); LOGI("NOTE %s", s.c_str()); }
};

int main(int argc, char** argv) {
    if (argc > 1) gAssets = argv[1];
    if (argc > 2) gOut = argv[2];
    setvbuf(stdout, nullptr, _IOLBF, 0);
    MkDirs(gOut + "/shots");
    // ---- EGL surfaceless context
    auto getPlat = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay dpy = getPlat ? getPlat(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(dpy, nullptr, nullptr)) { LOGE("eglInitialize failed"); return 1; }
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint cfgAttr[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE}; EGLConfig cfg; EGLint n = 0;
    eglChooseConfig(dpy, cfgAttr, &cfg, 1, &n);
    EGLint ctxAttr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 2, EGL_NONE};
    EGLContext ctx = eglCreateContext(dpy, n ? cfg : EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ctxAttr);
    if (!ctx || !eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { LOGE("context failed"); return 1; }
    LOGI("GL: %s | %s", glGetString(GL_RENDERER), glGetString(GL_VERSION));

    Renderer R; if (!R.Init(false)) { LOGE("renderer init failed"); return 1; }
    Mixer mix; DeskMedia media; DeskRecFactory recs; ScriptSpeech speech;
    Services svc; svc.media = &media; svc.recorders = &recs; svc.speech = &speech;
    int hapticCount = 0; svc.haptic = [&](int, float, float) { hapticCount++; };
    Game g; g.Init(&R, &mix, svc);
    g.set.recordQuality = 0;   // 960x540 keeps the software renderer quick
    Report rep;

    const int SW = 1280, SH = 720; RenderTarget screen; screen.Create(SW, SH);
    FrameInput in; in.dt = 1 / 72.f; in.profile = "/interaction_profiles/oculus/touch_controller";
    in.head.p = {0, 1.62f, 0}; for (int i = 0; i < 2; i++) in.hand[i].active = true;
    auto toTrack = [&](const Pose& w) { return g.rig.Inverse() * w; };
    auto lookAt = [&](const Vec3& target) { Vec3 hw = g.ToWorld(in.head.p); Vec3 d = g.rig.q.Conj() * (target - hw); in.head.q = LookRotation(d); };
    // idle hand poses in front of the body (tracking space relative to the head)
    auto restHand = [&](int i) { Pose hp = in.head; float yaw = YawOf(hp.q); Quat qy = Quat::AxisAngle({0, 1, 0}, yaw);
        in.hand[i].grip = {hp.p + qy * Vec3(i ? .2f : -.2f, -.45f, -.3f), qy * Quat::AxisAngle({1, 0, 0}, -.3f)}; in.hand[i].aim = {in.hand[i].grip.p, qy * Quat::AxisAngle({1, 0, 0}, -.5f)}; };
    std::vector<uint8_t> px(SW * SH * 4), flip(SW * SH * 4);
    auto shot = [&](const std::string& name) {
        g.BuildDrawList();
        Pose eyes[2] = {in.head, in.head}; Mat4 proj[2]; proj[0] = proj[1] = Mat4::Perspective(Rad(100), (float)SW / SH, .05f, 120.f);
        View v; g.SetEyeView(v, eyes, proj); v.count = 1;
        extern void SetOutputGamma(bool);
        glBindFramebuffer(GL_FRAMEBUFFER, screen.fbo); glViewport(0, 0, SW, SH); SetOutputGamma(true);
        R.Render(v, false, false, g.vignetteAmt); SetOutputGamma(false);
        glReadPixels(0, 0, SW, SH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        for (int y = 0; y < SH; y++) memcpy(&flip[(size_t)y * SW * 4], &px[(size_t)(SH - 1 - y) * SW * 4], SW * 4);
        for (size_t i = 3; i < flip.size(); i += 4) flip[i] = 255;
        stbi_write_png((gOut + "/shots/" + name + ".png").c_str(), SW, SH, 4, flip.data(), SW * 4);
        LOGI("shot %s", name.c_str());
    };
    // one simulated frame: game update, offscreen camera render, mixer
    double audioAcc = 0; std::vector<float> abuf; double renderMs = 0; int renderN = 0, framesRun = 0;
    auto step = [&]() {
        in.time += in.dt; gSimTime = in.time;
        g.Update(in);
        double t0 = Platform::NowSeconds();
        g.BuildDrawList();
        g.RenderCameraIfDue();
        renderMs += (Platform::NowSeconds() - t0) * 1000; renderN++;
        audioAcc += in.dt * Mixer::kRate; int fr = (int)audioAcc; audioAcc -= fr; abuf.resize(fr * 2); mix.Render(abuf.data(), fr);
        framesRun++;
    };
    auto run = [&](float secs, std::function<void()> each = nullptr) { int nfr = (int)(secs * 72); for (int i = 0; i < nfr; i++) { if (each) each(); step(); } };
    // hand pose that holds the camera at world pose cp (right hand, main grip)
    auto handForCamera = [&](const Pose& cp) { Item c = g.items[g.cam.item]; Pose cur = g.phys.GetPose(c.body); Pose hw = g.GrabPoseWorld(c, c.grabs[0], 1); Pose rel = cur.Inverse() * hw; return cp * rel; };
    auto aimCamera = [&](const Vec3& target, float down = .14f, float fwd = .34f, float side = .06f) {
        Vec3 hw = g.headWorld.p; Vec3 f = Normalize(Flat(target - hw)); Vec3 r = Cross(f, {0, 1, 0});
        Pose cp{hw + f * fwd + r * side + Vec3(0, -down, 0), {}}; cp.q = LookRotation(target - cp.p);
        Pose h = handForCamera(cp); in.hand[1].grip = toTrack(h); in.hand[1].aim = in.hand[1].grip;
    };
    auto press = [&](bool& b, std::function<void()> each = nullptr) { b = true; run(.1f, each); b = false; run(.1f, each); };
    auto walkTo = [&](Vec3 target, std::function<void()> each = nullptr, float maxSecs = 30) {
        for (int i = 0; i < maxSecs * 72; i++) {
            Vec3 d = Flat(target - g.bodyPos); if (Length(d) < .25f) { in.hand[0].stick = {0, 0}; return true; }
            lookAt({target.x, g.headWorld.p.y, target.z}); restHand(0); in.hand[0].stick = {0, 1};
            if (each) each(); step();
        }
        in.hand[0].stick = {0, 0}; return false;
    };
    // press a UI button with the right-hand ray
    auto pointAndClick = [&](std::vector<UiButton>& btns, const Pose& panel, const std::string& id) {
        for (auto& b : btns) if (b.id == id) {
            Vec3 bw = panel * Vec3(b.x, b.y, 0); Vec3 from = g.headWorld.p + Vec3(.15f, -.25f, 0);
            Pose aim{from, LookRotation(bw - from)}; Pose t = toTrack(aim);
            in.hand[1].aim = t; in.hand[1].grip = t; in.hand[1].trigger = 0; run(.15f);
            in.hand[1].trigger = 1; run(.1f); in.hand[1].trigger = 0; run(.1f);
            return true;
        }
        return false;
    };
    // ================= scenario =================
    restHand(0); restHand(1); lookAt({-0.25f, 1.42f, 2.5f}); run(1.f, [&] { restHand(0); });
    { Pose cp = g.phys.GetPose(g.items[g.cam.item].body); rep.Note("camera at " + std::to_string(cp.p.x) + "," + std::to_string(cp.p.y) + "," + std::to_string(cp.p.z)); }
    shot("01_title");
    rep.Check(g.mission == MissionState::Title, "boots to the title panel inside the repair shop");
    pointAndClick(g.menuButtons, g.menuPose, "start");
    rep.Check(g.mission == MissionState::Intro, "Start button (ray + trigger) begins the encounter");
    // look around the shop: rain on the windows, neon, mechanic, courtyard through the glass
    lookAt({0.25f, 1.3f, 3.9f}); restHand(1); run(5.f, [&] { restHand(0); restHand(1); });
    shot("02_mags_at_radio");
    rep.Check(g.npcs[0].talked, "Mags greets the player unprompted");
    lookAt({0.2f, 1.2f, -8.f}); run(.5f, [&] { restHand(0); restHand(1); }); shot("03_window_courtyard_booth");
    // grab the camera from the mat
    lookAt({-0.78f, 1.05f, 2.9f});
    { Item c = g.items[g.cam.item]; Pose target = g.GrabPoseWorld(c, c.grabs[0], 1); Pose start = g.hands[1].trackedWorld;
      for (int i = 0; i < 72; i++) { float t = Smooth(i / 60.f); in.hand[1].grip = toTrack(Lerp(start, target, t)); in.hand[1].aim = in.hand[1].grip; in.hand[1].squeeze = i > 50 ? 1.f : 0.f; restHand(0); step(); }
      shot("04_grabbing_camera"); }
    bool holding = g.hands[1].heldItem == g.cam.item;
    rep.Check(holding, "right hand grabs the camera from the rubber mat with grip");
    rep.Check(g.mission == MissionState::HasCamera, "objective advances once the camera is held");
    lookAt({0.2f, 1.4f, 3.9f});
    auto holdUp = [&] { aimCamera({0.25f, 1.5f, 3.85f}); restHand(0); };
    run(1.5f, holdUp); shot("05_camera_in_hand_viewfinder");
    // photo: switch to photo mode (B), trigger, back to video
    press(in.hand[1].secondary, holdUp);
    rep.Check(g.set.cameraMode == 0, "B switches the camera to photo mode");
    in.hand[1].trigger = 1; run(.15f, holdUp); in.hand[1].trigger = 0; run(1.f, holdUp);
    { bool saved = false; std::string where; for (auto& c : g.cam.clips) if (c.photo && c.saved) { saved = true; where = c.where; }
      rep.Check(saved && Exists(gOut + "/shared/" + where), "photo written to shared Pictures/Cheets Demise: " + where); }
    press(in.hand[1].secondary, holdUp);
    rep.Check(g.set.cameraMode == 1, "B switches back to video mode");
    // film your shoes, ask Mags about it
    auto shoes = [&] { Vec3 hw = g.headWorld.p; Vec3 f = Normalize(Flat(g.headWorld.Fwd())); Pose cp{hw + f * .3f + Vec3(0, -.35f, 0), {}}; cp.q = LookRotation(Vec3(0, -1, 0) + f * .15f, f);
        in.hand[1].grip = toTrack(handForCamera(cp)); in.hand[1].aim = in.hand[1].grip; restHand(0); };
    run(.5f, shoes);
    in.hand[1].trigger = 1; run(.15f, shoes); in.hand[1].trigger = 0; run(2.5f, shoes);
    shot("06_filming_shoes");
    in.hand[1].trigger = 1; run(.15f, shoes); in.hand[1].trigger = 0; run(.5f, holdUp);
    for (int i = 0; i < 20 && g.cam.pendingSaves > 0; i++) run(.5f, holdUp);
    { const ClipRecord* c = g.LatestClip(); rep.Check(c && c->verdict == ClipVerdict::Shoes, "clip of the floor is judged as 'shoes' from what was in frame");
      rep.Check(c && c->saved && Exists(gOut + "/shared/" + c->where), "first video clip saved to shared Movies/Cheets Demise: " + (c ? c->where : std::string("-"))); }
    lookAt({0.25f, 1.55f, 3.85f});
    speech.next = "what do you think of this footage";
    in.hand[0].primary = true; run(.6f, holdUp); in.hand[0].primary = false; run(.3f, holdUp);
    rep.Check(g.npcs[0].speakingLine == "m_footage_shoes", "Mags comments on the shoe footage (" + g.npcs[0].speakingLine + ")");
    run(4.f, holdUp);
    // ask where the job is: she looks toward the courtyard, points and answers
    speech.next = "where is it";
    in.hand[0].primary = true; run(.6f, holdUp); in.hand[0].primary = false; run(.8f, holdUp);
    rep.Check(g.npcs[0].speakingLine.rfind("m_where", 0) == 0, "asking 'where is it' gets the Bay Three directions (" + g.npcs[0].speakingLine + ")");
    rep.Check(g.npcs[0].pointTimer > 0, "Mags points while answering");
    shot("07_mags_points_to_courtyard");
    run(4.f, holdUp);
    rep.Check(g.mission == MissionState::Told, "objective: film the shutter");
    // menu: open, go to Settings > Camera, screenshot, back, resume
    lookAt({0.25f, 1.4f, 2.f});
    in.menu = true; run(.1f, holdUp); in.menu = false; run(.3f, holdUp);
    rep.Check(g.menuOpen, "left menu button opens the world-space menu");
    pointAndClick(g.menuButtons, g.menuPose, "settings"); pointAndClick(g.menuButtons, g.menuPose, "tab_camera");
    rep.Check(g.menuPage == "camera", "Settings > Camera page reachable by pointer");
    run(.5f, holdUp); shot("08_menu_camera_settings");
    pointAndClick(g.menuButtons, g.menuPose, "back"); pointAndClick(g.menuButtons, g.menuPose, "back"); pointAndClick(g.menuButtons, g.menuPose, "resume");
    rep.Check(!g.menuOpen, "Resume closes the menu");
    // walk out through the door, across the courtyard to Bay Three
    auto carry = [&] { Vec3 hw = g.headWorld.p; Vec3 f = Normalize(Flat(g.headWorld.Fwd())); aimCamera(hw + f * 5.f + Vec3(0, -.3f, 0)); };
    bool ok = walkTo({0.95f, 0, 1.0f}, carry) && walkTo({0.95f, 0, -0.8f}, carry);
    rep.Check(ok && g.ZoneAt(g.headWorld.p) != 0, "walked out of the shop through the door with the stick");
    rep.Check(g.mission == MissionState::ShutterArmed, "leaving the shop arms the shutter");
    ok = walkTo({0.5f, 0, -6.f}, carry) && walkTo({-1.f, 0, -11.2f}, carry);
    rep.Check(ok, "crossed the courtyard to Bay Three");
    lookAt({-1.f, 1.6f, -16.f});
    auto film = [&] { aimCamera({-1.f, 1.4f, -16.f}); restHand(0); };
    run(.5f, film); shot("09_bay_three_shutter_closed");
    in.hand[1].trigger = 1; run(.15f, film); in.hand[1].trigger = 0;
    rep.Check(g.cam.recording, "recording started at Bay Three");
    // wait for the shutter; cycle lens while filming
    int lensPresses = 0; double started = g.time; bool sawLift = false; int fovBefore = g.set.fovPreset;
    while (g.time - started < 90) {
        film(); step();
        if (g.shutterLifting) sawLift = true;
        if (sawLift && g.shutterH > 2.6f) break;
        if (lensPresses == 0 && g.time - started > 1.5) { press(in.hand[1].primary, film); press(in.hand[1].primary, film); press(in.hand[1].primary, film); lensPresses = 3; }
    }
    rep.Check(g.set.fovPreset == fovBefore, "A cycles the lens 45/70/95 while filming (3 presses back to start)");
    rep.Check(sawLift, "shutter lifted after the clunk warning");
    shot("10_shutter_lifting_robot");
    run(1.5f, film);
    in.hand[1].trigger = 1; run(.15f, film); in.hand[1].trigger = 0; run(2.5f, film);
    { const ClipRecord* c = g.LatestClip();
      rep.Check(c && c->verdict == ClipVerdict::Good, "shutter clip judged GOOD from projected frame coverage and line of sight");
      rep.Check(g.mission == MissionState::Captured, "objective: take the footage back");
      rep.Check(c && c->saved, "shutter clip saved: " + (c ? c->where : std::string("-")));
      if (c) rep.Note("clip stats: frames=" + std::to_string(c->st.frames) + " lifting=" + std::to_string(c->st.liftingFrames) + " maxCoverage=" + std::to_string(c->st.maxCoverage)); }
    // back to Mags
    ok = walkTo({0.5f, 0, -6.f}, carry) && walkTo({0.95f, 0, -0.8f}, carry) && walkTo({0.95f, 0, 1.2f}, carry) && walkTo({0.1f, 0, 2.2f}, carry);
    rep.Check(ok, "walked back into the shop");
    lookAt({0.25f, 1.55f, 3.85f}); run(3.f, holdUp);
    rep.Check(g.npcs[0].speakingLine == "m_footage_good", "Mags recognises the shutter footage on return (" + g.npcs[0].speakingLine + ")");
    shot("11_back_with_footage");
    run(3.f, holdUp);
    rep.Check(g.mission == MissionState::Sandbox, "encounter complete: sandbox mode");
    // put the camera back on the dock (gentle set-down + latch)
    { Item c = g.items[g.cam.item]; lookAt({-0.78f, 1.05f, 2.9f}); Pose dockPose{{-0.78f, 1.13f, 2.9f}, Quat::AxisAngle({0, 1, 0}, .15f)};
      Pose target = handForCamera(dockPose); Pose start = g.hands[1].trackedWorld;
      for (int i = 0; i < 90; i++) { in.hand[1].grip = toTrack(Lerp(start, target, Smooth(i / 70.f))); in.hand[1].aim = in.hand[1].grip; restHand(0); step(); }
      in.hand[1].squeeze = 0; run(1.5f, [&] { restHand(0); });
      rep.Check(g.items[g.cam.item].docked, "camera set down on the mat docks with the latch"); }
    // edge: storage nearly full refuses to start with a plain message
    gFakeFree = 100ll << 20; g.StartRecording(); rep.Check(!g.cam.recording && g.cam.status.find("Storage") != std::string::npos, "low storage: plain-English refusal ('" + g.cam.status + "')"); gFakeFree = -1;
    // edge: storage fills mid-clip — recording stops and the filmed part is kept
    gFailAfterFrames = 20; g.StartRecording(); run(2.f); gFailAfterFrames = -1; run(2.f);
    { const ClipRecord* c = g.LatestClip(); rep.Check(!g.cam.recording && c && c->saved, "storage full mid-clip: stops and keeps the part already filmed"); }
    // edge: back-to-back clips both survive
    for (int i = 0; i < 100 && g.cam.pendingSaves > 0; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); run(.05f); }
    { size_t before = 0; for (auto& c : g.cam.clips) if (!c.photo && c.saved) before++;
      g.StartRecording(); run(.7f); g.StopRecording(); g.StartRecording(); run(.7f); g.StopRecording(); run(.5f);
      for (int i = 0; i < 100 && g.cam.pendingSaves > 0; i++) { std::this_thread::sleep_for(std::chrono::milliseconds(100)); run(.05f); }
      size_t after = 0; for (auto& c : g.cam.clips) if (!c.photo && c.saved) after++;
      for (size_t i = g.cam.clips.size() - 2; i < g.cam.clips.size(); i++) rep.Note("b2b clip " + g.cam.clips[i].name + " saved=" + std::to_string(g.cam.clips[i].saved) + " failed=" + std::to_string(g.cam.clips[i].failed) + " pending=" + std::to_string(g.cam.pendingSaves) + " status=" + g.cam.status);
      rep.Check(after == before + 2, "two back-to-back clips both saved"); }
    // sandbox: robot damage response, range reset
    // ---- sandbox: sidearm vs the maintenance robot (dented shoulder droops the arm), reset at the bay bench
    {
        int gun = -1; for (size_t i = 0; i < g.items.size(); i++) if (g.items[i].kind == ItemKind::Sidearm) gun = (int)i;
        Pose rp = g.phys.GetPose(g.robot.body); Vec3 tgt = rp * Vec3(.2f, 1.35f, 0);
        Vec3 from = tgt + Normalize(Vec3(0.2f, 0, 1)) * 3.f;
        int ammo0 = g.items[gun].ammo;
        for (int k = 0; k < 3; k++) {
            Pose gp{from, LookRotation(tgt - from)}; g.phys.SetPose(g.items[gun].body, gp); g.phys.SetVel(g.items[gun].body, {0, 0, 0}, {0, 0, 0});
            g.Fire(1, g.items[gun]); run(.3f);
        }
        rep.Check(g.items[gun].ammo == ammo0 - 3, "sidearm fires and the ammo counter drops (" + std::to_string(ammo0) + " -> " + std::to_string(g.items[gun].ammo) + ")");
        rep.Check(g.robot.shoulderDent > 0.4f, "hits on the robot's shoulder dent it");
        run(2.5f);
        rep.Check(g.robot.armDroop > 0.3f, "dented shoulder makes the arm droop (" + std::to_string(g.robot.armDroop) + ")");
        { Vec3 eye = rp * Vec3(-.6f, 1.6f, 2.4f); Vec3 feet{eye.x, 0.f, eye.z}; g.phys.TeleportCharacter(feet); g.bodyPos = feet; g.smoothFeetY = 0;
          Vec3 hp = g.rig.q * Vec3(in.head.p.x, 0, in.head.p.z); g.rig.p = {feet.x - hp.x, 0, feet.z - hp.z}; run(.3f, [&] { lookAt(rp * Vec3(0, 1.2f, 0)); restHand(0); restHand(1); });
          shot("12_robot_damaged"); }
        for (auto& x : g.inter) if (x.name == "RESET UNIT" && x.onPress) x.onPress();
        run(1.f); rep.Check(g.robot.shoulderDent == 0 && g.robot.armDroop < .05f, "RESET UNIT at the bay workbench restores the robot");
        in.head.p = {0, 1.62f, 0};
    }
    // ---- left-handed: swap sticks, grab and record with the left hand
    {
        g.RestartEncounter(); g.mission = MissionState::Sandbox; run(.5f);
        g.set.leftHanded = true;
        Vec3 f0 = g.bodyPos; lookAt({0.25f, 1.6f, 3.85f}); in.hand[1].stick = {0, -1}; run(.6f); in.hand[1].stick = {0, 0};
        rep.Check(Length(Flat(g.bodyPos - f0)) > .3f, "left-handed mode: right stick moves");
        lookAt({-0.78f, 1.05f, 2.9f});
        Item c = g.items[g.cam.item]; Pose target = g.GrabPoseWorld(c, c.grabs[0], 0); Pose start = g.hands[0].trackedWorld;
        for (int i = 0; i < 72; i++) { in.hand[0].grip = toTrack(Lerp(start, target, Smooth(i / 60.f))); in.hand[0].aim = in.hand[0].grip; in.hand[0].squeeze = i > 50 ? 1.f : 0.f; restHand(1); step(); }
        { Pose cp = g.phys.GetPose(g.items[g.cam.item].body); rep.Note("L-grab: cam " + std::to_string(cp.p.x) + "," + std::to_string(cp.p.y) + "," + std::to_string(cp.p.z) + " hand " + std::to_string(g.hands[0].trackedWorld.p.x) + "," + std::to_string(g.hands[0].trackedWorld.p.y) + "," + std::to_string(g.hands[0].trackedWorld.p.z) + " body " + std::to_string(g.bodyPos.x) + "," + std::to_string(g.bodyPos.z) + " hover " + std::to_string(g.hands[0].hoverItem) + " held " + std::to_string(g.hands[0].heldItem)); }
        rep.Check(g.hands[0].heldItem == g.cam.item, "left hand grabs the camera (mirrored grip)");
        in.hand[0].trigger = 1; run(.15f); in.hand[0].trigger = 0; run(1.f);
        rep.Check(g.cam.recording, "left trigger records with the camera in the left hand");
        in.hand[1].trigger = 1; run(.15f); in.hand[1].trigger = 0; run(.3f);
        rep.Check(g.cam.recording, "the other hand's trigger does not stop the recording");
        in.hand[0].trigger = 1; run(.15f); in.hand[0].trigger = 0; run(3.f);
        rep.Check(!g.cam.recording, "left trigger stops recording");
        in.hand[0].squeeze = 0; run(1.f); g.set.leftHanded = false;
    }
    // performance of the game update on this machine (CPU only; the GPU here is a software rasteriser)
    rep.Note("frames simulated: " + std::to_string(framesRun) + ", avg game CPU ms/frame: " + std::to_string(g.cpuMs) + " (desktop, x86, software GL; not a Quest measurement)");
    rep.Note("haptic pulses requested: " + std::to_string(hapticCount));
    // footage list
    for (auto& c : g.cam.clips) if (c.saved) rep.Note(std::string(c.photo ? "photo " : "video ") + c.where);
    std::ofstream f(gOut + "/report.txt");
    for (auto& l : rep.lines) f << l << "\n";
    f << (rep.fails ? "RESULT: " + std::to_string(rep.fails) + " failing checks\n" : std::string("RESULT: all checks passed\n"));
    f.close();
    LOGI("done: %d fails", rep.fails); fflush(stdout); fflush(stderr);
    std::_Exit(rep.fails ? 2 : 0);
}
