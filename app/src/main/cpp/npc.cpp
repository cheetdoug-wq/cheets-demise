// NPCs: procedural characters (rigid-skinned), dialogue table, push-to-talk, grounded replies.
#include "gameclass.h"
#include <sstream>
#include <cctype>

namespace {
enum NB { NB_PELVIS = 0, NB_SPINE, NB_HEAD, NB_LUA, NB_LFA, NB_LHAND, NB_RUA, NB_RFA, NB_RHAND, NB_LTH, NB_LSH, NB_RTH, NB_RSH, NB_JAW, NB_RINDEX, NB_COUNT };
struct Body { float h, girth, shoulder; };
const Vec3 kLook[] = {{0, 1.6f, 0}};
Vec3 LookPoint(const std::string& n) {
    if (n == "courtyard") return {0, 1.2f, -6};
    if (n == "bay3") return {-1, 1.4f, -16};
    if (n == "booth") return {8, 1.5f, -7.5f};
    if (n == "shop") return {0.9f, 1.5f, 0.2f};
    if (n == "window") return {-1.5f, 1.6f, 0};
    if (n == "mat") return {-0.78f, 1.0f, 2.9f};
    return {0, 1.6f, 0};
}
std::string Lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool Has(const std::string& t, const char* w) {
    // whole-word-ish match
    size_t p = t.find(w); size_t n = strlen(w);
    while (p != std::string::npos) {
        bool l = p == 0 || !std::isalnum((unsigned char)t[p - 1]), r = p + n >= t.size() || !std::isalnum((unsigned char)t[p + n]);
        if (l && r) return true; p = t.find(w, p + 1);
    }
    return false;
}
}

