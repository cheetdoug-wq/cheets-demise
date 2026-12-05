// Cheet's Demise — game state shared across systems
#pragma once
#include "core.h"
#include "gfx.h"
#include "physics.h"
#include "audio.h"
#include <map>
#include <memory>
#include <deque>

// ------------------------------------------------------------------ input
struct HandInput {
    bool active = false; Pose grip, aim; float trigger = 0, squeeze = 0; Vec2 stick;
    bool triggerTouch = false, thumbTouch = false, primary = false, secondary = false, stickClick = false, primaryTouch = false, secondaryTouch = false;
};
struct FrameInput {
    double time = 0; float dt = 1 / 72.f; Pose head; HandInput hand[2]; bool menu = false;
    std::string profile = "/interaction_profiles/oculus/touch_controller"; bool focused = true;
};
struct Haptic { float amp = 0, dur = 0, freq = 0; };

struct ButtonEdge { // edge detection helper
    bool cur = false, prev = false;
    void Set(bool v) { prev = cur; cur = v; }
    bool Down() const { return cur && !prev; } bool Up() const { return !cur && prev; }
};

// ------------------------------------------------------------------ settings
struct Settings {
    // movement
    int turnMode = 0;           // 0 snap, 1 smooth
    float snapAngle = 30, turnSpeed = 120, moveSpeed = 1.6f, deadZone = 0.15f, vignette = 0.5f;
    int moveDir = 0;            // 0 head-relative, 1 hand-relative
    bool seated = false, leftHanded = false, comfortVignette = true;
    float standingEye = 1.62f, seatedOffset = 0;
    // hands
    float handSize = 1.0f; int skinTone = 1; bool showPrompts = true;
    // camera
    int fovPreset = 1; bool stabilize = true; int cameraMode = 1; /* 0 photo 1 video */ bool recordMic = false; int recordQuality = 1; // 0 720p24, 1 720p30
    // voice
    bool liveVoice = true; bool subtitles = true; bool pttHold = true;
    // audio
    float volMaster = 1, volNpc = 1, volRain = 0.8f, volSfx = 1, volUi = .7f;
    // performance
    int previewQuality = 1; bool showFps = false;
    bool Load(); void Save() const;
};
extern const float kFovPresets[3];

// ------------------------------------------------------------------ hands
enum GripPoseId { GP_NONE = 0, GP_NARROW, GP_THICK, GP_CAMERA, GP_PINCH, GP_TWOHAND, GP_MUG_WRAP, GP_PISTOL, GP_SUPPORT, GP_HOOK, GP_FLAT, GP_COUNT };
constexpr int kFingerJoints = 15;      // 5 fingers x 3 joints (flex)
struct HandShape { float curl[kFingerJoints] = {}; float spread[5] = {}; float thumbOpp = 0.5f; };

struct ItemShape { ShapeDesc d; }; // item collision used for finger contact tests (item local)

struct Hand {
    int side = 0;                 // 0 left, 1 right
    Pose world;                   // rendered hand frame (grip-pose equivalent)
    Pose trackedWorld;            // controller grip in world
    HandShape shape, target;      // current / desired finger shape
    int heldItem = -1, grabPoint = -1;  // item index
    int heldConstraintBody = -1;  // interactable index (drawer, door...)
    float grabBlend = 0;          // 0..1 blend into the grip pose
    bool support = false;         // this hand is a secondary/support hand
    std::deque<std::pair<Vec3, double>> velHist; std::deque<std::pair<Quat, double>> rotHist;
    Vec3 vel, angVel; int hoverItem = -1, hoverPoint = -1, hoverInteract = -1;
    ButtonEdge grip, trig, prim, sec, stickc;
    float hapticCooldown = 0; Vec3 indexTip;  // for poking UI
    Mat4 bones[24]; bool mirrored = false; bool pointing = false;
    double gripDownAt = -10;      // grip closed a moment before reaching an item still grabs it
    HandShape contactShape;       // cached contact-adjusted shape for current grab
};

// ------------------------------------------------------------------ items
enum class ItemKind { Generic, Camera, Mug, Flashlight, Sidearm, Launcher, Baton, Ticket, Pinchable, Wrench, Panel, Crate, CrateShard, Radio };
struct GrabPoint {
    Pose local;              // hand grip-frame relative to item (right hand); left hand uses mirrored
    GripPoseId pose = GP_THICK; float radius = 0.08f; bool secondary = false; std::string label;
};
struct Item {
    int id = 0; std::string name; ItemKind kind = ItemKind::Generic; BodyHandle body = kNoBody;
    MeshPtr mesh; std::vector<ShapeDesc> shapes; PMat mat = PMat::Plastic; float mass = .5f;
    std::vector<GrabPoint> grabs; bool essential = false; Pose home; bool alive = true;
    int heldBy[2] = {-1, -1};  // hand index holding primary [0] / support [1]
    float lastImpact = 0; Color tint{1, 1, 1, 1}; float highlight = 0;
    // weapon / tool state
    int ammo = 0, maxAmmo = 0; float cooldown = 0; bool lightOn = false; float recoil = 0;
    double releasedAt = -10; int lastHandSide = 1; Vec3 lastHeldPos; float wedgeTime = 0;
    bool docked = false; float stillTime = 0;
};

