// Cheet's Demise — Android media: photos and video clips into shared storage (MediaStore), speech bridge, mic capture.
// Video: the camera's render target is drawn into the H.264 encoder's input surface (no CPU copy);
// audio: the game mix (plus the mic when opted in) is AAC-encoded; AMediaMuxer writes the MP4 straight
// into a MediaStore file descriptor in Movies/Cheets Demise. The clip only becomes visible (IS_PENDING=0)
// after the muxer has finished successfully, and only then does the game show "Saved".
#include "android_platform.h"
#include "gfx.h"
#include <media/NdkMediaCodec.h>
#include <media/NdkMediaMuxer.h>
#include <media/NdkMediaFormat.h>
#include <android/native_window.h>
#include <aaudio/AAudio.h>
#include <thread>
#include <deque>
#include <condition_variable>
#include <unistd.h>
#include "stb_image_write.h"

using namespace AndroidEnv;

static MediaResult ParseResult(const std::string& s) {
    MediaResult r; if (s.rfind("OK:", 0) == 0) { r.ok = true; r.displayPath = s.substr(3); } else { r.ok = false; r.error = s.size() > 4 ? s.substr(4) : "Could not save."; }
    return r;
}

// ---------------------------------------------------------------- photos
struct AndroidMedia : IMediaSaver {
    void SavePhoto(const std::string& name, int w, int h, std::vector<uint8_t>&& rgba, std::function<void(MediaResult)> done) override {
        std::thread([name, w, h, px = std::move(rgba), done]() {
            std::vector<uint8_t> jpg;
            stbi_write_jpg_to_func([](void* ctx, void* data, int size) { auto* v = (std::vector<uint8_t>*)ctx; v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size); }, &jpg, w, h, 4, px.data(), 92);
            JNIEnv* e = Env();
            jmethodID m = e->GetStaticMethodID(mediaBridge, "savePhoto", "(Landroid/app/Activity;Ljava/lang/String;[B)Ljava/lang/String;");
            jbyteArray arr = e->NewByteArray((jsize)jpg.size()); e->SetByteArrayRegion(arr, 0, (jsize)jpg.size(), (const jbyte*)jpg.data());
            jstring jn = e->NewStringUTF(name.c_str());
            jstring res = (jstring)e->CallStaticObjectMethod(mediaBridge, m, activity, jn, arr);
            std::string s = res ? JStr(e, res) : "ERR:Could not save the photo.";
            if (e->ExceptionCheck()) { e->ExceptionClear(); s = "ERR:Could not save the photo."; }
            e->DeleteLocalRef(arr); e->DeleteLocalRef(jn); if (res) e->DeleteLocalRef(res);
            Detach();
            done(ParseResult(s));
        }).detach();
    }
    int64_t FreeBytes() override {
        JNIEnv* e = Env(); jmethodID m = e->GetStaticMethodID(mediaBridge, "freeBytes", "()J");
        jlong v = e->CallStaticLongMethod(mediaBridge, m); if (e->ExceptionCheck()) { e->ExceptionClear(); return -1; } return (int64_t)v;
    }
};
IMediaSaver* CreateAndroidMedia() { static AndroidMedia m; return &m; }

// ---------------------------------------------------------------- video clips
struct AndroidRecorder : IClipRecorder {
    std::string name; int w = 0, h = 0, fps = 30, rate = 48000; int fd = -1;
    AMediaCodec* venc = nullptr; AMediaCodec* aenc = nullptr; AMediaMuxer* mux = nullptr; ANativeWindow* win = nullptr; EGLSurface surf = EGL_NO_SURFACE;
    std::thread worker; std::atomic<bool> failedFlag{false}, ending{false}; std::string why;
    std::mutex am; std::deque<int16_t> pcm; int64_t samplesQueued = 0; bool audioEosSent = false;
    int vTrack = -1, aTrack = -1; bool muxStarted = false; bool vEos = false, aEos = false; int64_t videoFrames = 0, samplesWritten = 0;
    struct Pending { int track; std::vector<uint8_t> data; AMediaCodecBufferInfo info; };
    std::vector<Pending> early;
    std::function<void(MediaResult)> doneCb;

