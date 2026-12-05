// Cheet's Demise — software mixer with simple binaural spatialisation and per-bus volumes
#pragma once
#include "core.h"
#include <mutex>
#include <unordered_map>
#include <atomic>

enum Bus { B_SFX = 0, B_AMBIENCE, B_NPC, B_UI, B_COUNT };

struct Sound { std::vector<float> data; int rate = 48000; float Duration() const { return (float)data.size() / rate; } };

struct SoundBank {
    std::unordered_map<std::string, Sound> sounds;
    const Sound* Get(const std::string& n);   // loads assets/<n>.wav on first use
};

using VoiceId = uint32_t;
struct PlayParams {
    Vec3 pos; bool spatial = true; float gain = 1, pitch = 1; bool loop = false; Bus bus = B_SFX;
    float minDist = 0.6f, maxDist = 25.f; float startOffset = 0; float fadeIn = 0;
};

struct Mixer {
    static constexpr int kRate = 48000;
    SoundBank bank;
    float busGain[B_COUNT] = {1, 1, 1, 1}; float master = 1;
    std::function<void(const int16_t*, int)> tap;      // gameplay audio for recording (stereo int16)
    std::function<void(int16_t*, int)> micTap;          // optional mic mix for recordings (fills mono)

    VoiceId Play(const std::string& sound, const PlayParams& p);
    void Stop(VoiceId v, float fade = 0.05f);
    void SetPos(VoiceId v, const Vec3& p);
    void SetGain(VoiceId v, float g);
    void SetPitch(VoiceId v, float p);
    void SetOcclusion(VoiceId v, float o);   // 0 clear .. 1 fully muffled
    bool Playing(VoiceId v);
    float Level(VoiceId v);                  // recent RMS of a voice (lip flap)
    float Progress(VoiceId v);               // seconds played
    void SetListener(const Pose& head) { std::lock_guard<std::mutex> l(m); listener = head; }
    void Render(float* stereo, int frames);  // audio thread
    float OutputLevel() const { return outLevel.load(); }
private:
    struct Voice {
        VoiceId id; const Sound* s; PlayParams p; double cursor = 0; float fade = 1, fadeTarget = 1, fadeRate = 0;
        float occl = 0, lpL = 0, lpR = 0, gainL = 0, gainR = 0, rms = 0; bool init = false; float played = 0;
    };
    std::mutex m; std::vector<Voice> voices; Pose listener{}; VoiceId next = 1;
    std::atomic<float> outLevel{0};
    std::vector<float> scratch; std::vector<int16_t> tapBuf, micBuf;
    Voice* Find(VoiceId v) { for (auto& x : voices) if (x.id == v) return &x; return nullptr; }
};
