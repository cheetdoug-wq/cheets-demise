// World-space menu, settings, title screen, HUD (objective, prompts, toasts, voice indicators).
#include "gameclass.h"
#include <fstream>
#include <sstream>

// ------------------------------------------------------------------ settings persistence
bool Settings::Load() {
    std::ifstream f(Platform::DataDir() + "/settings.txt"); if (!f) return false;
    std::string line;
    while (std::getline(f, line)) {
        auto eq = line.find('='); if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq); float v = (float)atof(line.c_str() + eq + 1);
#define F(name) if (k == #name) name = (decltype(name))v;
        F(turnMode) F(snapAngle) F(turnSpeed) F(moveSpeed) F(deadZone) F(vignette) F(moveDir) F(seated) F(leftHanded) F(comfortVignette)
        F(standingEye) F(seatedOffset) F(handSize) F(skinTone) F(showPrompts) F(fovPreset) F(stabilize) F(cameraMode) F(recordMic) F(recordQuality)
        F(liveVoice) F(subtitles) F(volMaster) F(volNpc) F(volRain) F(volSfx) F(volUi) F(previewQuality) F(showFps)
#undef F
    }
    fovPreset = std::max(0, std::min(2, fovPreset));
    return true;
}
void Settings::Save() const {
    std::ofstream f(Platform::DataDir() + "/settings.txt"); if (!f) return;
#define F(name) f << #name << "=" << (float)name << "\n";
    F(turnMode) F(snapAngle) F(turnSpeed) F(moveSpeed) F(deadZone) F(vignette) F(moveDir) F(seated) F(leftHanded) F(comfortVignette)
    F(standingEye) F(seatedOffset) F(handSize) F(skinTone) F(showPrompts) F(fovPreset) F(stabilize) F(cameraMode) F(recordMic) F(recordQuality)
    F(liveVoice) F(subtitles) F(volMaster) F(volNpc) F(volRain) F(volSfx) F(volUi) F(previewQuality) F(showFps)
#undef F
}

// ------------------------------------------------------------------ controller prompts
std::string Game::PromptFor(const std::string& a) const {
    // Quest Touch (and Touch Plus / Pro) share the face-button layout: A/B on the right, X/Y on the left
    bool touch = in.profile.find("touch") != std::string::npos || in.profile.empty();
    if (!touch) { if (a == "lens" || a == "talk") return "Primary button"; if (a == "mode") return "Secondary button"; }
    return a;
}