    ~AndroidRecorder() override { if (worker.joinable()) worker.join(); }

    bool Begin(const std::string& n, int w_, int h_, int fps_, int sr, std::string& err) override {
        name = n; w = w_; h = h_; fps = fps_; rate = sr;
        JNIEnv* e = Env();
        jmethodID open = e->GetStaticMethodID(mediaBridge, "openVideo", "(Landroid/app/Activity;Ljava/lang/String;)I");
        jstring jn = e->NewStringUTF(name.c_str()); fd = e->CallStaticIntMethod(mediaBridge, open, activity, jn); e->DeleteLocalRef(jn);
        if (e->ExceptionCheck()) { e->ExceptionClear(); fd = -1; }
        if (fd < 0) { err = "couldn't create a file in Movies/Cheets Demise"; return false; }
        mux = AMediaMuxer_new(fd, AMEDIAMUXER_OUTPUT_FORMAT_MPEG_4);
        // H.264 from a surface
        venc = AMediaCodec_createEncoderByType("video/avc");
        AMediaFormat* vf = AMediaFormat_new();
        AMediaFormat_setString(vf, AMEDIAFORMAT_KEY_MIME, "video/avc");
        AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_WIDTH, w); AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_HEIGHT, h);
        AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_BIT_RATE, w >= 1280 ? 8000000 : 5000000);
        AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_FRAME_RATE, fps); AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_I_FRAME_INTERVAL, 1);
        AMediaFormat_setInt32(vf, AMEDIAFORMAT_KEY_COLOR_FORMAT, 0x7F000789 /* COLOR_FormatSurface */);
        media_status_t st = venc ? AMediaCodec_configure(venc, vf, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) : AMEDIA_ERROR_UNKNOWN;
        AMediaFormat_delete(vf);
        if (st != AMEDIA_OK || AMediaCodec_createInputSurface(venc, &win) != AMEDIA_OK || !win) { err = "the video encoder is unavailable"; Abort(); return false; }
        // AAC-LC stereo
        aenc = AMediaCodec_createEncoderByType("audio/mp4a-latm");
        AMediaFormat* af = AMediaFormat_new();
        AMediaFormat_setString(af, AMEDIAFORMAT_KEY_MIME, "audio/mp4a-latm");
        AMediaFormat_setInt32(af, AMEDIAFORMAT_KEY_SAMPLE_RATE, rate); AMediaFormat_setInt32(af, AMEDIAFORMAT_KEY_CHANNEL_COUNT, 2);
        AMediaFormat_setInt32(af, AMEDIAFORMAT_KEY_BIT_RATE, 128000); AMediaFormat_setInt32(af, AMEDIAFORMAT_KEY_AAC_PROFILE, 2);
        AMediaFormat_setInt32(af, AMEDIAFORMAT_KEY_MAX_INPUT_SIZE, 16384);
        st = aenc ? AMediaCodec_configure(aenc, af, nullptr, nullptr, AMEDIACODEC_CONFIGURE_FLAG_ENCODE) : AMEDIA_ERROR_UNKNOWN;
        AMediaFormat_delete(af);
        if (st != AMEDIA_OK) { err = "the audio encoder is unavailable"; Abort(); return false; }
        AMediaCodec_start(venc); AMediaCodec_start(aenc);
        const EGLint sa[] = {EGL_NONE};
        surf = eglCreateWindowSurface(display, config, win, sa);
        if (surf == EGL_NO_SURFACE) { err = "couldn't connect the encoder surface"; Abort(); return false; }
        worker = std::thread([this] { Drain(); });
        return true;
    }
    void Abort() {
        if (surf != EGL_NO_SURFACE) { eglDestroySurface(display, surf); surf = EGL_NO_SURFACE; }
        if (venc) { AMediaCodec_delete(venc); venc = nullptr; } if (aenc) { AMediaCodec_delete(aenc); aenc = nullptr; }
        if (win) { ANativeWindow_release(win); win = nullptr; }
        if (mux) { AMediaMuxer_delete(mux); mux = nullptr; }
        if (fd >= 0) { close(fd); fd = -1; FinishJava(false); }
    }
    std::string FinishJava(bool keep) {
        JNIEnv* e = Env(); jmethodID m = e->GetStaticMethodID(mediaBridge, "finishVideo", "(Landroid/app/Activity;Ljava/lang/String;Z)Ljava/lang/String;");
        jstring jn = e->NewStringUTF(name.c_str());
        jstring r = (jstring)e->CallStaticObjectMethod(mediaBridge, m, activity, jn, (jboolean)keep);
        std::string s = r ? JStr(e, r) : "ERR:The clip could not be saved.";
        if (e->ExceptionCheck()) { e->ExceptionClear(); s = "ERR:The clip could not be saved."; }
        e->DeleteLocalRef(jn); if (r) e->DeleteLocalRef(r);
        return s;
    }
    // GL thread: draw the capture texture into the encoder's surface
    void SubmitFrame(unsigned tex, double t) override {
        if (surf == EGL_NO_SURFACE || ending || failedFlag) return;
        EGLSurface pd = eglGetCurrentSurface(EGL_DRAW), pr = eglGetCurrentSurface(EGL_READ);
        GLint fb; glGetIntegerv(GL_FRAMEBUFFER_BINDING, &fb); GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
        if (!eglMakeCurrent(display, surf, surf, context)) { failedFlag = true; why = "encoder surface lost"; return; }
        glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, w, h);
        renderer->Blit(tex, 0, 0, 1, 1);
        static PFNEGLPRESENTATIONTIMEANDROIDPROC presTime = (PFNEGLPRESENTATIONTIMEANDROIDPROC)eglGetProcAddress("eglPresentationTimeANDROID");
        if (presTime) presTime(display, surf, (EGLnsecsANDROID)(t * 1e9));
        eglSwapBuffers(display, surf); videoFrames++;
        eglMakeCurrent(display, pd, pr, context);
        glBindFramebuffer(GL_FRAMEBUFFER, fb); glViewport(vp[0], vp[1], vp[2], vp[3]);
    }
    void SubmitAudio(const int16_t* st, int n) override {
        if (ending || failedFlag) return;
        std::lock_guard<std::mutex> l(am); pcm.insert(pcm.end(), st, st + n * 2);
        while (pcm.size() > (size_t)rate * 2 * 4) pcm.pop_front();   // never hold more than 4 s
    }
    bool Failed(std::string* w_) override { if (failedFlag && w_) *w_ = why; return failedFlag; }
    void Write(int track, const uint8_t* data, const AMediaCodecBufferInfo& info) {
        if (!muxStarted) { Pending p; p.track = track; p.data.assign(data + info.offset, data + info.offset + info.size); p.info = info; p.info.offset = 0; early.push_back(std::move(p)); return; }
        if (AMediaMuxer_writeSampleData(mux, track == 0 ? vTrack : aTrack, data, &info) != AMEDIA_OK) { failedFlag = true; why = "storage full"; }
    }
    void DrainCodec(AMediaCodec* c, int track, bool& eos) {
        for (;;) {
            AMediaCodecBufferInfo info; ssize_t idx = AMediaCodec_dequeueOutputBuffer(c, &info, 2000);
            if (idx == AMEDIACODEC_INFO_OUTPUT_FORMAT_CHANGED) {
                AMediaFormat* f = AMediaCodec_getOutputFormat(c); ssize_t ti = AMediaMuxer_addTrack(mux, f); AMediaFormat_delete(f);
                (track == 0 ? vTrack : aTrack) = (int)ti;
                if (vTrack >= 0 && aTrack >= 0 && !muxStarted) {
                    if (AMediaMuxer_start(mux) != AMEDIA_OK) { failedFlag = true; why = "couldn't start writing"; }
                    muxStarted = true;
                    for (auto& p : early) Write(p.track, p.data.data(), p.info);
                    early.clear();
                }
                continue;
            }
            if (idx < 0) return;
            size_t sz; uint8_t* buf = AMediaCodec_getOutputBuffer(c, idx, &sz);
            if ((info.flags & AMEDIACODEC_BUFFER_FLAG_CODEC_CONFIG) == 0 && info.size > 0 && buf && !failedFlag) Write(track, buf, info);
            AMediaCodec_releaseOutputBuffer(c, idx, false);
            if (info.flags & AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM) { eos = true; return; }
        }
    }
    void FeedAudio() {
        if (audioEosSent) return;
        for (int k = 0; k < 4; k++) {
            size_t avail; { std::lock_guard<std::mutex> l(am); avail = pcm.size(); }
            bool flush = ending.load();
            if (avail < 2048 && !flush) return;
            ssize_t idx = AMediaCodec_dequeueInputBuffer(aenc, 1000); if (idx < 0) return;
            size_t cap; uint8_t* buf = AMediaCodec_getInputBuffer(aenc, idx, &cap);
            size_t n = std::min(avail, cap / 2); n -= n % 2;
            { std::lock_guard<std::mutex> l(am); int16_t* o = (int16_t*)buf; for (size_t i = 0; i < n; i++) { o[i] = pcm.front(); pcm.pop_front(); } }
            int64_t pts = samplesQueued * 1000000 / rate; samplesQueued += (int64_t)n / 2;
            bool last = flush && n == avail;
            AMediaCodec_queueInputBuffer(aenc, idx, 0, n * 2, pts, last ? AMEDIACODEC_BUFFER_FLAG_END_OF_STREAM : 0);
            if (last) { audioEosSent = true; return; }
        }
    }
    void Drain() {
        while (!(vEos && aEos)) {
            FeedAudio();
            if (!vEos) DrainCodec(venc, 0, vEos);
            if (!aEos) DrainCodec(aenc, 1, aEos);
            if (failedFlag && !ending) { std::this_thread::sleep_for(std::chrono::milliseconds(5)); continue; }
        }
        // finalise: stop codecs, finish the MP4, then publish it (IS_PENDING=0) or delete it
        AMediaCodec_stop(venc); AMediaCodec_stop(aenc);
        bool ok = muxStarted && AMediaMuxer_stop(mux) == AMEDIA_OK && videoFrames > 0;
        AMediaMuxer_delete(mux); mux = nullptr; close(fd); fd = -1;
        AMediaCodec_delete(venc); venc = nullptr; AMediaCodec_delete(aenc); aenc = nullptr;
        if (win) { ANativeWindow_release(win); win = nullptr; }
        std::string s = FinishJava(ok);
        Detach();
        MediaResult r = ParseResult(s);
        if (!ok && r.ok) { r.ok = false; r.error = "The clip could not be saved."; }
        if (!r.ok && failedFlag) r.error = "Storage is full, so this clip couldn't be finished. Your earlier clips are safe.";
        auto cb = doneCb;   // the game may delete this recorder as soon as the callback has run
        if (cb) cb(r);
    }
    void End(std::function<void(MediaResult)> done) override {
        doneCb = done; ending = true;
        if (venc) AMediaCodec_signalEndOfInputStream(venc);
        if (surf != EGL_NO_SURFACE) { eglDestroySurface(display, surf); surf = EGL_NO_SURFACE; }
        // the worker finishes in the background; the game deletes this object only after the callback
        if (worker.joinable()) worker.detach();
    }
};
struct AndroidRecFactory : IRecorderFactory { IClipRecorder* Create() override { return new AndroidRecorder(); } };
IRecorderFactory* CreateAndroidRecorders() { static AndroidRecFactory f; return &f; }

