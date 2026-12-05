// Game lifecycle, player locomotion, mission flow and per-frame draw list.
#include "gameclass.h"

static const Vec3 kStartFeet{-0.25f, 0.02f, 1.9f};   // in front of the counter, facing Mags (+Z)
static const float kStartYaw = PI;                    // tracking -Z maps to world +Z

void Game::Init(Renderer* r, Mixer* m, const Services& s) {
    R = r; mix = m; svc = s;
    set.Load();
    phys.Init();
    BuildWorld();
    BuildHandMesh();
    BuildItems();
    BuildCamera();
    BuildSandbox();
    BuildNpcs();
    phys.CreateCharacter(kStartFeet, 0.22f, 1.7f);
    bodyPos = kStartFeet; smoothFeetY = kStartFeet.y;
    rig.q = Quat::AxisAngle({0, 1, 0}, kStartYaw); rig.p = kStartFeet;
    prevHeadValid = false;
    mission = MissionState::Title; menuPage = "title";
    SetObjective("Press Start on the panel");
    // recordings get the game mix (and, if opted in, the microphone) — the mixer calls this on the audio thread
    mix->tap = [this](const int16_t* st, int frames) {
        std::lock_guard<std::mutex> l(cam.recMtx);
        if (cam.recording && cam.rec) cam.rec->SubmitAudio(st, frames);
    };
    for (int i = 0; i < 2; i++) hands[i].side = i;
    time = 0;
}

void Game::OnPause() {
    // the headset was taken off or the app lost focus: stop listening; a recording keeps its data and is finalised
    if (listening && svc.speech) { svc.speech->Cancel(); listening = false; }
    if (cam.recording) StopRecording();
    set.Save();
}
void Game::OnResume() { prevHeadValid = false; }

// ------------------------------------------------------------------ locomotion
static Vec2 ApplyDeadZone(Vec2 s, float dz) {
    float m = std::sqrt(s.x * s.x + s.y * s.y);
    if (m < dz) return {0, 0};
    float k = (std::min(1.f, m) - dz) / (1 - dz) / m; return {s.x * k, s.y * k};
}