static void BuildCharacter(Npc& n, bool guard) {
    MeshBuilder b; float s = guard ? 1.04f : 1.0f; float gir = guard ? 1.15f : 0.95f;
    Surf skin = S(0, M_SKIN, .6f); skin.c = n.skin; Surf shirt = S(0, M_FABRIC, .9f); shirt.c = n.shirt;
    Surf pants = S(0, M_FABRIC, .9f); pants.c = n.pants; Surf hair = S(0, M_HAIR, .7f); hair.c = n.hair;
    Surf boot = S(0x1a1817, M_RUBBER, .7f), belt = S(guard ? 0x111111 : 0x4a3220, M_PLAIN, .5f), patch = S(guard ? 0xc0a040 : 0xd8d0b8, M_FABRIC, .8f);
    Surf eyeW = S(0xe8e4dc, M_PLAIN, .3f), eyeD = S(0x201810, M_PLAIN, .2f), lip = S(0, M_SKIN, .5f); lip.c = Mix(n.skin, Hex(0x803a30), .35f);
    // pelvis (origin at hip centre, y up)
    b.bone = NB_PELVIS; b.RoundBox({0, 0, 0}, {.17f * gir, .1f, .11f * gir}, .05f, pants);
    b.RoundBox({0, .09f, 0}, {.175f * gir, .025f, .115f * gir}, .015f, belt);
    if (!guard) for (int i = 0; i < 4; i++) b.RoundBox({-.15f + i * .1f, .03f, -.12f * gir}, {.03f, .04f, .02f}, .008f, S(0x5a3a22, M_PLAIN, .6f)); // tool pouches
    // spine/torso (origin at waist, extends up ~0.52)
    b.bone = NB_SPINE; b.RoundBox({0, .26f * s, 0}, {.19f * gir, .25f * s, .12f * gir}, .08f, shirt);
    b.Sphere({0, .43f * s, -.02f}, .13f * gir, shirt, 8, {1.5f, .7f, 1.f});
    b.Box({guard ? -.1f : .09f, .38f * s, -.122f * gir}, {.04f, .025f, .004f}, patch);                    // stitched chest patch / name tag
    if (guard) b.Box({.1f, .36f * s, -.122f * gir}, {.05f, .05f, .004f}, S(0x1a2a44, M_FABRIC, .9f)); // breast pocket
    b.Cylinder({0, .5f * s, 0}, {0, .6f * s, 0}, .055f, .05f, skin, 10);                                    // neck
    b.Torus({0, .53f * s, 0}, {0, 1, 0}, .07f, .018f, shirt, 14, 5);                                        // collar
    // head (origin at neck top)
    b.bone = NB_HEAD;
    b.Sphere({0, .11f, 0}, .105f, skin, 12, {.9f, 1.12f, 1.f});
    b.Sphere({0, .085f, -.1f}, .022f, skin, 6, {.8f, 1.1f, 1.f});               // nose
    for (int e = -1; e <= 1; e += 2) { b.Sphere({e * .036f, .13f, -.086f}, .014f, eyeW, 6); b.Sphere({e * .036f, .13f, -.098f}, .007f, eyeD, 5);
        b.Box({e * .036f, .155f, -.094f}, {.02f, .004f, .006f}, hair, Quat::AxisAngle({0, 0, 1}, e * -.12f)); // brows
        b.Sphere({e * .1f, .11f, 0}, .022f, skin, 5, {.5f, 1.f, .8f}); }        // ears
    b.Box({0, .045f, -.094f}, {.024f, .005f, .01f}, lip);                        // upper lip
    if (guard) { b.Sphere({0, .2f, .01f}, .1f, hair, 10, {.95f, .55f, 1.f}); b.Box({0, .06f, -.1f}, {.03f, .009f, .008f}, hair); }   // short hair + moustache
    else { b.Sphere({0, .19f, .015f}, .108f, hair, 10, {.95f, .62f, 1.f}); b.Sphere({0, .14f, .11f}, .045f, hair, 8); }              // hair tied back in a bun
    b.bone = NB_JAW; b.Sphere({0, -.005f, -.05f}, .05f, skin, 8, {1.1f, .55f, .9f}); b.Box({0, .0f, -.092f}, {.022f, .004f, .009f}, lip);
    // arms: bones extend along -Y from the joint
    auto arm = [&](int ua, int fa, int hand, float side) {
        b.bone = (uint8_t)ua; b.Capsule({0, 0, 0}, {0, -.27f * s, 0}, .05f * gir, shirt, 10); b.Sphere({0, 0, 0}, .062f * gir, shirt, 8);
        b.bone = (uint8_t)fa;
        if (!guard) { b.Capsule({0, 0, 0}, {0, -.24f * s, 0}, .038f, skin, 10); b.Torus({0, -.03f, 0}, {0, 1, 0}, .045f, .016f, shirt, 12, 5); } // rolled sleeves
        else { b.Capsule({0, 0, 0}, {0, -.2f * s, 0}, .045f * gir, shirt, 10); b.Capsule({0, -.2f * s, 0}, {0, -.24f * s, 0}, .036f, skin, 8); }
        // hands sized against the body (palm ~ 0.1 m, fingers ~ 0.08 m)
        b.bone = (uint8_t)hand; b.RoundBox({0, -.05f, 0}, {.012f, .048f, .04f}, .011f, skin);
        for (int f = 0; f < 4; f++) { if (hand == NB_RHAND && f == 0) continue; float z = -.03f + f * .02f; b.Capsule({0, -.095f, z}, {.012f * side * 0, -.165f + f * .006f, z}, .0085f, skin, 6); }
        b.Capsule({side * .005f, -.04f, -.04f}, {side * .02f, -.1f, -.055f}, .01f, skin, 6);    // thumb
        if (hand == NB_LHAND) b.Capsule({0, -.095f, -.03f}, {0, -.165f, -.03f}, .0085f, skin, 6);
    };
    arm(NB_LUA, NB_LFA, NB_LHAND, -1); arm(NB_RUA, NB_RFA, NB_RHAND, 1);
    b.bone = NB_RINDEX; b.Capsule({0, 0, 0}, {0, -.075f, 0}, .0085f, skin, 6);
    // legs
    auto leg = [&](int th, int sh) {
        b.bone = (uint8_t)th; b.Capsule({0, 0, 0}, {0, -.44f * s, 0}, .075f * gir, pants, 10);
        b.bone = (uint8_t)sh; b.Capsule({0, 0, 0}, {0, -.4f * s, 0}, .058f * gir, pants, 10);
        b.RoundBox({0, -.45f * s, -.04f}, {.055f, .045f, .13f}, .03f, boot); b.Box({0, -.49f * s, -.04f}, {.058f, .008f, .135f}, S(0x0e0e0e, M_RUBBER, .9f));
    };
    leg(NB_LTH, NB_LSH); leg(NB_RTH, NB_RSH);
    n.mesh = std::make_shared<Mesh>(); n.mesh->Upload(b); n.boneCount = NB_COUNT;
}

