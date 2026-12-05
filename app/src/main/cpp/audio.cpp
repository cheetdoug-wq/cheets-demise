#include "audio.h"

static bool ParseWav(const std::vector<uint8_t>& b, Sound& s) {
    if (b.size() < 44 || memcmp(b.data(), "RIFF", 4) || memcmp(b.data() + 8, "WAVE", 4)) return false;
    size_t p = 12; int ch = 1, bits = 16;
    while (p + 8 <= b.size()) {
        uint32_t sz; memcpy(&sz, &b[p + 4], 4);
        if (!memcmp(&b[p], "fmt ", 4)) { uint16_t c, bt; uint32_t r; memcpy(&c, &b[p + 10], 2); memcpy(&r, &b[p + 12], 4); memcpy(&bt, &b[p + 22], 2); ch = c; s.rate = (int)r; bits = bt; }
        else if (!memcmp(&b[p], "data", 4)) {
            if (bits != 16) return false;
            size_t n = std::min<size_t>(sz, b.size() - p - 8) / 2 / ch;
            s.data.resize(n);
            const int16_t* d = (const int16_t*)&b[p + 8];
            for (size_t i = 0; i < n; i++) s.data[i] = d[i * ch] / 32768.f;
            return true;
        }
        p += 8 + sz + (sz & 1);
    }
    return false;
}

const Sound* SoundBank::Get(const std::string& n) {
    auto it = sounds.find(n); if (it != sounds.end()) return it->second.data.empty() ? nullptr : &it->second;
    std::vector<uint8_t> b; Sound s;
    if (!Platform::LoadAsset(n + ".wav", b) || !ParseWav(b, s)) { LOGE("missing sound %s", n.c_str()); sounds[n] = Sound{}; return nullptr; }
    auto& r = sounds[n] = std::move(s); return &r;
}

VoiceId Mixer::Play(const std::string& name, const PlayParams& p) {
    const Sound* s = bank.Get(name); if (!s) return 0;
    std::lock_guard<std::mutex> l(m);
    if (voices.size() >= 48) { // steal the quietest non-looping voice
        auto it = std::min_element(voices.begin(), voices.end(), [](const Voice& a, const Voice& b) { return (a.p.loop ? 9 : a.p.gain * a.fade) < (b.p.loop ? 9 : b.p.gain * b.fade); });
        if (it->p.loop) return 0; voices.erase(it);
    }
    Voice v; v.id = next++; v.s = s; v.p = p; v.cursor = p.startOffset * s->rate;
    if (p.fadeIn > 0) { v.fade = 0; v.fadeTarget = 1; v.fadeRate = 1.f / (p.fadeIn * kRate); }
    voices.push_back(v); return v.id;
}
void Mixer::Stop(VoiceId id, float fade) { std::lock_guard<std::mutex> l(m); if (auto* v = Find(id)) { v->fadeTarget = 0; v->fadeRate = 1.f / (std::max(fade, 0.005f) * kRate); } }
void Mixer::SetPos(VoiceId id, const Vec3& p) { std::lock_guard<std::mutex> l(m); if (auto* v = Find(id)) v->p.pos = p; }
void Mixer::SetGain(VoiceId id, float g) { std::lock_guard<std::mutex> l(m); if (auto* v = Find(id)) v->p.gain = g; }
void Mixer::SetPitch(VoiceId id, float p) { std::lock_guard<std::mutex> l(m); if (auto* v = Find(id)) v->p.pitch = p; }
void Mixer::SetOcclusion(VoiceId id, float o) { std::lock_guard<std::mutex> l(m); if (auto* v = Find(id)) v->occl = o; }
bool Mixer::Playing(VoiceId id) { std::lock_guard<std::mutex> l(m); return Find(id) != nullptr; }
float Mixer::Level(VoiceId id) { std::lock_guard<std::mutex> l(m); auto* v = Find(id); return v ? v->rms : 0; }
float Mixer::Progress(VoiceId id) { std::lock_guard<std::mutex> l(m); auto* v = Find(id); return v ? v->played : -1; }