// ------------------------------------------------------------------ pointer / poke UI
bool Game::PointerUi(std::vector<UiButton>& btns, const Pose& panel, float pw, float ph, std::string& pressed) {
    static std::map<const void*, float> pokePrev[2];
    bool any = false; Pose inv = panel.Inverse();
    for (auto& b : btns) b.hover = Lerp(b.hover, 0.f, Damp(12, dt));
    for (int h = 0; h < 2; h++) {
        if (hands[h].heldItem >= 0 && !hands[h].support && !menuOpen) continue;   // a held tool keeps its trigger
        // direct poke with the index fingertip
        Vec3 tipL = inv * hands[h].indexTip; float prevZ = pokePrev[h].count(&btns) ? pokePrev[h][&btns] : 1.f; pokePrev[h][&btns] = tipL.z;
        for (auto& b : btns) {
            if (!b.enabled) continue;
            bool inside = std::fabs(tipL.x - b.x) < b.w * .5f && std::fabs(tipL.y - b.y) < b.h * .5f;
            if (inside && tipL.z < .03f && tipL.z > -.03f) b.hover = 1;
            if (inside && prevZ > 0.004f && tipL.z <= 0.004f && tipL.z > -.04f) { pressed = b.id; b.press = 1; any = true; Haptic(h, .5f, .03f); }
        }
        // ray pointer from the aim pose
        Pose aim = ToWorld(in.hand[h].aim); Vec3 o = inv * aim.p, d = inv.q * aim.Fwd();
        if (d.z >= -1e-4f || o.z < 0) continue;
        float t = -o.z / d.z; Vec3 hit = o + d * t;
        if (std::fabs(hit.x) > pw * .5f + .05f || std::fabs(hit.y) > ph * .5f + .05f || t > 3.f) continue;
        Vec3 hw = panel * hit;
        // laser + cursor
        Vec3 dirW = hw - aim.p; float len = Length(dirW); Vec3 mid = aim.p + dirW * .5f;
        Vec3 n = Normalize(headWorld.p - mid); n = Normalize(n - Normalize(dirW) * Dot(n, Normalize(dirW)));
        R->Panel({mid, LookRotation(-n, Cross(n, Normalize(dirW)))}, len, .0025f, {.7f, .85f, 1, .45f}, false);
        R->Panel({hw + panel.Fwd() * -.004f, panel.q}, .012f, .012f, {1, 1, 1, .9f}, false, 0, .006f);
        for (auto& b : btns) {
            if (!b.enabled) continue;
            if (std::fabs(hit.x - b.x) < b.w * .5f && std::fabs(hit.y - b.y) < b.h * .5f) {
                if (b.hover < .5f) { Ui("ui_hover", .25f); Haptic(h, .08f, .01f); }
                b.hover = 1; focusHand = h;
                if (hands[h].trig.Down() || (in.hand[h].trigger > .7f && !hands[h].trig.prev && !hands[h].trig.cur)) { pressed = b.id; b.press = 1; any = true; Haptic(h, .4f, .03f); }
            }
        }
    }
    // draw buttons
    for (auto& b : btns) {
        b.press = std::max(0.f, b.press - dt * 4);
        Color base = b.style == 1 ? Color{.25f, .1f, .1f, .92f} : (b.toggled ? Color{.18f, .32f, .26f, .95f} : Color{.16f, .17f, .2f, .92f});
        if (!b.enabled) base = {.1f, .1f, .1f, .6f};
        Color c = Mix(base, {.32f, .38f, .48f, .98f}, b.hover * .8f); c = Mix(c, {.6f, .75f, .9f, 1}, b.press);
        Pose bp = panel * Pose{{b.x, b.y, .002f + .006f * (1 - b.press)}, {}};
        R->Panel(bp, b.w, b.h, c, false, 0, .008f);
        float ts = std::min(b.h * .42f, .02f); Pose tp = panel * Pose{{b.x, b.y + ts * .55f, .009f}, {}};
        R->Text(b.label, tp, ts, b.enabled ? Color{.95f, .95f, .95f, 1} : Color{.5f, .5f, .5f, 1}, 1, b.w * .95f);
    }
    return any;
}

// ------------------------------------------------------------------ menu
void Game::OpenMenu() {
    menuOpen = true; menuPage = "main"; confirmId.clear();
    Vec3 f = Normalize(Flat(headWorld.Fwd())); if (Length(f) < .1f) f = {0, 0, -1};
    menuPose.p = headWorld.p + f * .62f + Vec3(0, -.12f, 0);
    menuPose.q = Quat::AxisAngle({0, 1, 0}, std::atan2(-f.x, -f.z)) ;
    BuildMenuButtons(); Ui("ui_click", .6f);
    for (int h = 0; h < 2; h++) if (hands[h].heldConstraintBody >= 0) hands[h].heldConstraintBody = -1;
}
void Game::CloseMenu() { menuOpen = false; set.Save(); Ui("ui_click", .5f); }

static std::string OnOff(bool b) { return b ? "On" : "Off"; }
static std::string Num(float v, int dec = 1) { char b[32]; snprintf(b, sizeof b, "%.*f", dec, v); return b; }

