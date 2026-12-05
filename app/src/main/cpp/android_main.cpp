// Cheet's Demise — Quest 3 entry point: NativeActivity + OpenXR (OpenGL ES, single-pass multiview), AAudio output.
#include "android_platform.h"
#include "gameclass.h"
#include <android_native_app_glue.h>
#include <android/log.h>
#include <aaudio/AAudio.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <ctime>
#include <sys/system_properties.h>

// ---------------------------------------------------------------- Android environment
namespace AndroidEnv {
JavaVM* vm = nullptr; jobject activity = nullptr; jclass mediaBridge = nullptr, speechBridge = nullptr;
AAssetManager* assets = nullptr; std::string dataDir;
EGLDisplay display = EGL_NO_DISPLAY; EGLConfig config = nullptr; EGLContext context = EGL_NO_CONTEXT; EGLSurface pbuffer = EGL_NO_SURFACE;
Renderer* renderer = nullptr;
static thread_local bool attachedHere = false;
JNIEnv* Env() {
    JNIEnv* e = nullptr;
    if (vm->GetEnv((void**)&e, JNI_VERSION_1_6) == JNI_OK) return e;
    vm->AttachCurrentThread(&e, nullptr); attachedHere = true; return e;
}
void Detach() { if (attachedHere) { vm->DetachCurrentThread(); attachedHere = false; } }
std::string JStr(JNIEnv* e, jstring s) { const char* c = e->GetStringUTFChars(s, nullptr); std::string r = c ? c : ""; e->ReleaseStringUTFChars(s, c); return r; }
}
using namespace AndroidEnv;

namespace Platform {
bool LoadAsset(const std::string& path, std::vector<uint8_t>& out) {
    AAsset* a = AAssetManager_open(assets, path.c_str(), AASSET_MODE_BUFFER); if (!a) return false;
    size_t n = AAsset_getLength(a); out.resize(n); memcpy(out.data(), AAsset_getBuffer(a), n); AAsset_close(a); return true;
}
std::string DataDir() { return dataDir; }
double NowSeconds() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
std::string LocalTimestamp() { time_t t = time(nullptr); tm lt; localtime_r(&t, &lt); char b[64]; strftime(b, sizeof b, "%Y-%m-%d_%H-%M-%S", &lt); return b; }
}

static jclass LoadAppClass(JNIEnv* e, const char* name) {
    jclass actCls = e->GetObjectClass(activity);
    jmethodID getCL = e->GetMethodID(actCls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject cl = e->CallObjectMethod(activity, getCL);
    jclass clCls = e->FindClass("java/lang/ClassLoader");
    jmethodID load = e->GetMethodID(clCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring n = e->NewStringUTF(name); jclass c = (jclass)e->CallObjectMethod(cl, load, n);
    if (e->ExceptionCheck()) { e->ExceptionDescribe(); e->ExceptionClear(); return nullptr; }
    jclass g = (jclass)e->NewGlobalRef(c); e->DeleteLocalRef(c); e->DeleteLocalRef(n); return g;
}

// ---------------------------------------------------------------- audio out (AAudio)
static Mixer gMixer; static AAudioStream* gOut = nullptr; static std::atomic<bool> gAudioRestart{false};
static aaudio_data_callback_result_t AudioCb(AAudioStream*, void*, void* data, int32_t frames) {
    gMixer.Render((float*)data, frames); return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
static void AudioErr(AAudioStream*, void*, aaudio_result_t) { gAudioRestart = true; }
static void StartAudio() {
    AAudioStreamBuilder* b; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_OUTPUT); AAudioStreamBuilder_setSampleRate(b, Mixer::kRate);
    AAudioStreamBuilder_setChannelCount(b, 2); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_FLOAT);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY); AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
    AAudioStreamBuilder_setDataCallback(b, AudioCb, nullptr); AAudioStreamBuilder_setErrorCallback(b, AudioErr, nullptr);
    if (AAudioStreamBuilder_openStream(b, &gOut) == AAUDIO_OK) AAudioStream_requestStart(gOut); else gOut = nullptr;
    AAudioStreamBuilder_delete(b);
}
static void StopAudio() { if (gOut) { AAudioStream_requestStop(gOut); AAudioStream_close(gOut); gOut = nullptr; } }