void Game::BuildNpcs() {
    Npc m; m.id = "mechanic"; m.name = "Mags"; m.base = {{0.25f, 0, 3.85f}, {}}; m.yaw = 0;
    m.shirt = Hex(0x4f5a3a); m.pants = Hex(0x48532f); m.skin = Hex(0xb27a52); m.hair = Hex(0x1e1712);
    BuildCharacter(m, false); npcs.push_back(m);
    Npc g; g.id = "guard"; g.name = "Dale"; g.base = {{3.f, 0, -5.f}, {}}; g.patrol = true;
    g.shirt = Hex(0x26344f); g.pants = Hex(0x3a3c40); g.skin = Hex(0xd6a888); g.hair = Hex(0x8c8a86);
    g.route = {{7.0f, 0, -5.4f}, {2.5f, 0, -6.5f}, {-1.f, 0, -12.6f}, {4.f, 0, -12.f}, {7.8f, 0, -7.6f}};
    BuildCharacter(g, true); npcs.push_back(g);
    LoadDialogue();
}

void Game::LoadDialogue() {
    std::vector<uint8_t> d; if (!Platform::LoadAsset("data/dialogue.txt", d)) { LOGE("dialogue missing"); return; }
    std::istringstream ss(std::string(d.begin(), d.end())); std::string line;
    auto split = [](const std::string& s, char c) { std::vector<std::string> o; std::string cur; for (char x : s) { if (x == c) { o.push_back(cur); cur.clear(); } else cur += x; } o.push_back(cur); return o; };
    auto trim = [](std::string s) { while (!s.empty() && std::isspace((unsigned char)s.back())) s.pop_back(); size_t i = 0; while (i < s.size() && std::isspace((unsigned char)s[i])) i++; return s.substr(i); };
    while (std::getline(ss, line)) {
        if (line.empty() || line[0] == '#') continue;
        auto p = split(line, '|'); if (p.size() < 6) continue;
        DialogueLine l; l.id = trim(p[0]); l.speaker = trim(p[1]); l.intent = trim(p[2]); l.text = trim(p[5]);
        for (auto& c : split(trim(p[3]), ',')) if (trim(c) != "-" && !trim(c).empty()) l.cond.push_back(trim(c));
        for (auto& a : split(trim(p[4]), ',')) if (trim(a) != "-" && !trim(a).empty()) l.actions.push_back(trim(a));
        lines.push_back(l);
    }
    LOGI("dialogue: %d lines", (int)lines.size());
}

std::string Game::Classify(const std::string& raw, int npc) const {
    std::string t = Lower(raw); (void)npc;
    struct R { const char* intent; std::vector<const char*> words; float w; };
    static const std::vector<R> rules = {
        {"where_guard", {"guard", "dale", "security"}, 2.f}, {"where_mechanic", {"mags", "mechanic", "repair shop"}, 1.8f},
        {"show_footage", {"footage", "got it", "filmed", "recorded", "look at this", "check this", "watch this", "clip", "video", "see this", "caught it", "i got"}, 2.2f},
        {"radio", {"radio", "wrong with", "broken"}, 1.6f}, {"robot", {"robot", "machine", "moving", "what is it", "what's in there", "creature", "thing"}, 1.4f},
        {"schedule", {"when", "schedule", "how often", "what time", "cycle", "next"}, 1.3f},
        {"where_bay3", {"where", "bay", "three", "3", "shutter", "which way", "how do i get", "direction", "find it"}, 1.f},
        {"job", {"job", "task", "what do you need", "what should i", "what do i do", "help you", "work", "want me", "mission", "need"}, 1.5f},
        {"camera", {"camera", "how do i record", "record", "button", "lens", "zoom"}, 1.1f},
        {"who", {"who are you", "your name", "who is this", "name"}, 1.6f}, {"weather", {"rain", "weather", "power", "outage", "lights"}, 1.2f},
        {"door", {"door", "latch"}, 1.3f}, {"thanks", {"thanks", "thank you", "cheers", "appreciate"}, 1.5f},
        {"bye", {"bye", "see you", "later", "goodbye"}, 1.5f}, {"greet", {"hi", "hello", "hey", "evening", "good night", "howdy"}, .9f},
    };
    std::string best = "unknown"; float bs = 0;
    for (auto& r : rules) {
        float sc = 0; for (auto* w : r.words) if (Has(t, w)) sc += r.w;
        if (std::string(r.intent) == "where_guard" || std::string(r.intent) == "where_mechanic") if (sc > 0 && !(Has(t, "where") || Has(t, "find") || Has(t, "seen"))) sc *= .5f;
        if (sc > bs) { bs = sc; best = r.intent; }
    }
    if (best == "where_bay3" && !Has(t, "where") && !Has(t, "bay") && !Has(t, "which way") && !Has(t, "find")) best = Has(t, "shutter") ? "schedule" : best;
    return bs > 0 ? best : "unknown";
}