void Game::BuildMenuButtons() {
    menuButtons.clear();
    auto add = [&](const std::string& id, const std::string& label, float x, float y, float w, float h, int style = 0, bool tog = false) { UiButton b; b.id = id; b.label = label; b.x = x; b.y = y; b.w = w; b.h = h; b.style = style; b.toggled = tog; menuButtons.push_back(b); };
    if (!confirmId.empty()) { add("confirm_yes", "Yes", -.1f, -.08f, .17f, .06f, 1); add("confirm_no", "No", .1f, -.08f, .17f, .06f); return; }
    if (menuPage == "main") {
        const char* ids[] = {"resume", "restart", "recover", "recenter", "settings", "title"};
        const char* labels[] = {"Resume", "Restart Encounter", "Recover Camera", "Recenter", "Settings", "Return to Title"};
        for (int i = 0; i < 6; i++) add(ids[i], labels[i], -.13f, .09f - i * .062f, .3f, .052f, i == 5 ? 1 : 0);
        return;
    }
    if (menuPage == "settings") {
        const char* ids[] = {"tab_movement", "tab_hands", "tab_camera", "tab_voice", "tab_audio", "tab_performance"};
        const char* labels[] = {"Movement", "Hands", "Camera", "Voice", "Audio", "Performance"};
        for (int i = 0; i < 6; i++) add(ids[i], labels[i], -.15f + (i % 2) * .3f, .08f - (i / 2) * .075f, .28f, .062f);
        add("back", "Back", 0, -.17f, .2f, .05f, 1); return;
    }
    // settings pages: rows of label + control(s)
    float y = .135f; auto row = [&](const std::string& id, const std::string& value, bool stepper, bool tog = false) {
        if (stepper) { add(id + "-", "\xE2\x88\x92", .07f, y, .05f, .042f); add(id + "+", "+", .23f, y, .05f, .042f); add(id + "v", value, .15f, y, .1f, .042f); menuButtons.back().enabled = false; }
        else add(id, value, .15f, y, .21f, .042f, 0, tog);
        y -= .048f;
    };
    if (menuPage == "movement") {
        row("turnMode", set.turnMode ? "Smooth turn" : "Snap turn", false);
        row("snapAngle", Num(set.snapAngle, 0) + "\xC2\xB0", true); row("turnSpeed", Num(set.turnSpeed, 0) + "\xC2\xB0/s", true);
        row("moveSpeed", Num(set.moveSpeed, 1) + " m/s", true); row("moveDir", set.moveDir ? "Hand-relative" : "Head-relative", false);
        row("deadZone", Num(set.deadZone, 2), true); row("comfortVignette", OnOff(set.comfortVignette), false, set.comfortVignette);
        row("vignette", Num(set.vignette, 1), true); row("seated", OnOff(set.seated), false, set.seated);
        row("calibrate", "Calibrate height", false); row("leftHanded", OnOff(set.leftHanded), false, set.leftHanded);
    } else if (menuPage == "hands") {
        row("handSize", Num(set.handSize, 2) + "x", true);
        const char* tones[] = {"Light", "Medium", "Brown", "Dark"}; row("skinTone", tones[set.skinTone & 3], false);
        row("showPrompts", OnOff(set.showPrompts), false, set.showPrompts);
    } else if (menuPage == "camera") {
        row("fovPreset", "HFOV " + Num(kFovPresets[set.fovPreset], 0) + "\xC2\xB0", false);
        row("stabilize", OnOff(set.stabilize), false, set.stabilize);
        row("cameraMode", set.cameraMode ? "Video" : "Photo", false);
        row("recordMic", OnOff(set.recordMic), false, set.recordMic);
        row("recordQuality", set.recordQuality ? "1280x720 30fps" : "960x540 30fps", false);
    } else if (menuPage == "voice") {
        row("liveVoice", OnOff(set.liveVoice), false, set.liveVoice);
        row("micPerm", svc.speech && svc.speech->MicPermitted() ? "Mic allowed" : "Allow microphone", false);
        row("witKey", svc.speech && svc.speech->HasKey() ? "Wit.ai key loaded" : "Load Wit.ai key file", false);
        row("micTest", "Hold to test mic", false);
        row("subtitles", OnOff(set.subtitles), false, set.subtitles);
    } else if (menuPage == "audio") {
        row("volMaster", Num(set.volMaster * 100, 0) + "%", true); row("volNpc", Num(set.volNpc * 100, 0) + "%", true);
        row("volRain", Num(set.volRain * 100, 0) + "%", true); row("volSfx", Num(set.volSfx * 100, 0) + "%", true); row("volUi", Num(set.volUi * 100, 0) + "%", true);
    } else if (menuPage == "performance") {
        row("previewQuality", set.previewQuality ? "Viewfinder 30 fps" : "Viewfinder 18 fps", false);
        row("showFps", OnOff(set.showFps), false, set.showFps);
    }
    add("back", "Back", -.2f, -.215f, .16f, .045f, 1);
}