// ---------------------------------------------------------------- speech (Java SpeechBridge: Android recognizer or Wit.ai)
static std::mutex gSpeechMtx; static std::deque<SpeechEvent> gSpeechEvents;
extern "C" JNIEXPORT void JNICALL CD_SpeechEvent(JNIEnv* e, jclass, jint kind, jstring text) {
    SpeechEvent ev; ev.kind = (SpeechEvent::Kind)kind; ev.text = text ? JStr(e, text) : "";
    std::lock_guard<std::mutex> l(gSpeechMtx); gSpeechEvents.push_back(ev);
}
struct AndroidSpeech : ISpeech {
    void Call(const char* m) { JNIEnv* e = Env(); jmethodID id = e->GetStaticMethodID(speechBridge, m, "()V"); e->CallStaticVoidMethod(speechBridge, id); if (e->ExceptionCheck()) e->ExceptionClear(); }
    bool CallZ(const char* m) { JNIEnv* e = Env(); jmethodID id = e->GetStaticMethodID(speechBridge, m, "()Z"); jboolean r = e->CallStaticBooleanMethod(speechBridge, id); if (e->ExceptionCheck()) { e->ExceptionClear(); return false; } return r; }
    void Start() override { Call("start"); }
    void Stop() override { Call("stop"); }
    void Cancel() override { Call("cancel"); }
    bool Poll(SpeechEvent& e) override { std::lock_guard<std::mutex> l(gSpeechMtx); if (gSpeechEvents.empty()) return false; e = gSpeechEvents.front(); gSpeechEvents.pop_front(); return true; }
    std::string Backend() override {
        static double last = -10; static std::string cached = "none"; double now = Platform::NowSeconds();
        if (now - last > 2) { last = now; JNIEnv* e = Env(); jmethodID id = e->GetStaticMethodID(speechBridge, "backend", "()Ljava/lang/String;"); jstring s = (jstring)e->CallStaticObjectMethod(speechBridge, id); if (e->ExceptionCheck()) e->ExceptionClear(); cached = s ? JStr(e, s) : "none"; if (s) e->DeleteLocalRef(s); }
        return cached;
    }
    bool MicPermitted() override { return CallZ("micPermitted"); }
    void RequestMic() override { Call("requestMic"); }
    float InputLevel() override { JNIEnv* e = Env(); jmethodID id = e->GetStaticMethodID(speechBridge, "level", "()F"); float v = e->CallStaticFloatMethod(speechBridge, id); if (e->ExceptionCheck()) { e->ExceptionClear(); return 0; } return v; }
    void PickKeyFile() override { Call("pickKeyFile"); }
    bool HasKey() override { return CallZ("hasKey"); }
};
ISpeech* CreateAndroidSpeech() {
    static AndroidSpeech s;
    JNIEnv* e = Env(); JNINativeMethod m[] = {{(char*)"nativeEvent", (char*)"(ILjava/lang/String;)V", (void*)CD_SpeechEvent}};
    e->RegisterNatives(speechBridge, m, 1); if (e->ExceptionCheck()) e->ExceptionClear();
    return &s;
}