bool Game::Cond(int ni, const std::string& c0) const {
    bool neg = !c0.empty() && c0[0] == '!'; std::string c = neg ? c0.substr(1) : c0; bool v = false;
    const Npc& n = npcs[ni];
    const ClipRecord* best = nullptr;
    for (auto& cr : cam.clips) if (!cr.photo && cr.verdict != ClipVerdict::None) { if (!best || cr.verdict == ClipVerdict::Good) best = &cr; }
    if (c == "talked") v = n.talked;
    else if (c == "holding_camera") v = (hands[0].heldItem == cam.item && !hands[0].support) || (hands[1].heldItem == cam.item && !hands[1].support);
    else if (c == "shutter_opened") v = shutterOpenedOnce;
    else if (c == "captured") v = mission >= MissionState::Captured;
    else if (c == "pestered") v = n.talks >= 4 && time - n.lastTalk < 60;
    else if (c == "has_clip") v = best != nullptr;
    else if (c == "clip_good") v = best && best->verdict == ClipVerdict::Good;
    else if (c == "clip_shoes") v = best && best->verdict == ClipVerdict::Shoes;
    else if (c == "clip_ceiling") v = best && best->verdict == ClipVerdict::Ceiling;
    else if (c == "clip_far") v = best && best->verdict == ClipVerdict::Far;
    else if (c == "clip_missed") v = best && best->verdict == ClipVerdict::Missed;
    return neg ? !v : v;
}

void Game::Respond(int ni, const std::string& intent, bool fromSpeech) {
    Npc& n = npcs[ni]; (void)fromSpeech;
    const DialogueLine* pick = nullptr;
    for (auto& l : lines) {
        if (l.speaker != n.id || l.intent != intent) continue;
        bool ok = true; for (auto& c : l.cond) if (!Cond(ni, c)) { ok = false; break; }
        if (ok) { pick = &l; break; }
    }
    if (!pick && intent.rfind("ev_", 0) != 0) return Respond(ni, "unknown", fromSpeech);
    if (!pick) return;
    if (intent == "where_bay3" || intent == "job") talkedWhere = true;
    if (intent == "show_footage" && Cond(ni, "clip_good") && n.id == "mechanic" && mission < MissionState::Returned) { mission = MissionState::Returned; footageAcknowledged = true; }
    SayLine(ni, *pick);
}

void Game::SayLine(int ni, const DialogueLine& l) {
    Npc& n = npcs[ni];
    if (n.voice) mix->Stop(n.voice, .08f);
    PlayParams p; p.pos = n.headPos + Vec3(0, -.06f, 0); p.bus = B_NPC; p.gain = 1.f; p.minDist = 1.f; p.maxDist = 22;
    n.voice = mix->Play("voice/" + l.id, p);
    n.speakingLine = l.id; n.subtitle = n.name + ": " + l.text; n.speakStart = time;
    const Sound* snd = mix->bank.Get("voice/" + l.id);
    n.subtitleTime = (snd ? snd->Duration() : 2.5f) + 1.2f;
    if (l.intent.rfind("ev_", 0) != 0) { n.talked = true; n.talks = (time - n.lastTalk < 60) ? n.talks + 1 : 1; n.lastTalk = time; }
    for (auto& a : l.actions) NpcAction(ni, a);
    if (n.patrol) n.interruptTimer = std::max(n.interruptTimer, n.subtitleTime + 4.f);
}

void Game::NpcAction(int ni, const std::string& a) {
    Npc& n = npcs[ni];
    if (a == "look_player") { n.lookTarget = headWorld.p; n.hasLook = true; n.lookTimer = 4; n.workBlend = 0; }
    else if (a.rfind("look_", 0) == 0) { n.lookTarget = LookPoint(a.substr(5)); n.hasLook = true; n.lookTimer = 3.5f; }
    else if (a == "glance_window") { n.lookTarget = LookPoint("window"); n.hasLook = true; n.lookTimer = 1.8f; }
    else if (a.rfind("point_", 0) == 0) { n.pointTarget = LookPoint(a.substr(6)); n.pointTimer = 2.8f; n.lookTarget = n.pointTarget; n.hasLook = true; n.lookTimer = 3.f; }
    else if (a == "resume_work") { n.workBlend = 1; n.hasLook = false; }
    else if (a == "step_back") { n.stepBack = .5f; }
}