void Game::OnMenuButton(const std::string& id) {
    Ui("ui_click", .7f);
    auto step = [&](float& v, float d, float mn, float mx) { v = Clamp(v + d, mn, mx); };
    if (id == "confirm_yes") {
        std::string c = confirmId; confirmId.clear();
        if (c == "restart") { RestartEncounter(); CloseMenu(); return; }
        if (c == "title") { ReturnToTitle(); CloseMenu(); return; }
    } else if (id == "confirm_no") { confirmId.clear(); }
    else if (id == "resume") { CloseMenu(); return; }
    else if (id == "restart") {
        confirmId = "restart"; confirmText = cam.recording ? "Restart the encounter? Your recording will stop and be saved first." : "Restart the encounter? The shutter, Mags and Dale reset. Saved clips stay in your gallery.";
    } else if (id == "title") { confirmId = "title"; confirmText = cam.recording ? "Return to the title screen? Your recording will stop and be saved first." : "Return to the title screen?"; }
    else if (id == "recover") { RecoverEssential(cam.item, true); Toast("The camera is in front of you"); CloseMenu(); return; }
    else if (id == "recenter") { Recenter(); CloseMenu(); return; }
    else if (id == "settings") menuPage = "settings";
    else if (id.rfind("tab_", 0) == 0) menuPage = id.substr(4);
    else if (id == "back") menuPage = (menuPage == "settings") ? "main" : "settings";
    else if (id == "turnMode") set.turnMode = 1 - set.turnMode;
    else if (id == "snapAngle-") step(set.snapAngle, -15, 15, 90); else if (id == "snapAngle+") step(set.snapAngle, 15, 15, 90);
    else if (id == "turnSpeed-") step(set.turnSpeed, -20, 40, 240); else if (id == "turnSpeed+") step(set.turnSpeed, 20, 40, 240);
    else if (id == "moveSpeed-") step(set.moveSpeed, -.2f, .6f, 3.f); else if (id == "moveSpeed+") step(set.moveSpeed, .2f, .6f, 3.f);
    else if (id == "moveDir") set.moveDir = 1 - set.moveDir;
    else if (id == "deadZone-") step(set.deadZone, -.05f, .05f, .5f); else if (id == "deadZone+") step(set.deadZone, .05f, .05f, .5f);
    else if (id == "comfortVignette") set.comfortVignette = !set.comfortVignette;
    else if (id == "vignette-") step(set.vignette, -.1f, .1f, 1.f); else if (id == "vignette+") step(set.vignette, .1f, .1f, 1.f);
    else if (id == "seated") { set.seated = !set.seated; if (set.seated) set.seatedOffset = std::max(0.f, set.standingEye - in.head.p.y); else set.seatedOffset = 0; }
    else if (id == "calibrate") { if (set.seated) set.seatedOffset = std::max(0.f, set.standingEye - in.head.p.y); else set.standingEye = Clamp(in.head.p.y, 1.f, 2.1f); Toast(set.seated ? "Seated height set" : "Standing height set: " + Num(set.standingEye, 2) + " m"); }
    else if (id == "leftHanded") set.leftHanded = !set.leftHanded;
    else if (id == "handSize-") step(set.handSize, -.05f, .8f, 1.25f); else if (id == "handSize+") step(set.handSize, .05f, .8f, 1.25f);
    else if (id == "skinTone") { set.skinTone = (set.skinTone + 1) % 4; BuildHandMesh(); }
    else if (id == "showPrompts") set.showPrompts = !set.showPrompts;
    else if (id == "fovPreset") { set.fovPreset = (set.fovPreset + 1) % 3; cam.fovFlash = 1; }
    else if (id == "stabilize") set.stabilize = !set.stabilize;
    else if (id == "cameraMode") { if (!cam.recording) set.cameraMode = 1 - set.cameraMode; }
    else if (id == "recordMic") { set.recordMic = !set.recordMic; if (set.recordMic && svc.speech && !svc.speech->MicPermitted()) svc.speech->RequestMic(); }
    else if (id == "recordQuality") { if (!cam.recording) set.recordQuality = 1 - set.recordQuality; }
    else if (id == "liveVoice") set.liveVoice = !set.liveVoice;
    else if (id == "micPerm") { if (svc.speech) svc.speech->RequestMic(); }
    else if (id == "witKey") { if (svc.speech) svc.speech->PickKeyFile(); }
    else if (id == "subtitles") set.subtitles = !set.subtitles;
    else if (id == "volMaster-") step(set.volMaster, -.1f, 0, 1); else if (id == "volMaster+") step(set.volMaster, .1f, 0, 1);
    else if (id == "volNpc-") step(set.volNpc, -.1f, 0, 1); else if (id == "volNpc+") step(set.volNpc, .1f, 0, 1);
    else if (id == "volRain-") step(set.volRain, -.1f, 0, 1); else if (id == "volRain+") step(set.volRain, .1f, 0, 1);
    else if (id == "volSfx-") step(set.volSfx, -.1f, 0, 1); else if (id == "volSfx+") step(set.volSfx, .1f, 0, 1);
    else if (id == "volUi-") step(set.volUi, -.1f, 0, 1); else if (id == "volUi+") step(set.volUi, .1f, 0, 1);
    else if (id == "previewQuality") set.previewQuality = 1 - set.previewQuality;
    else if (id == "showFps") set.showFps = !set.showFps;
    // title screen
    else if (id == "start") { mission = MissionState::Intro; menuOpen = false; hintTimer = 0; Ui("rec_start", .4f); return; }
    else if (id == "quit") { if (svc.quit) svc.quit(); return; }
    set.Save();
    BuildMenuButtons();
}