// ---------------------------------------------------------------- microphone for recordings (opt-in)
static AAudioStream* gMic = nullptr; static std::mutex gMicMtx; static std::deque<int16_t> gMicBuf;
static aaudio_data_callback_result_t MicCb(AAudioStream*, void*, void* data, int32_t n) {
    std::lock_guard<std::mutex> l(gMicMtx); const int16_t* s = (const int16_t*)data; gMicBuf.insert(gMicBuf.end(), s, s + n);
    while (gMicBuf.size() > 48000) gMicBuf.pop_front();
    return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
void MicCaptureSet(bool on) {
    if (on == (gMic != nullptr)) return;
    if (!on) { AAudioStream_requestStop(gMic); AAudioStream_close(gMic); gMic = nullptr; std::lock_guard<std::mutex> l(gMicMtx); gMicBuf.clear(); return; }
    AAudioStreamBuilder* b; if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
    AAudioStreamBuilder_setDirection(b, AAUDIO_DIRECTION_INPUT); AAudioStreamBuilder_setSampleRate(b, 48000);
    AAudioStreamBuilder_setChannelCount(b, 1); AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setInputPreset(b, AAUDIO_INPUT_PRESET_VOICE_RECOGNITION);
    AAudioStreamBuilder_setDataCallback(b, MicCb, nullptr);
    if (AAudioStreamBuilder_openStream(b, &gMic) != AAUDIO_OK) gMic = nullptr; else AAudioStream_requestStart(gMic);
    AAudioStreamBuilder_delete(b);
}
int MicCaptureRead(int16_t* mono, int frames) {
    std::lock_guard<std::mutex> l(gMicMtx); int n = std::min<int>(frames, (int)gMicBuf.size());
    for (int i = 0; i < n; i++) { mono[i] = gMicBuf.front(); gMicBuf.pop_front(); }
    return n;
}