int Game::PickAddressee() const {
    int best = -1; float bs = 1e9f; Vec3 f = headWorld.Fwd();
    for (size_t i = 0; i < npcs.size(); i++) {
        Vec3 d = npcs[i].headPos - headWorld.p; float dist = Length(d);
        if (dist > 7.f) continue;
        if (Occluded(headWorld.p, npcs[i].headPos) && dist > 2.f) continue;   // through walls only when very close
        float c = Dot(Normalize(d), f);
        if (c < 0.3f && dist > 2.2f) continue;
        float score = dist * (1.6f - c);
        if (score < bs) { bs = score; best = (int)i; }
    }
    return best;
}

void Game::OpenChoices(int ni) {
    choiceOpen = true; choiceNpc = ni; choiceButtons.clear();
    struct C { const char* label; const char* intent; };
    std::vector<C> opts = {{"Where do I go?", "where_bay3"}, {"What's the job?", "job"}, {"What's wrong with the radio?", "radio"},
                           {ni == 0 ? "Where's the guard?" : "Where's Mags?", ni == 0 ? "where_guard" : "where_mechanic"},
                           {"When does the shutter open?", "schedule"}, {"Look at this footage.", "show_footage"}, {"What's in there?", "robot"}, {"Who are you?", "who"}, {"Thanks. Bye.", "bye"}};
    float y = .19f;
    for (auto& o : opts) { UiButton b; b.id = o.intent; b.label = o.label; b.x = 0; b.y = y; b.w = .42f; b.h = .045f; choiceButtons.push_back(b); y -= .052f; }
    UiButton c; c.id = "close"; c.label = "Close"; c.x = 0; c.y = y - .01f; c.w = .2f; c.h = .045f; c.style = 1; choiceButtons.push_back(c);
    // panel floats between the player and the NPC, at chest height
    Vec3 to = Normalize(Flat(npcs[ni].headPos - headWorld.p));
    choicePose.p = headWorld.p + to * .55f + Vec3(0, -.2f, 0);
    choicePose.q = LookRotation(-to) ;
    choicePose.q = Quat::AxisAngle({0, 1, 0}, std::atan2(to.x, to.z));
}

void Game::UpdateTalk() {
    // push-to-talk: A/X on an empty hand (or left stick click when both hands are busy)
    int ptt = -1;
    for (int i = 0; i < 2; i++) { int h = set.leftHanded ? 1 - i : i; bool empty = hands[h].heldItem < 0 || hands[h].support; if (empty && in.hand[h].primary) ptt = h; }
    bool busy = hands[0].heldItem >= 0 && hands[1].heldItem >= 0;
    if (ptt < 0 && busy && in.hand[0].stickClick) ptt = 0;
    bool down = ptt >= 0 && !menuOpen;
    static bool wasDown = false;
    if (down && !wasDown) {
        // interrupt anyone talking (also stops their voice reaching the microphone)
        for (size_t i = 0; i < npcs.size(); i++) if (npcs[i].voice && mix->Playing(npcs[i].voice) && time - npcs[i].speakStart > .6) {
            mix->Stop(npcs[i].voice, .12f); npcs[i].voice = 0; npcs[i].subtitleTime = 0.6f;
        }
        addressee = PickAddressee(); pttHand = ptt;
        if (addressee < 0) Toast("Nobody is close enough to hear you.", 2.5f);
        else {
            bool live = set.liveVoice && svc.speech && svc.speech->Backend() != "none" && svc.speech->MicPermitted();
            if (live) { svc.speech->Start(); listening = true; listenTime = 0; heard.clear(); Ui("ui_hover", .5f); }
            else { if (set.liveVoice && svc.speech && !svc.speech->MicPermitted()) svc.speech->RequestMic(); OpenChoices(addressee); }
        }
    }
    if (!down && wasDown && listening) { svc.speech->Stop(); listening = false; }
    wasDown = down;
    if (listening) { listenTime += dt; micLevel = svc.speech->InputLevel(); if (listenTime > 12) { svc.speech->Stop(); listening = false; } }
    // speech results
    SpeechEvent e;
    while (svc.speech && svc.speech->Poll(e)) {
        if (e.kind == SpeechEvent::Partial) { heard = e.text; heardTime = 2; }
        else if (e.kind == SpeechEvent::Final) {
            heard = e.text; heardTime = 3;
            if (addressee >= 0) {
                // a quiet voice does not carry: whispering to the guard won't reach the mechanic
                float dist = Length(npcs[addressee].headPos - headWorld.p);
                if (dist > 7.5f) Toast("They're too far away to hear you.");
                else Respond(addressee, Classify(e.text, addressee));
            }
        } else if (e.kind == SpeechEvent::Error || e.kind == SpeechEvent::NoMatch) {
            heard = e.kind == SpeechEvent::NoMatch ? "(didn't catch that)" : "(voice service unavailable: " + e.text + ")"; heardTime = 3;
            if (addressee >= 0) { Respond(addressee, e.kind == SpeechEvent::NoMatch ? "unknown" : "ev_network"); if (e.kind == SpeechEvent::Error) OpenChoices(addressee); }
        }
    }
    if (heardTime > 0) heardTime -= dt;
    // offline line picker
    if (choiceOpen) {
        if (choiceNpc < 0 || Length(npcs[choiceNpc].headPos - headWorld.p) > 8.f) choiceOpen = false;
        std::string pressed;
        if (PointerUi(choiceButtons, choicePose, .48f, .56f, pressed) && !pressed.empty()) {
            Ui("ui_click", .6f);
            if (pressed == "close") choiceOpen = false; else { Respond(choiceNpc, pressed, false); choiceOpen = false; }
        }
    }
}