void Game::UpdateMenu() {
    ButtonEdge static menuBtn; menuBtn.Set(in.menu);
    if (menuBtn.Down() && mission != MissionState::Title) { if (menuOpen) CloseMenu(); else OpenMenu(); }
    // title screen uses the same panel system
    if (mission == MissionState::Title) {
        if (menuButtons.empty() || menuPage != "title") {
            menuPage = "title"; menuButtons.clear();
            auto add = [&](const std::string& id, const std::string& l, float y, int st = 0) { UiButton b; b.id = id; b.label = l; b.x = 0; b.y = y; b.w = .3f; b.h = .06f; b.style = st; menuButtons.push_back(b); };
            add("start", "Start", -.03f); add("title_settings", "Settings", -.1f); add("quit", "Quit", -.17f, 1);
            menuPose = {{-0.25f, 1.42f, 2.5f}, {}};   // over the counter, between you and Mags
            Vec3 f = Normalize(Flat(menuPose.p - headWorld.p)); if (Length(f) > .1f) menuPose.q = Quat::AxisAngle({0, 1, 0}, std::atan2(-f.x, -f.z));
        }
        std::string pressed;
        if (PointerUi(menuButtons, menuPose, .62f, .5f, pressed) && !pressed.empty()) {
            if (pressed == "title_settings") { mission = MissionState::Intro; OpenMenu(); menuPage = "settings"; BuildMenuButtons(); Toast("Close the menu with the left menu button to start"); }
            else OnMenuButton(pressed);
        }
        return;
    }
    if (!menuOpen) return;
    // move the panel by grabbing its top bar
    for (int h = 0; h < 2; h++) {
        Vec3 l = menuPose.Inverse() * hands[h].trackedWorld.p;
        bool onBar = std::fabs(l.x) < .3f && l.y > .17f && l.y < .27f && std::fabs(l.z) < .12f;
        if (!grabbingMenu && onBar && hands[h].grip.Down()) { grabbingMenu = true; menuGrabHand = h; menuGrabOffset = hands[h].trackedWorld.Inverse() * menuPose; }
    }
    if (grabbingMenu) {
        if (!hands[menuGrabHand].grip.cur) grabbingMenu = false;
        else { Pose p = hands[menuGrabHand].trackedWorld * menuGrabOffset; menuPose.p = p.p; Vec3 f = Normalize(Flat(menuPose.p - headWorld.p)); menuPose.q = Quat::AxisAngle({0, 1, 0}, std::atan2(-f.x, -f.z)); }
    }
    std::string pressed;
    if (PointerUi(menuButtons, menuPose, .62f, .5f, pressed) && !pressed.empty()) OnMenuButton(pressed);
}