// ---------------------------------------------------------------- OpenXR state
#define XRC(x) do { XrResult _r = (x); if (XR_FAILED(_r)) LOGE("%s failed: %d (line %d)", #x, (int)_r, __LINE__); } while (0)
struct Xr {
    XrInstance instance = XR_NULL_HANDLE; XrSystemId system = XR_NULL_SYSTEM_ID; XrSession session = XR_NULL_HANDLE;
    XrSpace space = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE; XrSessionState state = XR_SESSION_STATE_UNKNOWN; bool running = false, exitRequested = false;
    XrSwapchain swapchain = XR_NULL_HANDLE; int w = 0, h = 0; std::vector<XrSwapchainImageOpenGLESKHR> images; std::vector<GLuint> fbos, depths;
    XrActionSet set = XR_NULL_HANDLE; XrAction gripPose, aimPose, trigger, squeeze, stick, trigTouch, thumbstickTouch, thumbrestTouch, primary, secondary, primTouch, secTouch, stickClick, menu, haptic;
    XrSpace gripSpace[2], aimSpace[2]; XrPath hand[2];
    bool hasRefresh = false, hasPerf = false, hasLocalFloor = false, hasTouchPlus = false;
    std::string profile = "/interaction_profiles/oculus/touch_controller";
} xr;

static XrPath P(const char* s) { XrPath p; xrStringToPath(xr.instance, s, &p); return p; }

static bool InitEGL() {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY); eglInitialize(display, nullptr, nullptr);
    // recordable config: the same context also renders into the video encoder's surface
    EGLint attr[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_STENCIL_SIZE, 0,
                     EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT, 0x3142 /* EGL_RECORDABLE_ANDROID */, 1, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(display, attr, &config, 1, &n) || n == 0) {
        EGLint attr2[] = {EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE};
        eglChooseConfig(display, attr2, &config, 1, &n); LOGE("no recordable EGL config; video capture may fail");
    }
    EGLint ca[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ca);
    EGLint pa[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE}; pbuffer = eglCreatePbufferSurface(display, config, pa);
    return context != EGL_NO_CONTEXT && eglMakeCurrent(display, pbuffer, pbuffer, context);
}

