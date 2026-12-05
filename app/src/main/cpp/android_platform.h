// Cheet's Demise — Android glue shared by android_main.cpp and android_media.cpp
#pragma once
#include "core.h"
#include <jni.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/asset_manager.h>
#include <atomic>
#include <mutex>

struct Renderer;
struct Mixer;

namespace AndroidEnv {
extern JavaVM* vm;
extern jobject activity;              // global ref to the NativeActivity (MainActivity)
extern jclass mediaBridge, speechBridge;
extern AAssetManager* assets;
extern std::string dataDir;
extern EGLDisplay display; extern EGLConfig config; extern EGLContext context; extern EGLSurface pbuffer;
extern Renderer* renderer;
JNIEnv* Env();                        // attaches the calling thread if needed
void Detach();                        // detach a thread that Env() attached (worker threads)
std::string JStr(JNIEnv* e, jstring s);
}

// Factory/services implemented in android_media.cpp
IMediaSaver* CreateAndroidMedia();
IRecorderFactory* CreateAndroidRecorders();
ISpeech* CreateAndroidSpeech();
// microphone capture for the "record my microphone" option (AAudio input), mixed only into recordings
void MicCaptureSet(bool on);
int MicCaptureRead(int16_t* mono, int frames);