void Game::UpdatePlayer() {
    const int moveH = set.leftHanded ? 1 : 0, turnH = 1 - moveH;
    bool allowStick = !menuOpen || true;   // the menu is world-locked; walking away from it is fine
    // ---------------- turning (rotate the rig about the head so the view pivots in place)
    Vec2 ts = ApplyDeadZone(in.hand[turnH].stick, set.deadZone);
    Pose headW = ToWorld(in.head);
    float turn = 0;
    if (set.turnMode == 0) {
        if (snapCooldown > 0) snapCooldown -= dt;
        if (std::fabs(ts.x) > 0.65f && snapCooldown <= 0) { turn = -Rad(set.snapAngle) * (ts.x > 0 ? 1 : -1); snapCooldown = 0.3f; }
        if (std::fabs(ts.x) < 0.3f) snapCooldown = 0;
    } else turn = -Rad(set.turnSpeed) * ts.x * dt;
    if (turn != 0) {
        Quat q = Quat::AxisAngle({0, 1, 0}, turn); Vec3 pivot = headW.p;
        rig.p = pivot + q * (rig.p - pivot); rig.q = Normalize(q * rig.q);
    }
    // ---------------- stick movement
    Vec2 ms = allowStick ? ApplyDeadZone(in.hand[moveH].stick, set.deadZone) : Vec2{};
    Vec3 fwd = set.moveDir == 1 && in.hand[moveH].active ? Flat(ToWorld(in.hand[moveH].aim).Fwd()) : Flat(ToWorld(in.head).Fwd());
    if (Length(fwd) < 1e-3f) fwd = Flat(rig.q * Vec3(0, 0, -1));
    fwd = Normalize(fwd); Vec3 right = Cross(fwd, {0, 1, 0});
    Vec3 stickVel = (fwd * ms.y + right * ms.x) * set.moveSpeed;
    // crouch: capsule height follows the real head height (lean/crouch/reach are physical)
    float headH = in.head.p.y + (set.seated ? set.seatedOffset : 0);
    float capH = Clamp(headH + 0.1f, 0.9f, 1.9f);
    static float lastCapH = 0;
    if (std::fabs(capH - lastCapH) > 0.06f) { phys.SetCharacterHeight(capH); lastCapH = capH; }
    Vec3 f0 = phys.CharacterFeet();
    Vec3 f1 = phys.MoveCharacter(stickVel, dt, grounded);
    Vec3 moved = f1 - f0;
    rig.p.x += moved.x; rig.p.z += moved.z;
    // ---------------- physical walking: the capsule follows the head, with a lean allowance
    headW = ToWorld(in.head);
    Vec3 follow = Flat(headW.p - f1);
    float fl = Length(follow);
    Vec3 f2 = f1;
    if (fl > 0.01f) {
        Vec3 v = follow / dt; float vl = Length(v); if (vl > 4.f) v = v * (4.f / vl);
        bool g2; f2 = phys.MoveCharacter(v, dt, g2); grounded = grounded || g2;
    }
    Vec3 off = Flat(headW.p - f2); float ol = Length(off);
    const float kLean = 0.4f;   // lean over the counter / reach, but never walk through walls
    if (ol > kLean) { Vec3 push = off * ((ol - kLean) / ol); rig.p.x -= push.x; rig.p.z -= push.z; }
    bodyPos = f2;
    // ---------------- vertical: filtered step height so thresholds and stairs don't kick the camera
    float target = f2.y;
    if (target > smoothFeetY) smoothFeetY += (target - smoothFeetY) * Damp(14.f, dt);
    else smoothFeetY += (target - smoothFeetY) * Damp(22.f, dt);
    if (std::fabs(target - smoothFeetY) > 0.5f) smoothFeetY = target;    // teleports / big falls
    rig.p.y = smoothFeetY + (set.seated ? set.seatedOffset : 0.f);
    headWorld = ToWorld(in.head);
    // head inside geometry: fade the view instead of showing the inside of walls
    {
        Vec3 chest{bodyPos.x, headWorld.p.y, bodyPos.z};
        RayHit hit; bool blocked = Length(headWorld.p - chest) > 0.05f && phys.RayCast(chest, headWorld.p + Normalize(headWorld.p - chest) * 0.08f, hit);
        headInWall = Lerp(headInWall, blocked ? 1.f : 0.f, Damp(10, dt));
    }
    // ---------------- comfort vignette while artificially moving or smooth turning
    float motion = Length(stickVel) > 0.05f ? 1.f : 0.f;
    if (set.turnMode == 1 && std::fabs(ts.x) > 0.05f) motion = 1;
    float vt = set.comfortVignette ? set.vignette * motion : 0.f;
    vignetteAmt = Lerp(vignetteAmt, vt, Damp(8, dt));
    // ---------------- footsteps
    float sp = Length(Flat(moved)) / std::max(dt, 1e-4f);
    if (grounded && sp > 0.2f) {
        stepAccum += sp * dt;
        if (stepAccum > 0.65f) {
            stepAccum = 0; int z = ZoneAt(bodyPos); bool wet = z == 1;
            static int alt = 0; alt ^= 1;
            Sfx(std::string(wet ? "step_wet_" : "step_tile_") + (alt ? "1" : "0"), bodyPos + Vec3(0, .05f, 0), .35f, .95f + Hash1((float)time) * .1f);
        }
    }
}

void Game::Recenter() {
    // put the body back under the head and face the same way; also asks the system to recenter if available
    Vec3 head = ToWorld(in.head).p;
    Vec3 feet = phys.CharacterFeet();
    rig.p.x += feet.x - head.x; rig.p.z += feet.z - head.z;
    if (svc.requestRecenter) svc.requestRecenter();
    Toast("Recentered");
}