static bool InitXr(android_app* app) {
    PFN_xrInitializeLoaderKHR initLoader = nullptr;
    xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&initLoader);
    if (initLoader) { XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR}; li.applicationVM = app->activity->vm; li.applicationContext = app->activity->clazz; initLoader((XrLoaderInitInfoBaseHeaderKHR*)&li); }
    uint32_t n = 0; xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr);
    std::vector<XrExtensionProperties> props(n, {XR_TYPE_EXTENSION_PROPERTIES}); xrEnumerateInstanceExtensionProperties(nullptr, n, &n, props.data());
    std::vector<const char*> ext = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
    for (auto& p : props) {
        std::string s = p.extensionName;
        if (s == "XR_FB_display_refresh_rate") { xr.hasRefresh = true; ext.push_back("XR_FB_display_refresh_rate"); }
        if (s == "XR_EXT_performance_settings") { xr.hasPerf = true; ext.push_back("XR_EXT_performance_settings"); }
        if (s == "XR_EXT_local_floor") { xr.hasLocalFloor = true; ext.push_back("XR_EXT_local_floor"); }
        if (s == "XR_META_touch_controller_plus") { xr.hasTouchPlus = true; ext.push_back("XR_META_touch_controller_plus"); }
    }
    XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR}; ai.applicationVM = app->activity->vm; ai.applicationActivity = app->activity->clazz;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO}; ci.next = &ai;
    strcpy(ci.applicationInfo.applicationName, "Cheet's Demise"); ci.applicationInfo.applicationVersion = 1;
    strcpy(ci.applicationInfo.engineName, "CheetsDemise"); ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 34);
    ci.enabledExtensionCount = (uint32_t)ext.size(); ci.enabledExtensionNames = ext.data();
    if (XR_FAILED(xrCreateInstance(&ci, &xr.instance))) { LOGE("xrCreateInstance failed"); return false; }
    XrSystemGetInfo sg{XR_TYPE_SYSTEM_GET_INFO}; sg.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (XR_FAILED(xrGetSystem(xr.instance, &sg, &xr.system))) { LOGE("xrGetSystem failed"); return false; }
    PFN_xrGetOpenGLESGraphicsRequirementsKHR req; xrGetInstanceProcAddr(xr.instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction*)&req);
    XrGraphicsRequirementsOpenGLESKHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR}; req(xr.instance, xr.system, &gr);
    if (!InitEGL()) { LOGE("EGL init failed"); return false; }
    XrGraphicsBindingOpenGLESAndroidKHR gb{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR}; gb.display = display; gb.config = config; gb.context = context;
    XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO}; sc.next = &gb; sc.systemId = xr.system;
    if (XR_FAILED(xrCreateSession(xr.instance, &sc, &xr.session))) { LOGE("xrCreateSession failed"); return false; }
    // spaces: floor-level tracking space (local floor where available, else stage), plus the head
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO}; rs.poseInReferenceSpace.orientation.w = 1;
    rs.referenceSpaceType = xr.hasLocalFloor ? (XrReferenceSpaceType)1000426000 /* LOCAL_FLOOR_EXT */ : XR_REFERENCE_SPACE_TYPE_STAGE;
    if (XR_FAILED(xrCreateReferenceSpace(xr.session, &rs, &xr.space))) { rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL; rs.poseInReferenceSpace.position.y = -1.6f; xrCreateReferenceSpace(xr.session, &rs, &xr.space); }
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW; rs.poseInReferenceSpace.position.y = 0; xrCreateReferenceSpace(xr.session, &rs, &xr.viewSpace);
    // swapchain: one 2-layer sRGB array for single-pass multiview
    uint32_t vc = 0; xrEnumerateViewConfigurationViews(xr.instance, xr.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &vc, nullptr);
    std::vector<XrViewConfigurationView> views(vc, {XR_TYPE_VIEW_CONFIGURATION_VIEW}); xrEnumerateViewConfigurationViews(xr.instance, xr.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, vc, &vc, views.data());
    xr.w = views[0].recommendedImageRectWidth; xr.h = views[0].recommendedImageRectHeight;
    uint32_t fc = 0; xrEnumerateSwapchainFormats(xr.session, 0, &fc, nullptr); std::vector<int64_t> fmts(fc); xrEnumerateSwapchainFormats(xr.session, fc, &fc, fmts.data());
    int64_t fmt = fmts.empty() ? GL_SRGB8_ALPHA8 : fmts[0]; for (auto f : fmts) if (f == GL_SRGB8_ALPHA8) fmt = f;
    XrSwapchainCreateInfo sci{XR_TYPE_SWAPCHAIN_CREATE_INFO}; sci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    sci.format = fmt; sci.sampleCount = 1; sci.width = xr.w; sci.height = xr.h; sci.faceCount = 1; sci.arraySize = 2; sci.mipCount = 1;
    if (XR_FAILED(xrCreateSwapchain(xr.session, &sci, &xr.swapchain))) { LOGE("swapchain failed"); return false; }
    uint32_t ic = 0; xrEnumerateSwapchainImages(xr.swapchain, 0, &ic, nullptr); xr.images.resize(ic, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
    xrEnumerateSwapchainImages(xr.swapchain, ic, &ic, (XrSwapchainImageBaseHeader*)xr.images.data());
    auto mvTex = (PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)eglGetProcAddress("glFramebufferTextureMultiviewOVR");
    xr.fbos.resize(ic); xr.depths.resize(ic); glGenFramebuffers(ic, xr.fbos.data()); glGenTextures(ic, xr.depths.data());
    for (uint32_t i = 0; i < ic; i++) {
        glBindTexture(GL_TEXTURE_2D_ARRAY, xr.depths[i]); glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT24, xr.w, xr.h, 2);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, xr.fbos[i]);
        mvTex(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, xr.depths[i], 0, 0, 2);
        mvTex(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, xr.images[i].image, 0, 0, 2);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) LOGE("multiview FBO incomplete");
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    LOGI("OpenXR ready: %dx%d per eye, format %lld, local_floor=%d touch_plus=%d", xr.w, xr.h, (long long)fmt, xr.hasLocalFloor, xr.hasTouchPlus);
    return true;
}

