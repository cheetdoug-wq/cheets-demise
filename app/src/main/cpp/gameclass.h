// Cheet's Demise — the Game object. Implementation is split across world.cpp, hands.cpp, items.cpp,
// camcorder.cpp, npc.cpp, sandbox.cpp, ui.cpp and game.cpp.
#pragma once
#include "game.h"

struct StaticLight { Vec3 pos; Color col; float range; Vec3 dir{0, -1, 0}; float cosOuter = -2; };
struct Occluder { Vec3 mn, mx; };
struct Zone { Vec3 mn, mx; int id; };   // 0 shop, 1 courtyard, 2 bay three, 3 booth, 4 walkway

struct Services {
    IMediaSaver* media = nullptr; IRecorderFactory* recorders = nullptr; ISpeech* speech = nullptr;
    std::function<void(int hand, float amp, float dur)> haptic;
    std::function<void()> requestRecenter; std::function<void()> quit;
};

class Game {
public:
    Renderer* R = nullptr; Mixer* mix = nullptr; Services svc; Physics phys; Settings set;
    double time = 0; float dt = 1 / 72.f; FrameInput in; int frame = 0;
    // ---- player rig
    Pose rig;                    // tracking -> world
    Vec3 bodyPos;                // capsule feet in world
    float smoothFeetY = 0, lastHeadTrackY = 1.6f, vignetteAmt = 0; bool grounded = true;
    Vec3 prevHeadTrack; bool prevHeadValid = false; float snapCooldown = 0; Pose headWorld;
    float stepAccum = 0; int zone = 0, prevZone = 0; bool inputPaused = false; float headInWall = 0;
    Hand hands[2];
    // ---- world
    std::vector<MeshPtr> staticMeshes; std::vector<MeshPtr> glassMeshes;
    std::vector<StaticLight> staticLights; std::vector<Occluder> occluders; std::vector<Zone> zones;
    std::vector<Item> items; std::vector<Interact> inter; std::vector<Npc> npcs; Robot robot;
    std::vector<Target> targets; std::vector<Projectile> projectiles; std::vector<Particle> particles;
    MeshPtr handMesh, bootMesh, shutterMesh, signMesh, doorMesh, drawerMesh, switchMesh, buttonMesh, plateMesh, dummyMesh, shardMesh, projMesh, flashMesh;
    MeshPtr camScreenMesh;
    Camcorder cam;
    // ambience
    VoiceId rainGlass = 0, rainMetal = 0, rainOut = 0, hum = 0, neon = 0, radioV = 0, motorV = 0;
    // ---- shutter / mission
    MissionState mission = MissionState::Title; float shutterH = 0.45f, shutterTarget = 0.45f; float shutterWarn = -1, shutterTimer = 0, nextShutter = 1e9f;
    bool shutterOpenedOnce = false, shutterLifting = false; int shutterCycles = 0; double lastReturnCheck = 0; bool footageAcknowledged = false; int reviewedClip = -1;
    std::string objective; float objectiveFlash = 0; float hintTimer = 0; bool talkedWhere = false;
    // ---- dialogue
    std::vector<DialogueLine> lines; int addressee = -1; bool listening = false; float listenTime = 0; std::string heard; float heardTime = 0;
    bool choiceOpen = false; int choiceNpc = -1; std::vector<UiButton> choiceButtons; Pose choicePose; std::string speechBackend;
    float micLevel = 0; float pttHeld = 0; int pttHand = -1;
    // ---- menu
    bool menuOpen = false; Pose menuPose; std::string menuPage = "main"; std::vector<UiButton> menuButtons;
    std::string confirmId, confirmText; bool grabbingMenu = false; int menuGrabHand = -1; Pose menuGrabOffset;
    int focusHand = 1; std::string toast; float toastTime = 0; float fps = 72, frameMs = 0;
    float cpuMs = 0;
    // impacts
    std::map<uint64_t, double> impactCooldown;
    Vec4 indoorBoxes[8];
    // work posted from background threads (media callbacks) to the game thread
    std::mutex postMtx; std::vector<std::function<void()>> posted;
    void Post(std::function<void()> f) { std::lock_guard<std::mutex> l(postMtx); posted.push_back(std::move(f)); }
    void RunPosted() { std::vector<std::function<void()>> v; { std::lock_guard<std::mutex> l(postMtx); v.swap(posted); } for (auto& f : v) f(); }
    MeshPtr camBody, camLens, camButton, camLed, camStrap;

    // lifecycle
    void Init(Renderer* r, Mixer* m, const Services& s);
    void Update(const FrameInput& fi);
    void BuildDrawList();                         // fills R with world draws (before Render)
    void RenderCameraIfDue(bool force = false);   // offscreen camera render (call with GL ready)
    void SetEyeView(View& v, const Pose eyesTrack[2], const Mat4 proj[2]);
    void OnPause(); void OnResume();