void Game::RestartEncounter() {
    if (cam.recording) StopRecording();
    for (int h = 0; h < 2; h++) if (hands[h].heldItem >= 0) Release(h, false);
    // camera back on the mat, props home
    for (auto& it : items) {
        if (!it.alive || it.kind == ItemKind::CrateShard || it.kind == ItemKind::Panel) continue;
        if (it.kind == ItemKind::Camera) continue;
        phys.SetPose(it.body, it.home); phys.SetVel(it.body, {0, 0, 0}, {0, 0, 0});
    }
    { Item& c = items[cam.item]; c.docked = false; phys.SetPose(c.body, c.home); phys.SetVel(c.body, {0, 0, 0}, {0, 0, 0}); }
    ResetRange(); ResetRobot();
    shutterTarget = shutterH = .45f; shutterWarn = -1; shutterTimer = 0; shutterLifting = false; shutterOpenedOnce = false; shutterCycles = 0; nextShutter = 1e9f;
    if (motorV) { mix->Stop(motorV); motorV = 0; }
    for (auto& n : npcs) { if (n.voice) mix->Stop(n.voice); n.voice = 0; n.talked = false; n.talks = 0; n.subtitleTime = 0; n.workBlend = 1; n.hasLook = false; }
    talkedWhere = false; footageAcknowledged = false; hintTimer = 0; reviewedClip = (int)cam.clips.size() - 1;
    // older clips stay in the gallery but do not count for the new attempt
    for (auto& c : cam.clips) c.verdict = ClipVerdict::None;
    phys.TeleportCharacter(kStartFeet); bodyPos = kStartFeet; smoothFeetY = kStartFeet.y;
    rig.q = Quat::AxisAngle({0, 1, 0}, kStartYaw);
    Vec3 hp = rig.q * Vec3(in.head.p.x, 0, in.head.p.z); rig.p = {kStartFeet.x - hp.x, kStartFeet.y, kStartFeet.z - hp.z};
    mission = MissionState::Intro; choiceOpen = false;
    SetObjective("Pick up the camera from the rubber mat");
    Toast("Encounter restarted");
}

void Game::ReturnToTitle() {
    RestartEncounter();
    mission = MissionState::Title; menuButtons.clear(); menuPage = "title";
    SetObjective("Press Start on the panel");
}

// ------------------------------------------------------------------ mission flow
void Game::UpdateMission() {
    bool holding = (hands[0].heldItem == cam.item && !hands[0].support) || (hands[1].heldItem == cam.item && !hands[1].support);
    int z = ZoneAt(headWorld.p);
    switch (mission) {
    case MissionState::Title: return;
    case MissionState::Intro:
        SetObjective("Pick up the camera from the rubber mat");
        hintTimer += dt;
        if (hintTimer > 4.f && !npcs[0].talked && !(npcs[0].voice && mix->Playing(npcs[0].voice))) Respond(0, "greet");
        if (hintTimer > 28.f && !holding) { Respond(0, "ev_hint"); hintTimer = 6.f; }
        if (holding) { mission = MissionState::HasCamera; hintTimer = 0; }
        break;
    case MissionState::HasCamera:
        SetObjective("Ask Mags what she needs filmed (hold A or X to talk)");
        if (talkedWhere) { mission = MissionState::Told; }
        if (z == 1 || z == 2 || z == 3 || z == 4) mission = MissionState::Told;   // walked out on their own: fine
        break;
    case MissionState::Told:
        SetObjective("Film what moves behind the shutter in Bay Three");
        if (z != 0) { mission = MissionState::ShutterArmed; nextShutter = (float)time + 9.f; }
        break;
    case MissionState::ShutterArmed:
        SetObjective(shutterOpenedOnce ? "Wait for the shutter to lift again, and film it" : "Film the Bay Three shutter when it lifts");
        break;
    case MissionState::Captured:
        SetObjective("Take the footage back to Mags");
        break;
    case MissionState::Returned:
        SetObjective("Free play: the bay, range and robot are yours");
        mission = MissionState::Sandbox;
        break;
    case MissionState::Sandbox:
        break;
    }
    // shutter schedule: cycles every ~75 s once armed; the first lift comes soon after you head out
    if (mission >= MissionState::ShutterArmed && mission < MissionState::Captured) {
        if (time >= nextShutter && !shutterLifting && shutterWarn <= 0 && shutterTimer <= 0 && shutterH < .5f) { TriggerShutter(); nextShutter = (float)time + 75.f; }
    }
    // judge the newest finished clip
    if (mission == MissionState::ShutterArmed) {
        const ClipRecord* c = LatestClip();
        if (c && !c->photo && c->verdict == ClipVerdict::Good) { mission = MissionState::Captured; Toast("Got it on tape. Take it back to Mags.", 4); }
    }
    // on return, Mags reviews what was actually in frame (once per new clip)
    if (mission >= MissionState::ShutterArmed && mission <= MissionState::Captured && time - lastReturnCheck > .5) {
        lastReturnCheck = time;
        int newest = -1; for (int i = (int)cam.clips.size() - 1; i >= 0; i--) if (!cam.clips[i].photo && cam.clips[i].verdict != ClipVerdict::None) { newest = i; break; }
        float d = Length(npcs[0].headPos - headWorld.p);
        if (newest >= 0 && newest != reviewedClip && d < 2.8f && !cam.recording && !(npcs[0].voice && mix->Playing(npcs[0].voice))) {
            reviewedClip = newest; Respond(0, "show_footage");
        }
    }
    // dropped camera reaction
    static bool wasHeld = false; static double heldUntil = 0;
    if (holding) { wasHeld = true; heldUntil = time; }
    else if (wasHeld) {
        wasHeld = false; Item& c = items[cam.item];
        if (!c.docked && phys.LinVel(c.body).y < -1.5f) {
            for (size_t i = 0; i < npcs.size(); i++) if (Length(npcs[i].headPos - headWorld.p) < 4.f) { Respond((int)i, "ev_dropped"); break; }
        }
    }
}