static void InitActions() {
    xr.hand[0] = P("/user/hand/left"); xr.hand[1] = P("/user/hand/right");
    XrActionSetCreateInfo si{XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(si.actionSetName, "gameplay"); strcpy(si.localizedActionSetName, "Gameplay");
    xrCreateActionSet(xr.instance, &si, &xr.set);
    auto mk = [&](XrAction& a, const char* name, const char* loc, XrActionType t) {
        XrActionCreateInfo ai{XR_TYPE_ACTION_CREATE_INFO}; ai.actionType = t; strcpy(ai.actionName, name); strcpy(ai.localizedActionName, loc);
        ai.countSubactionPaths = 2; ai.subactionPaths = xr.hand; xrCreateAction(xr.set, &ai, &a);
    };
    mk(xr.gripPose, "grip_pose", "Hand pose", XR_ACTION_TYPE_POSE_INPUT); mk(xr.aimPose, "aim_pose", "Pointer pose", XR_ACTION_TYPE_POSE_INPUT);
    mk(xr.trigger, "use", "Use held item / record", XR_ACTION_TYPE_FLOAT_INPUT); mk(xr.squeeze, "grab", "Grab", XR_ACTION_TYPE_FLOAT_INPUT);
    mk(xr.stick, "move_turn", "Move / turn", XR_ACTION_TYPE_VECTOR2F_INPUT); mk(xr.trigTouch, "trigger_touch", "Index finger rest", XR_ACTION_TYPE_BOOLEAN_INPUT);
    mk(xr.thumbstickTouch, "thumbstick_touch", "Thumb on stick", XR_ACTION_TYPE_BOOLEAN_INPUT); mk(xr.thumbrestTouch, "thumbrest_touch", "Thumb rest", XR_ACTION_TYPE_BOOLEAN_INPUT);
    mk(xr.primary, "primary", "Lens / talk / reload (A/X)", XR_ACTION_TYPE_BOOLEAN_INPUT); mk(xr.secondary, "secondary", "Photo-video (B/Y)", XR_ACTION_TYPE_BOOLEAN_INPUT);
    mk(xr.primTouch, "primary_touch", "Thumb on A/X", XR_ACTION_TYPE_BOOLEAN_INPUT); mk(xr.secTouch, "secondary_touch", "Thumb on B/Y", XR_ACTION_TYPE_BOOLEAN_INPUT);
    mk(xr.stickClick, "stick_click", "Stick click", XR_ACTION_TYPE_BOOLEAN_INPUT); mk(xr.menu, "menu", "Menu", XR_ACTION_TYPE_BOOLEAN_INPUT);
    mk(xr.haptic, "haptic", "Haptics", XR_ACTION_TYPE_VIBRATION_OUTPUT);
    auto touchBindings = [&](const char* profile) {
        std::vector<XrActionSuggestedBinding> b;
        const char* side[2] = {"left", "right"};
        for (int i = 0; i < 2; i++) {
            std::string h = std::string("/user/hand/") + side[i];
            b.push_back({xr.gripPose, P((h + "/input/grip/pose").c_str())}); b.push_back({xr.aimPose, P((h + "/input/aim/pose").c_str())});
            b.push_back({xr.trigger, P((h + "/input/trigger/value").c_str())}); b.push_back({xr.squeeze, P((h + "/input/squeeze/value").c_str())});
            b.push_back({xr.stick, P((h + "/input/thumbstick").c_str())}); b.push_back({xr.trigTouch, P((h + "/input/trigger/touch").c_str())});
            b.push_back({xr.thumbstickTouch, P((h + "/input/thumbstick/touch").c_str())}); b.push_back({xr.thumbrestTouch, P((h + "/input/thumbrest/touch").c_str())});
            b.push_back({xr.stickClick, P((h + "/input/thumbstick/click").c_str())}); b.push_back({xr.haptic, P((h + "/output/haptic").c_str())});
            const char* pb = i == 0 ? "x" : "a"; const char* sb = i == 0 ? "y" : "b";
            b.push_back({xr.primary, P((h + "/input/" + pb + "/click").c_str())}); b.push_back({xr.secondary, P((h + "/input/" + sb + "/click").c_str())});
            b.push_back({xr.primTouch, P((h + "/input/" + pb + "/touch").c_str())}); b.push_back({xr.secTouch, P((h + "/input/" + sb + "/touch").c_str())});
        }
        b.push_back({xr.menu, P("/user/hand/left/input/menu/click")});
        XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING}; sb.interactionProfile = P(profile);
        sb.countSuggestedBindings = (uint32_t)b.size(); sb.suggestedBindings = b.data();
        XrResult r = xrSuggestInteractionProfileBindings(xr.instance, &sb); if (XR_FAILED(r)) LOGE("bindings for %s rejected: %d", profile, (int)r);
    };
    touchBindings("/interaction_profiles/oculus/touch_controller");
    if (xr.hasTouchPlus) touchBindings("/interaction_profiles/meta/touch_controller_plus");
    { // generic fallback
        std::vector<XrActionSuggestedBinding> b;
        for (int i = 0; i < 2; i++) { std::string h = i == 0 ? "/user/hand/left" : "/user/hand/right";
            b.push_back({xr.gripPose, P((h + "/input/grip/pose").c_str())}); b.push_back({xr.aimPose, P((h + "/input/aim/pose").c_str())});
            b.push_back({xr.trigger, P((h + "/input/select/click").c_str())}); b.push_back({xr.haptic, P((h + "/output/haptic").c_str())}); }
        b.push_back({xr.menu, P("/user/hand/left/input/menu/click")});
        XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING}; sb.interactionProfile = P("/interaction_profiles/khr/simple_controller");
        sb.countSuggestedBindings = (uint32_t)b.size(); sb.suggestedBindings = b.data(); xrSuggestInteractionProfileBindings(xr.instance, &sb);
    }
    for (int i = 0; i < 2; i++) {
        XrActionSpaceCreateInfo as{XR_TYPE_ACTION_SPACE_CREATE_INFO}; as.subactionPath = xr.hand[i]; as.poseInActionSpace.orientation.w = 1;
        as.action = xr.gripPose; xrCreateActionSpace(xr.session, &as, &xr.gripSpace[i]);
        as.action = xr.aimPose; xrCreateActionSpace(xr.session, &as, &xr.aimSpace[i]);
    }
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO}; at.countActionSets = 1; at.actionSets = &xr.set;
    xrAttachSessionActionSets(xr.session, &at);
}