void Game::DrawMenu() {
    if (!menuOpen && mission != MissionState::Title) return;
    Pose p = menuPose;
    R->Panel({p.p + p.q * Vec3(0, 0, -.004f), p.q}, .64f, .52f, {.05f, .055f, .07f, .93f}, false, 0, .02f);
    R->Panel({p.p + p.q * Vec3(0, .22f, -.002f), p.q}, .64f, .05f, {.12f, .13f, .17f, .96f}, false, 0, .015f);
    auto txt = [&](const std::string& s, float x, float y, float sz, Color c = {1, 1, 1, 1}, int al = 0, float mw = 0) { R->Text(s, p * Pose{{x, y, .006f}, {}}, sz, c, al, mw); };
    if (mission == MissionState::Title) {
        txt("CHEET\xE2\x80\x99S DEMISE", 0, .19f, .052f, Hex(0xd8584f), 1);
        txt("A night shift at a camera repair shop.", 0, .1f, .018f, {.85f, .85f, .85f, 1}, 1);
        txt("Point and pull the trigger, or press buttons with your fingertip.", 0, -.23f, .0125f, {.6f, .65f, .7f, 1}, 1);
        return;
    }
    txt(menuPage == "main" ? "Paused" : (menuPage == "settings" ? "Settings" : "Settings \xE2\x80\xA2 " + menuPage), -.29f, .228f, .022f, {1, 1, 1, 1});
    txt("grab bar to move", .29f, .228f, .011f, {.55f, .6f, .65f, 1}, 2);
    if (!confirmId.empty()) { txt(confirmText, 0, .08f, .02f, {1, .9f, .75f, 1}, 1, .5f); return; }
    if (menuPage == "main") {
        txt("Objective", .05f, .13f, .016f, {.7f, .8f, .9f, 1}); txt(objective, .05f, .1f, .015f, {1, 1, 1, 1}, 0, .24f);
        std::string voice = svc.speech && set.liveVoice && svc.speech->Backend() != "none" && svc.speech->MicPermitted() ? "Live voice: " + svc.speech->Backend() : "Voice: pick lines (offline)";
        txt(voice, .05f, -.02f, .013f, {.75f, .9f, .75f, 1}, 0, .24f);
        bool r = !set.leftHanded;
        txt(std::string("Move: ") + (r ? "left" : "right") + " stick   Turn: " + (r ? "right" : "left") + " stick", .05f, -.08f, .012f, {.7f, .7f, .7f, 1}, 0, .25f);
        txt("Grab: grip   Use: trigger   Talk: hold A/X with an empty hand   Menu: left menu button", .05f, -.13f, .012f, {.7f, .7f, .7f, 1}, 0, .25f);
        int saved = 0; for (auto& c : cam.clips) if (c.saved) saved++;
        txt(std::to_string(saved) + " saved to Movies / Pictures \xE2\x80\xBA Cheets Demise", .05f, -.2f, .012f, {.9f, .85f, .6f, 1}, 0, .26f);
    } else if (menuPage != "settings") {
        // row labels for the settings pages
        std::vector<std::string> labels;
        if (menuPage == "movement") labels = {"Turning", "Snap angle", "Smooth turn speed", "Move speed", "Move direction", "Stick dead zone", "Comfort vignette", "Vignette strength", "Seated mode", "Height", "Left-handed"};
        if (menuPage == "hands") labels = {"Hand size", "Skin tone", "Button prompts"};
        if (menuPage == "camera") labels = {"Lens preset (HFOV)", "Stabilization", "Mode", "Record my microphone", "Video quality"};
        if (menuPage == "voice") labels = {"Talk to characters", "Microphone", "Online speech key", "Mic test", "Subtitles"};
        if (menuPage == "audio") labels = {"Master", "Character voices", "Rain", "Effects", "Menu sounds"};
        if (menuPage == "performance") labels = {"Viewfinder refresh", "FPS counter"};
        for (size_t i = 0; i < labels.size(); i++) txt(labels[i], -.29f, .128f - i * .048f, .016f, {.85f, .85f, .85f, 1});
        if (menuPage == "camera") {
            // live lens preview next to the lens settings
            R->Panel(p * Pose{{.15f, -.14f, .006f}, {}}, .2f, .1125f, {1, 1, 1, 1}, false, cam.recording ? cam.capture.color : cam.preview.color, .006f);
            txt("Lens preview", .05f, -.07f, .013f, {.7f, .8f, .9f, 1});
            txt("Saved to: Movies/Cheets Demise (video), Pictures/Cheets Demise (photos). FOV is horizontal.", -.29f, -.1f, .011f, {.65f, .65f, .65f, 1}, 0, .3f);
        }
        if (menuPage == "voice") {
            bool held = false; for (auto& b : menuButtons) if (b.id == "micTest" && b.hover > .5f && (in.hand[0].trigger > .5f || in.hand[1].trigger > .5f)) held = true;
            static bool testing = false;
            if (held && !testing && svc.speech) { svc.speech->Start(); testing = true; }
            if (!held && testing && svc.speech) { svc.speech->Cancel(); testing = false; }
            float lvl = svc.speech ? svc.speech->InputLevel() : 0;
            R->Panel(p * Pose{{.15f - .1f + lvl * .1f, -.07f, .007f}, {}}, std::max(.002f, lvl * .2f), .012f, {.4f, 1, .5f, 1}, false);
            R->Panel(p * Pose{{.15f, -.07f, .006f}, {}}, .2f, .016f, {.15f, .15f, .15f, 1}, false);
            std::string st = !svc.speech ? "Speech unavailable" : ("Service: " + svc.speech->Backend() + (svc.speech->MicPermitted() ? "" : "  (microphone not allowed)"));
            txt(st, -.29f, -.1f, .012f, {.75f, .9f, .75f, 1}, 0, .55f);
            txt("Without a microphone or network, hold A/X near a character to pick a line instead. Voices are pre-recorded, so replies always play.", -.29f, -.13f, .011f, {.65f, .65f, .65f, 1}, 0, .55f);
        }
        if (menuPage == "movement") txt("Head height now: " + Num(in.head.p.y, 2) + " m", -.29f, -.21f, .011f, {.6f, .6f, .6f, 1});
        if (menuPage == "performance") { txt("Frame: " + Num(frameMs, 1) + " ms (" + Num(fps, 0) + " fps)   CPU: " + Num(cpuMs, 1) + " ms", -.29f, .03f, .013f, {.8f, .8f, .8f, 1}); }
    }
}