// two-bone IK helper: returns elbow position
static Vec3 SolveIK(const Vec3& s, const Vec3& t, float a, float b, const Vec3& pole) {
    Vec3 d = t - s; float L = Clamp(Length(d), 0.05f, a + b - 0.001f); Vec3 dn = Normalize(d);
    float x = (a * a - b * b + L * L) / (2 * L); float h = std::sqrt(std::max(0.f, a * a - x * x));
    Vec3 pn = Normalize(pole - dn * Dot(pole, dn)); return s + dn * x + pn * h;
}
static Mat4 Seg(const Vec3& from, const Vec3& to, const Vec3& fwdHint) {  // bone extends along -Y from 'from' toward 'to'
    Vec3 down = Normalize(to - from); Vec3 f = Normalize(fwdHint - down * Dot(fwdHint, down));
    Quat q = LookRotation(f, -down);
    return Mat4::FromPose({from, q});
}

void Game::UpdateNpcs() {
    for (size_t i = 0; i < npcs.size(); i++) {
        Npc& n = npcs[i];
        float s = n.id == "guard" ? 1.04f : 1.f;
        // ---- patrol (guard)
        bool talking = n.voice && mix->Playing(n.voice);
        if (n.interruptTimer > 0) n.interruptTimer -= dt;
        Vec3 pos = n.base.p; n.walkSpeed = 0;
        if (n.patrol && n.interruptTimer <= 0 && !talking) {
            Vec3 tgt = n.route[n.routeIdx]; Vec3 d = Flat(tgt - pos); float dist = Length(d);
            if (n.pause > 0) n.pause -= dt;
            else if (dist < 0.1f) { n.routeIdx = (n.routeIdx + 1) % n.route.size(); n.pause = 3.5f; }
            else { Vec3 dir = d / dist; float sp = 1.05f; pos = pos + dir * std::min(dist, sp * dt); n.walkSpeed = sp;
                   float ty = std::atan2(-dir.x, -dir.z); float dy = ty - n.yaw; while (dy > PI) dy -= 2 * PI; while (dy < -PI) dy += 2 * PI; n.yaw += dy * Damp(5, dt); }
        } else if (n.patrol && (talking || n.interruptTimer > 0)) {
            Vec3 d = Flat(headWorld.p - pos); if (Length(d) > .1f) { float ty = std::atan2(-d.x, -d.z); float dy = ty - n.yaw; while (dy > PI) dy -= 2 * PI; while (dy < -PI) dy += 2 * PI; n.yaw += dy * Damp(3, dt); }
        }
        n.walkPhase += n.walkSpeed * dt * 2.6f;
        // step away from something dropped nearby
        if (n.stepBack > 0) { n.stepBack -= dt; Vec3 away = Normalize(Flat(n.base.p - headWorld.p)); pos = pos + away * (dt * .6f); }
        n.base.p = pos; n.base.q = Quat::AxisAngle({0, 1, 0}, n.yaw);
        // ---- look / point timers
        if (n.lookTimer > 0) n.lookTimer -= dt; else if (n.hasLook && !talking) { n.hasLook = false; if (n.id == "mechanic") n.workBlend = 1; }
        if (n.pointTimer > 0) n.pointTimer -= dt;
        n.pointBlend = Lerp(n.pointBlend, n.pointTimer > 0 ? 1.f : 0.f, Damp(6, dt));
        float wb = n.id == "mechanic" && !n.hasLook ? 1.f : 0.f; n.workBlend = Lerp(n.workBlend, wb, Damp(3, dt));
        // idle attention: glance at the player when they come close
        Vec3 lookAt = n.hasLook ? n.lookTarget : (Length(headWorld.p - n.headPos) < 2.2f || talking ? headWorld.p : n.base.p + n.base.q * Vec3(0, 1.45f, -2.f) + Vec3(0, n.workBlend > .5f ? -.6f : 0, 0));
        // ---- skeleton
        Pose root = n.base; float breathe = std::sin(time * 1.6f + i) * .006f;
        float bob = n.walkSpeed > 0 ? std::fabs(std::sin(n.walkPhase)) * .03f : 0;
        Vec3 hip = root * Vec3(0, .95f * s + bob, 0);
        Quat spineQ = root.q * Quat::AxisAngle({1, 0, 0}, -n.workBlend * .18f);
        Mat4 B[NB_COUNT];
        B[NB_PELVIS] = Mat4::FromPose({hip, root.q});
        Pose spine{hip + root.q * Vec3(0, .06f, 0), spineQ};
        B[NB_SPINE] = Mat4::FromPose({spine.p, spine.q}) * Mat4::FromPose({{0, breathe, 0}, {}}, {1 + breathe, 1, 1 + breathe});
        Vec3 neck = spine * Vec3(0, .6f * s, 0);
        // head look with limits (yaw 70, pitch 40), smoothed
        Vec3 ld = lookAt - neck; Vec3 lloc = spineQ.Conj() * ld;
        float ty = Clamp(std::atan2(-lloc.x, -lloc.z), -1.2f, 1.2f), tp = Clamp(std::atan2(lloc.y, std::sqrt(lloc.x * lloc.x + lloc.z * lloc.z)), -.7f, .6f);
        n.headYaw = Lerp(n.headYaw, ty, Damp(6, dt)); n.headPitch = Lerp(n.headPitch, tp, Damp(6, dt));
        Quat hq = spineQ * Quat::AxisAngle({0, 1, 0}, n.headYaw) * Quat::AxisAngle({1, 0, 0}, n.headPitch);
        B[NB_HEAD] = Mat4::FromPose({neck, hq});
        n.headPos = neck + hq * Vec3(0, .12f, 0);
        // lip flap from the voice level
        float lvl = talking ? mix->Level(n.voice) : 0; n.mouth = Lerp(n.mouth, Clamp(lvl * 6.f, 0, 1), Damp(20, dt));
        B[NB_JAW] = Mat4::FromPose({neck + hq * Vec3(0, .06f, -.01f), hq * Quat::AxisAngle({1, 0, 0}, n.mouth * .22f)});
        // arms
        for (int side = -1; side <= 1; side += 2) {
            Vec3 sh = spine * Vec3(side * .2f * (n.id == "guard" ? 1.1f : 1.f), .5f * s, 0);
            float ua = .29f * s, fa = .26f * s;
            Vec3 rest = sh + root.q * Vec3(side * .06f, -(ua + fa) * .97f, -.02f + (n.walkSpeed > 0 ? std::sin(n.walkPhase + (side > 0 ? 0 : PI)) * .12f : 0));
            // working on the radio on the counter (mechanic)
            Vec3 work = root * Vec3(side * .14f + std::sin(time * 2.1f + side) * .03f, 1.03f, -.62f + std::cos(time * 1.7f) * .02f);
            Vec3 tgt = Lerp(rest, work, n.workBlend);
            if (side > 0 && n.pointBlend > .01f) { Vec3 pd = Normalize(n.pointTarget - sh); tgt = Lerp(tgt, sh + pd * (ua + fa) * .98f, n.pointBlend); }
            Vec3 pole = root.q * Vec3(side * .4f, -.3f, .6f);
            Vec3 el = SolveIK(sh, tgt, ua, fa, pole);
            Vec3 fwd = root.q * Vec3(0, 0, -1);
            B[side < 0 ? NB_LUA : NB_RUA] = Seg(sh, el, fwd);
            B[side < 0 ? NB_LFA : NB_RFA] = Seg(el, tgt, fwd);
            Vec3 handDir = Normalize(tgt - el);
            B[side < 0 ? NB_LHAND : NB_RHAND] = Seg(tgt, tgt + handDir * .1f, root.q * Vec3(-side * 1.f, 0, 0));
            if (side > 0) { // index finger: extended when pointing, curled otherwise
                Pose hp{tgt, LookRotation(root.q * Vec3(-1, 0, 0), -handDir)};
                Vec3 base = tgt + handDir * .095f + (hp.q * Vec3(0, 0, -.03f)) * 0.f;
                Vec3 dir = Normalize(Lerp(Normalize(handDir + root.q * Vec3(-.3f, 0, 0) * .0f - (hp.q * Vec3(0, 0, 1)) * .9f), handDir, n.pointBlend));
                B[NB_RINDEX] = Seg(base + (hp.q * Vec3(0, 0, -.03f)) * 0.f, base + dir * .08f, root.q * Vec3(-1, 0, 0));
            }
        }
        // legs: simple walk cycle or standing
        for (int side = -1; side <= 1; side += 2) {
            Vec3 h = hip + root.q * Vec3(side * .1f, -.05f, 0);
            float ph = n.walkPhase + (side > 0 ? 0 : PI); float swing = n.walkSpeed > 0 ? std::sin(ph) * .28f : 0;
            float lift = n.walkSpeed > 0 ? std::max(0.f, std::cos(ph)) * .08f : 0;
            Vec3 foot = root * Vec3(side * .11f, .05f + lift, -swing * .9f);
            Vec3 knee = SolveIK(h, foot + Vec3(0, .02f, 0), .44f * s, .45f * s, root.q * Vec3(0, .2f, -1.f));
            Vec3 fwd = root.q * Vec3(0, 0, -1);
            B[side < 0 ? NB_LTH : NB_RTH] = Seg(h, knee, fwd);
            B[side < 0 ? NB_LSH : NB_RSH] = Seg(knee, foot, fwd);
        }
        for (int k = 0; k < NB_COUNT; k++) n.bones[k] = B[k];
        // the voice follows the mouth
        if (n.voice) mix->SetPos(n.voice, n.headPos);
        if (n.subtitleTime > 0) n.subtitleTime -= dt;
        if (!talking && n.voice) n.voice = 0;
        // occlusion of the voice (walls between you and the speaker)
        if (n.voice) mix->SetOcclusion(n.voice, Occluded(headWorld.p, n.headPos) ? .6f : 0.f);
    }
}