static void UpdateProfile() {
    XrInteractionProfileState st{XR_TYPE_INTERACTION_PROFILE_STATE};
    if (XR_SUCCEEDED(xrGetCurrentInteractionProfile(xr.session, xr.hand[1], &st)) && st.interactionProfile != XR_NULL_PATH) {
        char buf[XR_MAX_PATH_LENGTH]; uint32_t n; xrPathToString(xr.instance, st.interactionProfile, sizeof buf, &n, buf); xr.profile = buf;
        LOGI("active interaction profile: %s", buf);
    }
}

static Pose ToPose(const XrPosef& p) { return {{p.position.x, p.position.y, p.position.z}, {p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}}; }
static bool GetBool(XrAction a, int h) { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = a; gi.subactionPath = xr.hand[h]; XrActionStateBoolean s{XR_TYPE_ACTION_STATE_BOOLEAN}; xrGetActionStateBoolean(xr.session, &gi, &s); return s.isActive && s.currentState; }
static float GetFloat(XrAction a, int h) { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = a; gi.subactionPath = xr.hand[h]; XrActionStateFloat s{XR_TYPE_ACTION_STATE_FLOAT}; xrGetActionStateFloat(xr.session, &gi, &s); return s.isActive ? s.currentState : 0.f; }
static Vec2 GetVec2(XrAction a, int h) { XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO}; gi.action = a; gi.subactionPath = xr.hand[h]; XrActionStateVector2f s{XR_TYPE_ACTION_STATE_VECTOR2F}; xrGetActionStateVector2f(xr.session, &gi, &s); return s.isActive ? Vec2{s.currentState.x, s.currentState.y} : Vec2{}; }