void Mixer::Render(float* out, int frames) {
    memset(out, 0, sizeof(float) * frames * 2);
    {
        std::lock_guard<std::mutex> l(m);
        Pose inv = listener.Inverse();
        for (auto& v : voices) {
            float gL = 1, gR = 1, cutoff = 1; // cutoff: one-pole coefficient (1 = bypass)
            float g = v.p.gain * busGain[v.p.bus] * master;
            if (v.p.spatial) {
                Vec3 rel = inv * v.p.pos; float d = Length(rel);
                float att = v.p.minDist / std::max(v.p.minDist, d); att *= 1.f - Saturate((d - v.p.maxDist * .7f) / (v.p.maxDist * .3f));
                Vec3 dir = d > 1e-3f ? rel / d : Vec3(0, 0, -1);
                float pan = Clamp(dir.x, -1, 1); // -1 left, +1 right
                float behind = Saturate(dir.z);  // +z is behind the listener
                gL = std::sqrt(.5f * (1 - pan * .85f)); gR = std::sqrt(.5f * (1 + pan * .85f));
                g *= att * (1.f - behind * .25f);
                cutoff = Clamp(1.f - v.occl * .9f - behind * .3f - Saturate(d / 40.f) * .3f, 0.06f, 1.f);
            }
            float tgL = g * gL, tgR = g * gR;
            if (!v.init) { v.gainL = tgL; v.gainR = tgR; v.init = true; }
            const auto& data = v.s->data; double step = (double)v.s->rate / kRate * v.p.pitch; size_t n = data.size();
            float sumsq = 0;
            for (int i = 0; i < frames; i++) {
                if (v.cursor >= n) { if (v.p.loop) v.cursor -= n; else { v.fade = 0; v.fadeTarget = 0; break; } }
                size_t i0 = (size_t)v.cursor; float fr = (float)(v.cursor - i0);
                float s = data[i0] + (data[(i0 + 1) % n] - data[i0]) * fr;
                v.cursor += step;
                if (v.fadeRate > 0) { v.fade += (v.fadeTarget > v.fade ? 1 : -1) * v.fadeRate; if ((v.fadeTarget >= 1 && v.fade >= 1) || (v.fadeTarget <= 0 && v.fade <= 0)) { v.fade = v.fadeTarget; v.fadeRate = 0; } }
                v.gainL += (tgL - v.gainL) * .002f; v.gainR += (tgR - v.gainR) * .002f;
                s *= v.fade; sumsq += s * s;
                v.lpL += (s - v.lpL) * cutoff; v.lpR += (s - v.lpR) * std::min(1.f, cutoff * 1.1f);
                out[i * 2] += v.lpL * v.gainL; out[i * 2 + 1] += v.lpR * v.gainR;
            }
            v.rms = std::sqrt(sumsq / std::max(1, frames)); v.played += (float)frames / kRate;
        }
        voices.erase(std::remove_if(voices.begin(), voices.end(), [](const Voice& v) { return v.fade <= 0 && v.fadeTarget <= 0; }), voices.end());
    }
    float peak = 0;
    for (int i = 0; i < frames * 2; i++) { float x = out[i]; x = x / (1.f + std::fabs(x) * .25f); out[i] = Clamp(x, -1, 1); peak = std::max(peak, std::fabs(x)); }
    outLevel.store(peak);
    if (tap) {
        tapBuf.resize(frames * 2);
        for (int i = 0; i < frames * 2; i++) tapBuf[i] = (int16_t)(out[i] * 32000.f);
        if (micTap) { micBuf.assign(frames, 0); micTap(micBuf.data(), frames); for (int i = 0; i < frames; i++) for (int c = 0; c < 2; c++) tapBuf[i * 2 + c] = (int16_t)Clamp(tapBuf[i * 2 + c] + micBuf[i] * .8f, -32767, 32767); }
        tap(tapBuf.data(), frames);
    }
}