    // world.cpp
    void BuildWorld();
    void BakeLighting(MeshBuilder& b);
    Vec3 SampleLight(const Vec3& p) const;        // light probe for dynamic objects
    bool Occluded(const Vec3& a, const Vec3& b) const;
    int ZoneAt(const Vec3& p) const;
    void AddStatic(MeshBuilder& b, bool glass = false);
    void UpdateAmbience();
    // hands.cpp
    void BuildHandMesh();
    void UpdateHands();
    void HandFK(Hand& h, const Pose& frame, const HandShape& s);
    HandShape InputShape(const Hand& h, const HandInput& hi) const;
    HandShape GripShape(GripPoseId id, float squeeze, float trigger, bool thumbTouch) const;
    HandShape ContactAdjust(const Hand& h, const Item& it, const GrabPoint& gp, const HandShape& s);
    Vec3 FingerTip(const Pose& frame, const HandShape& s, int finger, Pose* jointOut = nullptr) const;
    void Haptic(int hand, float amp, float dur) { if (svc.haptic && hand >= 0) svc.haptic(hand, amp, dur); }
    // items.cpp
    void BuildItems();
    int AddItem(Item it, const Pose& p);
    void UpdateItems();
    void TryGrab(int h); void Release(int h, bool throwIt = true);
    Pose GrabPoseWorld(const Item& it, const GrabPoint& gp, int side) const;
    static Pose Mirror(const Pose& p) { return {{-p.p.x, p.p.y, p.p.z}, {p.q.x, -p.q.y, -p.q.z, p.q.w}}; }
    void UseItem(int h, Item& it, bool down, bool held);
    void RecoverEssential(int idx, bool toHand);
    void ProcessImpacts();
    void ImpactSound(PMat m, const Vec3& p, float speed);
    // camcorder.cpp
    void BuildCamera();
    void UpdateCamera();
    void CameraControls(int h, Item& it);
    void StartRecording(); void StopRecording(); void TakePhoto();
    void AnalyseCameraFrame();
    ClipVerdict Judge(const ClipStats& s) const;
    const ClipRecord* LatestClip() const;
    void DrawCamera(const Item& it, const Mat4& m);
    // npc.cpp
    void BuildNpcs();
    void LoadDialogue();
    void UpdateNpcs();
    void UpdateTalk();
    std::string Classify(const std::string& text, int npc) const;
    void Respond(int npc, const std::string& intent, bool fromSpeech = true);
    bool Cond(int npc, const std::string& c) const;
    void SayLine(int npc, const DialogueLine& l);
    void NpcAction(int npc, const std::string& a);
    int PickAddressee() const;
    void OpenChoices(int npc);
    void DrawNpcs();
    // sandbox.cpp
    void BuildSandbox();
    void UpdateSandbox();
    void UpdateShutter();
    void TriggerShutter();
    void ResetRange();
    void ResetRobot();
    void Fire(int h, Item& it);
    void Explode(const Vec3& p, float radius, float impulse);
    void HitInteract(int idx, const Vec3& p, const Vec3& dir, float strength);
    void SpawnSparks(const Vec3& p, const Vec3& n, Color c, int n_);
    void DrawSandbox();
    // ui.cpp
    void OpenMenu(); void CloseMenu();
    void BuildMenuButtons();
    void UpdateMenu();
    void OnMenuButton(const std::string& id);
    void DrawMenu();
    void DrawHud();
    void Toast(const std::string& s, float t = 3) { toast = s; toastTime = t; }
    bool PointerUi(std::vector<UiButton>& btns, const Pose& panel, float pw, float ph, std::string& pressed);
    std::string PromptFor(const std::string& action) const;
    // game.cpp
    void UpdatePlayer();
    void Recenter();
    void RestartEncounter();
    void ReturnToTitle();
    void SetObjective(const std::string& s) { if (s != objective) { objective = s; objectiveFlash = 3; } }
    void UpdateMission();
    Vec3 ToWorld(const Vec3& trackP) const { return rig * trackP; }
    Pose ToWorld(const Pose& trackP) const { return rig * trackP; }
    VoiceId Sfx(const std::string& n, const Vec3& p, float gain = 1, float pitch = 1) { PlayParams pp; pp.pos = p; pp.gain = gain; pp.pitch = pitch; return mix->Play("sfx/" + n, pp); }
    VoiceId Ui(const std::string& n, float gain = 1) { PlayParams pp; pp.spatial = false; pp.gain = gain; pp.bus = B_UI; return mix->Play("sfx/" + n, pp); }
};