static void Haptic(int h, float amp, float dur) {
    if (!xr.session) return;
    XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION}; v.amplitude = Clamp(amp, 0, 1); v.duration = (XrDuration)(dur * 1e9); v.frequency = XR_FREQUENCY_UNSPECIFIED;
    XrHapticActionInfo hi{XR_TYPE_HAPTIC_ACTION_INFO}; hi.action = xr.haptic; hi.subactionPath = xr.hand[h];
    xrApplyHapticFeedback(xr.session, &hi, (XrHapticBaseHeader*)&v);
}

static void SetPerf() {
    if (xr.hasRefresh) {
        PFN_xrRequestDisplayRefreshRateFB f; if (XR_SUCCEEDED(xrGetInstanceProcAddr(xr.instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction*)&f))) f(xr.session, 72.f);
    }
    if (xr.hasPerf) {
        PFN_xrPerfSettingsSetPerformanceLevelEXT f;
        if (XR_SUCCEEDED(xrGetInstanceProcAddr(xr.instance, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction*)&f))) {
            f(xr.session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
            f(xr.session, XR_PERF_SETTINGS_DOMAIN_GPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
        }
    }
}

// ---------------------------------------------------------------- app
static bool gResumed = false;
static void OnCmd(android_app* app, int32_t cmd) {
    if (cmd == APP_CMD_RESUME) gResumed = true;
    if (cmd == APP_CMD_PAUSE) gResumed = false;
    if (cmd == APP_CMD_DESTROY) xr.exitRequested = true;
}