void Game::DrawNpcs() {
    for (auto& n : npcs) {
        DrawItem d; d.mesh = n.mesh.get(); d.model = Mat4::Identity(); d.bones = n.bones; d.boneCount = n.boneCount;
        d.ambient = SampleLight(n.base.p + Vec3(0, 1.4f, 0)) + Vec3(.03f, .03f, .035f); R->Add(d);
        if (set.subtitles && n.subtitleTime > 0 && !n.subtitle.empty()) {
            Vec3 at = n.headPos + Vec3(0, .32f, 0); Vec3 to = Normalize(Flat(headWorld.p - at));
            float dist = Length(headWorld.p - at); float sz = Clamp(dist * .022f, .02f, .09f);
            Pose p{at, Quat::AxisAngle({0, 1, 0}, std::atan2(to.x, to.z))};
            float w = std::min(R->font.Width(n.subtitle, sz), sz * 22.f);
            int nl = (int)WrapText(R->font, n.subtitle, sz, sz * 22.f).size();
            R->Panel({p.p + Vec3(0, -sz * .55f * nl + sz * .4f, 0) + p.q * Vec3(0, 0, -.005f), p.q}, w + sz, sz * 1.25f * nl + sz * .5f, {0, 0, 0, .55f}, false, 0, sz * .3f);
            Pose tp = p; tp.p = p.p + p.q * Vec3(0, sz * .45f, 0);
            R->Text(n.subtitle, tp, sz, n.id == "mechanic" ? Color{1, .9f, .75f, 1} : Color{.8f, .9f, 1, 1}, 1, sz * 22.f);
        }
    }
}