// ------------------------------------------------------------------ frame
void Game::Update(const FrameInput& fi) {
    double t0 = Platform::NowSeconds();
    in = fi; dt = Clamp(fi.dt, 1 / 240.f, 1 / 30.f); time += dt; frame++;
    fps = Lerp(fps, 1.f / std::max(fi.dt, 1e-3f), .05f);
    R->BeginFrame(); R->lights.clear();   // UI panels and muzzle flashes are queued during the update
    RunPosted();
    // button edges are tracked in UpdateItems (grip with hysteresis, trigger/face buttons for context use)
    // bus volumes
    mix->master = set.volMaster; mix->busGain[B_SFX] = set.volSfx; mix->busGain[B_NPC] = set.volNpc; mix->busGain[B_UI] = set.volUi; mix->busGain[B_AMBIENCE] = set.volRain;
    if (!in.focused) { headWorld = ToWorld(in.head); mix->SetListener(headWorld); return; }
    UpdatePlayer();
    UpdateHands();
    if (mission != MissionState::Title || true) UpdateItems();
    // fixed physics substeps (90 Hz) for stable stacking and constraints
    static float acc = 0; acc += dt; int steps = 0;
    while (acc >= 1 / 90.f && steps < 3) { phys.Step(1 / 90.f); acc -= 1 / 90.f; steps++; }
    if (steps == 3) acc = 0;
    ProcessImpacts();
    UpdateCamera();
    UpdateNpcs();
    UpdateTalk();
    UpdateMenu();
    UpdateSandbox();
    UpdateMission();
    UpdateAmbience();
    mix->SetListener(headWorld);
    zone = ZoneAt(headWorld.p);
    R->time = (float)time;
    // the neon sign is half dead: one half buzzes and stutters
    float fl = Hash1(std::floor((float)time * 14.f)); R->neonFlicker = fl > .93f ? .15f : (fl > .88f ? .6f : 1.f);
    R->rainCenter = headWorld.p; R->wetness = 1;
    cpuMs = Lerp(cpuMs, (float)((Platform::NowSeconds() - t0) * 1000.0), .05f);
    frameMs = 1000.f / std::max(1.f, fps);
}

void Game::SetEyeView(View& v, const Pose eyesTrack[2], const Mat4 proj[2]) {
    v.count = 2;
    for (int e = 0; e < 2; e++) { Pose w = ToWorld(eyesTrack[e]); v.viewProj[e] = proj[e] * ViewMatrix(w); v.eye[e] = w.p; }
}