void Game::DrawHud() {
    // lazy-follow anchor in front of the view
    Vec3 f = Normalize(Flat(headWorld.Fwd())); if (Length(f) < .1f) f = {0, 0, -1};
    Pose front{headWorld.p + f * 1.1f + Vec3(0, -.32f, 0), Quat::AxisAngle({0, 1, 0}, std::atan2(-f.x, -f.z))};
    if (toastTime > 0) {
        toastTime -= dt; float a = Saturate(toastTime * 2);
        float w = std::min(.9f, R->font.Width(toast, .028f) + .05f);
        R->Panel({front.p + front.q * Vec3(0, .012f, -.002f), front.q}, w, .05f, {0, 0, 0, .6f * a}, true, 0, .015f);
        R->Text(toast, front * Pose{{0, .02f, 0}, {}}, .028f, {1, 1, 1, a}, 1, .85f, true);
    }
    if (objectiveFlash > 0 && mission != MissionState::Title) {
        objectiveFlash -= dt; float a = Saturate(objectiveFlash);
        Pose op = front * Pose{{0, .42f, 0}, {}};
        R->Text("NEW OBJECTIVE", op, .022f, {.9f, .75f, .4f, a}, 1, 0, true);
        R->Text(objective, op * Pose{{0, -.035f, 0}, {}}, .03f, {1, 1, 1, a}, 1, .9f, true);
    }
    // wrist: objective + voice availability (glance at your left wrist)
    {
        Hand& h = hands[set.leftHanded ? 1 : 0];
        Pose wrist = h.world * Pose{{h.side == 0 ? .045f : -.045f, .07f, .06f}, Quat::AxisAngle({0, 1, 0}, h.side == 0 ? PI * .5f : -PI * .5f)};
        Vec3 toEye = Normalize(headWorld.p - wrist.p);
        if (Dot(toEye, wrist.q * Vec3(0, 0, 1)) > .55f && mission != MissionState::Title) {
            R->Panel(wrist, .13f, .07f, {0, 0, 0, .7f}, false, 0, .01f);
            R->Text(objective, wrist * Pose{{0, .022f, .002f}, {}}, .0085f, {1, 1, 1, 1}, 1, .12f);
            bool live = svc.speech && set.liveVoice && svc.speech->Backend() != "none" && svc.speech->MicPermitted();
            R->Text(live ? "\xE2\x80\xA2 Live voice on" : "\xE2\x80\xA2 Voice: pick lines", wrist * Pose{{0, -.024f, .002f}, {}}, .0075f, live ? Color{.5f, 1, .6f, 1} : Color{1, .8f, .5f, 1}, 1);
        }
    }
    // talking: who you're addressing, listening indicator with level meter, what was heard
    if (listening && addressee >= 0) {
        Npc& n = npcs[addressee]; Vec3 at = n.headPos + Vec3(0, .25f, 0); Vec3 to = Normalize(Flat(headWorld.p - at));
        Pose p{at, Quat::AxisAngle({0, 1, 0}, std::atan2(to.x, to.z))};
        float pulse = .6f + .4f * std::sin(time * 8.f);
        R->Panel(p, .3f, .07f, {0, 0, 0, .6f}, false, 0, .02f);
        R->Text("\xE2\x97\x8F Listening \xE2\x80\x94 talking to " + n.name, p * Pose{{0, .015f, .003f}, {}}, .02f, {1, .35f * pulse + .3f, .3f, 1}, 1);
        R->Panel(p * Pose{{-.12f + micLevel * .12f, -.018f, .004f}, {}}, std::max(.003f, micLevel * .24f), .01f, {.4f, 1, .5f, 1}, false);
    }
    if (heardTime > 0 && !heard.empty()) R->Text("You: \"" + heard + "\"", front * Pose{{0, .09f, 0}, {}}, .022f, {.8f, .9f, 1, Saturate(heardTime)}, 1, .8f, true);
    // choice panel (offline dialogue)
    if (choiceOpen && choiceNpc >= 0) {
        R->Panel({choicePose.p + choicePose.q * Vec3(0, 0, -.004f), choicePose.q}, .48f, .56f, {.04f, .05f, .06f, .9f}, false, 0, .02f);
        R->Text("Say to " + npcs[choiceNpc].name + ":", choicePose * Pose{{-.22f, .25f, .005f}, {}}, .018f, {.9f, .8f, .6f, 1});
    }
    // context button prompts beside the hands
    if (set.showPrompts && !menuOpen && mission != MissionState::Title) {
        for (int i = 0; i < 2; i++) {
            Hand& h = hands[i]; std::string a = i == 0 ? "X" : "A", b = i == 0 ? "Y" : "B"; std::string tip;
            if (h.heldItem >= 0 && !h.support) {
                Item& it = items[h.heldItem];
                if (it.kind == ItemKind::Camera) tip = std::string(set.cameraMode ? (cam.recording ? "Trigger: stop" : "Trigger: record") : "Trigger: photo") + "\n" + a + ": lens (" + std::to_string((int)kFovPresets[set.fovPreset]) + "\xC2\xB0)\n" + b + ": " + (set.cameraMode ? "photo mode" : "video mode");
                else if (it.kind == ItemKind::Sidearm || it.kind == ItemKind::Launcher) tip = "Trigger: fire  " + std::to_string(it.ammo) + "/" + std::to_string(it.maxAmmo) + "\n" + a + ": reload" + (it.kind == ItemKind::Launcher && it.heldBy[1] < 0 ? "\nOther hand: grab fore grip" : "");
                else if (it.kind == ItemKind::Flashlight) tip = std::string("Trigger: light ") + (it.lightOn ? "off" : "on");
            } else if (h.hoverItem >= 0) tip = "Grip: grab " + items[h.hoverItem].name + (items[h.hoverItem].grabs[h.hoverPoint].label.empty() ? "" : " (" + items[h.hoverItem].grabs[h.hoverPoint].label + ")");
            else if (h.hoverInteract >= 0) tip = "Grip: " + inter[h.hoverInteract].name;
            else if (h.heldItem < 0 && time < 600 && PickAddressee() >= 0) tip = "Hold " + a + ": talk";
            if (tip.empty()) continue;
            Pose hp{h.world.p + Vec3(0, .1f, 0), Quat::AxisAngle({0, 1, 0}, std::atan2(headWorld.p.x - h.world.p.x, headWorld.p.z - h.world.p.z))};
            R->Text(tip, hp, .013f, {1, 1, 1, .85f}, 1, .2f);
        }
    }
    if (set.showFps) R->Text(Num(fps, 0) + " fps  " + Num(frameMs, 1) + " ms", front * Pose{{.35f, .55f, 0}, {}}, .02f, {.6f, 1, .6f, 1}, 1, 0, true);
}