void android_main(android_app* app) {
    app->onAppCmd = OnCmd;
    vm = app->activity->vm; JNIEnv* env; vm->AttachCurrentThread(&env, nullptr);
    activity = env->NewGlobalRef(app->activity->clazz); assets = app->activity->assetManager; dataDir = app->activity->internalDataPath ? app->activity->internalDataPath : ".";
    mediaBridge = LoadAppClass(env, "com.cheetsdemise.game.MediaBridge"); speechBridge = LoadAppClass(env, "com.cheetsdemise.game.SpeechBridge");
    { jmethodID init = env->GetStaticMethodID(speechBridge, "init", "(Landroid/app/Activity;)V"); env->CallStaticVoidMethod(speechBridge, init, activity); if (env->ExceptionCheck()) env->ExceptionClear(); }

    if (!InitXr(app)) { LOGE("OpenXR unavailable — this build runs on Quest headsets only"); ANativeActivity_finish(app->activity); return; }
    InitActions();
    Renderer R; if (!R.Init(true)) LOGE("renderer init failed"); renderer = &R;
    Services svc; svc.media = CreateAndroidMedia(); svc.recorders = CreateAndroidRecorders(); svc.speech = CreateAndroidSpeech();
    svc.haptic = [](int h, float a, float d) { Haptic(h, a, d); };
    svc.quit = [app]() { xr.exitRequested = true; if (xr.session) xrRequestExitSession(xr.session); };
    Game& game = *new Game(); game.Init(&R, &gMixer, svc);   // lives for the process (activity may be recreated)
    gMixer.micTap = [](int16_t* mono, int frames) { MicCaptureRead(mono, frames); };
    StartAudio();
    XrTime lastTime = 0; bool focused = false;

    while (!app->destroyRequested) {
        // Android events: block while the session is idle, otherwise poll
        for (;;) {
            int events; android_poll_source* src;
            int timeout = (!xr.running && !xr.exitRequested) ? 100 : 0;
            if (ALooper_pollOnce(timeout, nullptr, &events, (void**)&src) < 0) break;
            if (src) src->process(app, src);
            if (app->destroyRequested) break;
        }
        if (gAudioRestart.exchange(false)) { StopAudio(); StartAudio(); }
        // OpenXR events
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        while (xrPollEvent(xr.instance, &ev) == XR_SUCCESS) {
            if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
                auto* s = (XrEventDataSessionStateChanged*)&ev; xr.state = s->state;
                if (xr.state == XR_SESSION_STATE_READY) {
                    XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO}; bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    xrBeginSession(xr.session, &bi); xr.running = true; SetPerf(); game.OnResume();
                } else if (xr.state == XR_SESSION_STATE_STOPPING) { game.OnPause(); xrEndSession(xr.session); xr.running = false; }
                else if (xr.state == XR_SESSION_STATE_EXITING || xr.state == XR_SESSION_STATE_LOSS_PENDING) { xr.exitRequested = true; }
                focused = xr.state == XR_SESSION_STATE_FOCUSED;
                if (!focused) { game.set.Save(); }
            } else if (ev.type == XR_TYPE_EVENT_DATA_INTERACTION_PROFILE_CHANGED) UpdateProfile();
            else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) xr.exitRequested = true;
            ev = {XR_TYPE_EVENT_DATA_BUFFER};
        }
        if (xr.exitRequested) { game.OnPause(); ANativeActivity_finish(app->activity); xr.exitRequested = false; xr.running = false; }
        if (!xr.running) continue;

        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO}; XrFrameState fs{XR_TYPE_FRAME_STATE};
        if (XR_FAILED(xrWaitFrame(xr.session, &wi, &fs))) continue;
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO}; xrBeginFrame(xr.session, &bi);
        // input
        FrameInput fi; fi.focused = focused; fi.profile = xr.profile;
        fi.dt = lastTime ? (float)((fs.predictedDisplayTime - lastTime) * 1e-9) : 1 / 72.f; lastTime = fs.predictedDisplayTime;
        fi.time = fs.predictedDisplayTime * 1e-9;
        if (focused) { XrActiveActionSet aas{xr.set, XR_NULL_PATH}; XrActionsSyncInfo sy{XR_TYPE_ACTIONS_SYNC_INFO}; sy.countActiveActionSets = 1; sy.activeActionSets = &aas; xrSyncActions(xr.session, &sy); }
        XrSpaceLocation hl{XR_TYPE_SPACE_LOCATION}; xrLocateSpace(xr.viewSpace, xr.space, fs.predictedDisplayTime, &hl);
        if (hl.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) fi.head = ToPose(hl.pose); else fi.head.p = {0, 1.6f, 0};
        for (int h = 0; h < 2; h++) {
            HandInput& hi = fi.hand[h];
            XrSpaceLocation gl{XR_TYPE_SPACE_LOCATION}, al{XR_TYPE_SPACE_LOCATION};
            xrLocateSpace(xr.gripSpace[h], xr.space, fs.predictedDisplayTime, &gl); xrLocateSpace(xr.aimSpace[h], xr.space, fs.predictedDisplayTime, &al);
            hi.active = focused && (gl.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) && (gl.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
            hi.grip = ToPose(gl.pose); hi.aim = ToPose(al.pose);
            if (!focused) continue;
            hi.trigger = GetFloat(xr.trigger, h); hi.squeeze = GetFloat(xr.squeeze, h); hi.stick = GetVec2(xr.stick, h);
            hi.triggerTouch = GetBool(xr.trigTouch, h) || hi.trigger > 0.05f;
            hi.primary = GetBool(xr.primary, h); hi.secondary = GetBool(xr.secondary, h); hi.stickClick = GetBool(xr.stickClick, h);
            hi.primaryTouch = GetBool(xr.primTouch, h); hi.secondaryTouch = GetBool(xr.secTouch, h);
            hi.thumbTouch = hi.primaryTouch || hi.secondaryTouch || GetBool(xr.thumbstickTouch, h) || GetBool(xr.thumbrestTouch, h) || hi.primary || hi.secondary;
        }
        fi.menu = focused && GetBool(xr.menu, 0);
        MicCaptureSet(game.cam.recording && game.set.recordMic && svc.speech->MicPermitted());
        game.Update(fi);

        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION}; XrCompositionLayerProjectionView pv[2] = {{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}, {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        std::vector<XrCompositionLayerBaseHeader*> layers;
        if (fs.shouldRender) {
            XrViewLocateInfo vli{XR_TYPE_VIEW_LOCATE_INFO}; vli.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO; vli.displayTime = fs.predictedDisplayTime; vli.space = xr.space;
            XrViewState vs{XR_TYPE_VIEW_STATE}; XrView views[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}}; uint32_t vc = 0;
            xrLocateViews(xr.session, &vli, &vs, 2, &vc, views);
            game.BuildDrawList();
            game.RenderCameraIfDue();     // viewfinder / recording render (shared)
            uint32_t idx; XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO}; xrAcquireSwapchainImage(xr.swapchain, &ai, &idx);
            XrSwapchainImageWaitInfo swi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO}; swi.timeout = XR_INFINITE_DURATION; xrWaitSwapchainImage(xr.swapchain, &swi);
            glBindFramebuffer(GL_FRAMEBUFFER, xr.fbos[idx]); glViewport(0, 0, xr.w, xr.h);
            Pose eyes[2]; Mat4 proj[2];
            for (int e = 0; e < 2; e++) {
                eyes[e] = ToPose(views[e].pose); auto& f = views[e].fov;
                proj[e] = Mat4::Frustum(std::tan(f.angleLeft), std::tan(f.angleRight), std::tan(f.angleDown), std::tan(f.angleUp), 0.05f, 120.f);
                pv[e].pose = views[e].pose; pv[e].fov = views[e].fov; pv[e].subImage.swapchain = xr.swapchain;
                pv[e].subImage.imageRect = {{0, 0}, {xr.w, xr.h}}; pv[e].subImage.imageArrayIndex = e;
            }
            View v; game.SetEyeView(v, eyes, proj);
            R.Render(v, true, false, std::max(game.vignetteAmt, Saturate(game.headInWall * 1.2f)));
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            XrSwapchainImageReleaseInfo ri{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO}; xrReleaseSwapchainImage(xr.swapchain, &ri);
            layer.space = xr.space; layer.viewCount = 2; layer.views = pv; layers.push_back((XrCompositionLayerBaseHeader*)&layer);
        }
        XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO}; ei.displayTime = fs.predictedDisplayTime; ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        ei.layerCount = (uint32_t)layers.size(); ei.layers = layers.data();
        xrEndFrame(xr.session, &ei);
    }
    game.OnPause(); StopAudio();
    if (xr.swapchain) xrDestroySwapchain(xr.swapchain);
    if (xr.session) xrDestroySession(xr.session);
    if (xr.instance) xrDestroyInstance(xr.instance);
    vm->DetachCurrentThread();
}