void Game::BuildDrawList() {
    for (auto& m : staticMeshes) { DrawItem d; d.mesh = m.get(); d.model = Mat4::Identity(); d.dynamicLit = true; R->Add(d); }
    for (auto& m : glassMeshes) { DrawItem d; d.mesh = m.get(); d.model = Mat4::Identity(); d.transparent = true; d.sortKey = 0; R->Add(d); }
    // items (the camera draws itself with animated parts)
    for (auto& it : items) {
        if (!it.alive || !it.mesh) continue;
        Pose p = phys.GetPose(it.body);
        if (it.kind == ItemKind::Camera) { DrawCamera(it, Mat4::FromPose(p)); continue; }
        DrawItem d; d.mesh = it.mesh.get(); d.model = Mat4::FromPose(p); d.ambient = SampleLight(p.p) + Vec3(.02f, .02f, .025f);
        float hl = 0; for (int h = 0; h < 2; h++) if (hands[h].hoverItem == (&it - &items[0]) && hands[h].heldItem < 0) hl = .08f;
        d.tint = {1 + hl, 1 + hl, 1 + hl, 1};
        R->Add(d);
        if (it.kind == ItemKind::Flashlight && it.lightOn) {
            Vec3 dir = p.q * Vec3(0, 0, -1);
            Light L; L.pos = p * Vec3(0, 0, -.13f); L.color = {3.2f, 3.0f, 2.6f, 1}; L.range = 9; L.dir = dir; L.cosOuter = std::cos(Rad(24)); L.cosInner = std::cos(Rad(12));
            R->lights.push_back(L);
        }
    }
    // hands (left hand = mirrored right-hand mesh)
    for (int i = 0; i < 2; i++) {
        if (!in.hand[i].active && frame > 10) continue;
        DrawItem d; d.mesh = handMesh.get(); d.model = Mat4::Identity(); d.bones = hands[i].bones; d.boneCount = 16;
        d.ambient = SampleLight(hands[i].world.p) + Vec3(.03f, .03f, .035f); d.mirrored = (i == 0);
        R->Add(d);
    }
    // boots under the body, so looking down shows something solid
    if (bootMesh) {
        float yaw = YawOf(headWorld.q);
        DrawItem d; d.mesh = bootMesh.get(); d.model = Mat4::FromPose({{bodyPos.x, smoothFeetY, bodyPos.z}, Quat::AxisAngle({0, 1, 0}, yaw)});
        d.ambient = SampleLight(bodyPos + Vec3(0, .3f, 0)); R->Add(d);
    }
    // desk lamp switch drives a real light
    for (auto& x : inter) if (x.kind == InterKind::Switch && x.on) R->lights.push_back({{-3.4f, 1.45f, 2.6f}, {2.4f, 2.0f, 1.4f, 1}, 3.f, {0, -1, 0}, std::cos(Rad(60)), std::cos(Rad(30))});
    DrawNpcs();
    DrawSandbox();
    // neon sign: CAMERA REPAIR — the left half glows, the right half is dead and flickers
    {
        Pose sign{{-1.f, 2.75f, -0.14f}, Quat::AxisAngle({0, 1, 0}, PI)};   // faces the courtyard
        float f = R->neonFlicker;
        R->Text("CHEET\xE2\x80\x99S", sign * Pose{{-.55f, .16f, 0}, {}}, .2f, {2.2f * f, .5f * f, .9f * f, 1}, 1);
        R->Text("REPAIR", sign * Pose{{.55f, .16f, 0}, {}}, .2f, {.35f, .12f, .16f, 1}, 1);
        Pose inside{{-1.f, 2.75f, -0.12f}, {}};                                // mirrored glow visible through the window
        R->Text("CHEET\xE2\x80\x99S", inside * Pose{{.55f, .16f, 0}, {}}, .2f, {1.2f * f, .3f * f, .5f * f, .6f}, 1);
    }
    // repair ticket (handwritten) and the booth's incident log
    {
        int ti = -1; for (size_t i = 0; i < items.size(); i++) if (items[i].kind == ItemKind::Ticket) ti = (int)i;
        if (ti >= 0) {
            Pose p = phys.GetPose(items[ti].body) * Pose{{0, .0025f, 0}, Quat::AxisAngle({1, 0, 0}, -PI / 2)};
            R->Text("REPAIR TICKET #0417\nCamcorder, red. Customer: Cheet.\nJob: film whatever is moving\nbehind the Bay 3 shutter.\nPaid in advance. \xE2\x80\x94 M.", p * Pose{{0, .045f, 0}, {}}, .0085f, {.12f, .12f, .2f, 1}, 1, .09f);
        }
        Pose log{{7.4f, 0.885f, -8.55f}, Quat::AxisAngle({0, 1, 0}, .2f) * Quat::AxisAngle({1, 0, 0}, -PI / 2)};
        R->Text("INCIDENT LOG\n22:10 power out\n22:40 Bay 3 shutter cycling\n23:05 something moving inside\n23:30 booth latch broken again", log * Pose{{0, .08f, 0}, {}}, .011f, {.1f, .1f, .15f, 1}, 1, .27f);
    }
    // menu / title, HUD and talk choices
    DrawMenu();
    DrawHud();
}