// ------------------------------------------------------------------ camera device
struct ClipStats { int frames = 0, shutterFrames = 0, liftingFrames = 0, shoeFrames = 0, ceilingFrames = 0; float maxCoverage = 0, sumCoverage = 0; };
enum class ClipVerdict { None, Good, Shoes, Ceiling, Far, Missed };
struct ClipRecord { std::string name, where; ClipStats st; ClipVerdict verdict = ClipVerdict::None; bool saved = false, failed = false; float fov = 70; double started = 0; float duration = 0; bool photo = false; };

struct Camcorder {
    int item = -1;
    RenderTarget preview, capture, photoRT;
    bool recording = false; double recStart = 0, lastFrameT = -1; std::unique_ptr<IClipRecorder> rec; ClipStats cur;
    std::vector<std::unique_ptr<IClipRecorder>> finishing;   // clips being finalised in the background
    std::mutex recMtx;
    Pose lensWorld, stabilized; bool stabInit = false; float fovNow = 70;
    std::string status; float statusTime = 0; Color statusColor{1, 1, 1, 1};
    std::vector<ClipRecord> clips; int pendingSaves = 0; bool photoQueued = false;
    float recBlink = 0; double lastPreview = -1; int lastClipIndex = -1;
    float fovFlash = 0; bool lowSpaceWarned = false;
};

// ------------------------------------------------------------------ dialogue / npc
struct DialogueLine { std::string id, speaker, intent, text; std::vector<std::string> cond, actions; };
struct Npc {
    std::string id, name; Pose base; Vec3 headPos; MeshPtr mesh; Mat4 bones[24]; int boneCount = 0;
    float yaw = 0, headYaw = 0, headPitch = 0, targetHeadYaw = 0, targetHeadPitch = 0;
    Vec3 lookTarget; bool hasLook = false; float lookTimer = 0;
    Vec3 pointTarget; float pointTimer = 0, pointBlend = 0;
    float workBlend = 1; float stepBack = 0; Vec3 stepDir;
    VoiceId voice = 0; std::string speakingLine; std::string subtitle; float subtitleTime = 0; double speakStart = 0;
    float mouth = 0; int talks = 0; double lastTalk = -100; bool talked = false;
    std::vector<Vec3> route; int routeIdx = 0; float walkPhase = 0, walkSpeed = 0, pause = 0; bool patrol = false; float interruptTimer = 0;
    std::string pendingAction;
    Color shirt, pants, skin, hair;
};

// ------------------------------------------------------------------ interactables & sandbox
enum class InterKind { Drawer, Door, Switch, Button, Shutter, Sign, Dummy, SheetPanel, Plate, Target, Radio };
struct Interact {
    InterKind kind; std::string name; BodyHandle body = kNoBody; MeshPtr mesh; Pose pose; Vec3 half;
    uint32_t constraint = 0xffffffff; Pose handleLocal; float value = 0, anim = 0, timer = 0; bool on = false;
    std::function<void()> onPress; Vec4 deform, deform2; float deformAmt = 0; Vec3 deformDir; int hits = 0;
    Pose home;
};

struct Robot {
    Pose base; MeshPtr shell, core, bellowsMesh, armMesh; BodyHandle body = kNoBody;
    float shoulderDent = 0, bellowsDamage = 0, pumpDamage = 0; float pumpPhase = 0, breathPhase = 0, armDroop = 0;
    int panelItems[3] = {-1, -1, -1}; Pose panelHome[3]; bool panelAttached[3] = {true, true, true};
    VoiceId breathVoice = 0; float lightPhase = 0; float stepT = 0; Vec3 stepFrom, stepTo; bool walking = false; float servoT = 0;
    Mat4 bones[12];
};

struct Target { BodyHandle body = kNoBody; Pose home; float down = 0; bool hit = false; float upTimer = 0; uint32_t hinge = 0xffffffff; int kind = 0; MeshPtr mesh; };

struct Projectile { Vec3 pos, vel; float life = 0; bool alive = false; BodyHandle body = kNoBody; };
struct Particle { Vec3 pos, vel; float life = 0, size = 0.02f; Color c; };

// ------------------------------------------------------------------ menu
struct UiButton { std::string id, label; float x, y, w, h; bool enabled = true; bool toggled = false; float press = 0, hover = 0; int style = 0; };

enum class MissionState { Title, Intro, HasCamera, Told, ShutterArmed, Captured, Returned, Sandbox };

struct StaticBake { std::vector<Vec3> lightPos; };
