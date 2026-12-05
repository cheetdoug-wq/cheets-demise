// Cheet's Demise — core math, logging and platform service interfaces.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>

#ifdef __ANDROID__
#include <android/log.h>
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "CheetsDemise", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "CheetsDemise", __VA_ARGS__)
#else
#include <cstdio>
#define LOGI(...) (fprintf(stdout, "[I] " __VA_ARGS__), fputc('\n', stdout))
#define LOGE(...) (fprintf(stderr, "[E] " __VA_ARGS__), fputc('\n', stderr))
#endif

constexpr float PI = 3.14159265358979f;
inline float Deg(float r) { return r * 180.f / PI; }
inline float Rad(float d) { return d * PI / 180.f; }
inline float Clamp(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float Saturate(float v) { return Clamp(v, 0.f, 1.f); }
inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float Smooth(float t) { t = Saturate(t); return t * t * (3 - 2 * t); }
// frame-rate independent exponential approach factor
inline float Damp(float rate, float dt) { return 1.f - std::exp(-rate * dt); }

struct Vec2 { float x = 0, y = 0; };
struct Vec3 {
    float x = 0, y = 0, z = 0;
    Vec3() = default;
    constexpr Vec3(float a, float b, float c) : x(a), y(b), z(c) {}
    Vec3 operator+(const Vec3& o) const { return {x + o.x, y + o.y, z + o.z}; }
    Vec3 operator-(const Vec3& o) const { return {x - o.x, y - o.y, z - o.z}; }
    Vec3 operator*(float s) const { return {x * s, y * s, z * s}; }
    Vec3 operator*(const Vec3& o) const { return {x * o.x, y * o.y, z * o.z}; }
    Vec3 operator/(float s) const { return {x / s, y / s, z / s}; }
    Vec3 operator-() const { return {-x, -y, -z}; }
    Vec3& operator+=(const Vec3& o) { x += o.x; y += o.y; z += o.z; return *this; }
    Vec3& operator-=(const Vec3& o) { x -= o.x; y -= o.y; z -= o.z; return *this; }
    Vec3& operator*=(float s) { x *= s; y *= s; z *= s; return *this; }
    float operator[](int i) const { return (&x)[i]; }
    float& operator[](int i) { return (&x)[i]; }
};
inline float Dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(const Vec3& a, const Vec3& b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float Length(const Vec3& v) { return std::sqrt(Dot(v, v)); }
inline Vec3 Normalize(const Vec3& v) { float l = Length(v); return l > 1e-8f ? v / l : Vec3(0, 0, 0); }
inline Vec3 Lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }
inline Vec3 Flat(const Vec3& v) { return {v.x, 0, v.z}; }
struct Vec4 { float x = 0, y = 0, z = 0, w = 0; };

struct Quat {
    float x = 0, y = 0, z = 0, w = 1;
    static Quat AxisAngle(const Vec3& axis, float a) { Vec3 n = Normalize(axis); float s = std::sin(a * .5f); return {n.x * s, n.y * s, n.z * s, std::cos(a * .5f)}; }
    static Quat Euler(float pitch, float yaw, float roll) { // YXZ order (yaw, then pitch, then roll)
        return AxisAngle({0, 1, 0}, yaw) * AxisAngle({1, 0, 0}, pitch) * AxisAngle({0, 0, 1}, roll);
    }
    Quat operator*(const Quat& q) const {
        return {w * q.x + x * q.w + y * q.z - z * q.y, w * q.y - x * q.z + y * q.w + z * q.x,
                w * q.z + x * q.y - y * q.x + z * q.w, w * q.w - x * q.x - y * q.y - z * q.z};
    }
    Vec3 operator*(const Vec3& v) const { Vec3 u{x, y, z}; Vec3 t = Cross(u, v) * 2.f; return v + t * w + Cross(u, t); }
    Quat Conj() const { return {-x, -y, -z, w}; }
};
inline float Dot(const Quat& a, const Quat& b) { return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w; }
inline Quat Normalize(const Quat& q) { float l = std::sqrt(Dot(q, q)); return l > 0 ? Quat{q.x / l, q.y / l, q.z / l, q.w / l} : Quat{}; }
inline Quat Nlerp(const Quat& a, Quat b, float t) {
    if (Dot(a, b) < 0) b = {-b.x, -b.y, -b.z, -b.w};
    return Normalize(Quat{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t});
}
inline Quat Slerp(const Quat& a, Quat b, float t) {
    float d = Dot(a, b); if (d < 0) { b = {-b.x, -b.y, -b.z, -b.w}; d = -d; }
    if (d > 0.9995f) return Nlerp(a, b, t);
    float th = std::acos(d), s = std::sin(th), wa = std::sin((1 - t) * th) / s, wb = std::sin(t * th) / s;
    return {a.x * wa + b.x * wb, a.y * wa + b.y * wb, a.z * wa + b.z * wb, a.w * wa + b.w * wb};
}
inline float YawOf(const Quat& q) { Vec3 f = q * Vec3(0, 0, -1); return std::atan2(-f.x, -f.z); }
// rotation that maps forward(-Z) to dir with world-up roll-free
inline Quat LookRotation(const Vec3& dir, const Vec3& up = {0, 1, 0}) {
    Vec3 f = Normalize(dir), r = Normalize(Cross(f, up));
    if (Length(r) < 1e-4f) r = {1, 0, 0};
    Vec3 u = Cross(r, f);
    // matrix columns r,u,-f -> quaternion
    float m00 = r.x, m01 = u.x, m02 = -f.x, m10 = r.y, m11 = u.y, m12 = -f.y, m20 = r.z, m21 = u.z, m22 = -f.z;
    float tr = m00 + m11 + m22; Quat q;
    if (tr > 0) { float s = std::sqrt(tr + 1) * 2; q = {(m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s, .25f * s}; }
    else if (m00 > m11 && m00 > m22) { float s = std::sqrt(1 + m00 - m11 - m22) * 2; q = {.25f * s, (m01 + m10) / s, (m02 + m20) / s, (m21 - m12) / s}; }
    else if (m11 > m22) { float s = std::sqrt(1 + m11 - m00 - m22) * 2; q = {(m01 + m10) / s, .25f * s, (m12 + m21) / s, (m02 - m20) / s}; }
    else { float s = std::sqrt(1 + m22 - m00 - m11) * 2; q = {(m02 + m20) / s, (m12 + m21) / s, .25f * s, (m10 - m01) / s}; }
    return Normalize(q);
}
// shortest rotation taking a to b
inline Quat FromTo(const Vec3& a, const Vec3& b) {
    Vec3 u = Normalize(a), v = Normalize(b); float d = Dot(u, v);
    if (d < -0.9999f) { Vec3 ax = Cross({1, 0, 0}, u); if (Length(ax) < 1e-3f) ax = Cross({0, 1, 0}, u); return Quat::AxisAngle(ax, PI); }
    Vec3 c = Cross(u, v); return Normalize(Quat{c.x, c.y, c.z, 1 + d});
}
inline float AngleBetween(const Quat& a, const Quat& b) { float d = std::fabs(Dot(a, b)); return 2.f * std::acos(Clamp(d, 0, 1)); }

struct Pose {
    Vec3 p; Quat q;
    Vec3 operator*(const Vec3& v) const { return p + q * v; }
    Pose operator*(const Pose& o) const { return {p + q * o.p, q * o.q}; }
    Pose Inverse() const { Quat c = q.Conj(); return {c * (-p), c}; }
    Vec3 Fwd() const { return q * Vec3(0, 0, -1); }
    Vec3 Up() const { return q * Vec3(0, 1, 0); }
    Vec3 Right() const { return q * Vec3(1, 0, 0); }
};
inline Pose Lerp(const Pose& a, const Pose& b, float t) { return {Lerp(a.p, b.p, t), Slerp(a.q, b.q, t)}; }

struct Mat4 {
    float m[16]; // column-major
    static Mat4 Identity() { Mat4 r{}; r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1; return r; }
    Mat4 operator*(const Mat4& o) const {
        Mat4 r{};
        for (int c = 0; c < 4; c++) for (int rr = 0; rr < 4; rr++) {
            float s = 0; for (int k = 0; k < 4; k++) s += m[k * 4 + rr] * o.m[c * 4 + k];
            r.m[c * 4 + rr] = s;
        }
        return r;
    }
    static Mat4 FromPose(const Pose& p, const Vec3& s = {1, 1, 1}) {
        Vec3 X = p.q * Vec3(s.x, 0, 0), Y = p.q * Vec3(0, s.y, 0), Z = p.q * Vec3(0, 0, s.z);
        Mat4 r = Identity();
        r.m[0] = X.x; r.m[1] = X.y; r.m[2] = X.z; r.m[4] = Y.x; r.m[5] = Y.y; r.m[6] = Y.z;
        r.m[8] = Z.x; r.m[9] = Z.y; r.m[10] = Z.z; r.m[12] = p.p.x; r.m[13] = p.p.y; r.m[14] = p.p.z;
        return r;
    }
    // asymmetric perspective (OpenXR fov tangents), GL clip space
    static Mat4 Frustum(float tl, float tr, float td, float tu, float n, float f) {
        Mat4 r{}; float w = tr - tl, h = tu - td;
        r.m[0] = 2 / w; r.m[5] = 2 / h; r.m[8] = (tr + tl) / w; r.m[9] = (tu + td) / h;
        r.m[10] = -(f + n) / (f - n); r.m[11] = -1; r.m[14] = -2 * f * n / (f - n);
        return r;
    }
    static Mat4 Perspective(float hfovRad, float aspect, float n, float f) {
        float tx = std::tan(hfovRad * .5f), ty = tx / aspect; return Frustum(-tx, tx, -ty, ty, n, f);
    }
    static Mat4 Ortho(float l, float r_, float b, float t, float n, float f) {
        Mat4 r = Identity(); r.m[0] = 2 / (r_ - l); r.m[5] = 2 / (t - b); r.m[10] = -2 / (f - n);
        r.m[12] = -(r_ + l) / (r_ - l); r.m[13] = -(t + b) / (t - b); r.m[14] = -(f + n) / (f - n); return r;
    }
    Vec4 Mul(const Vec4& v) const {
        return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * v.w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * v.w,
                m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * v.w, m[3] * v.x + m[7] * v.y + m[11] * v.z + m[15] * v.w};
    }
};
inline Mat4 ViewMatrix(const Pose& eye) { return Mat4::FromPose(eye.Inverse()); }

struct Color { float r = 1, g = 1, b = 1, a = 1; };
inline Color Hex(uint32_t h, float a = 1) { return {((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f, a}; }
inline Color Mix(Color a, Color b, float t) { return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t), Lerp(a.a, b.a, t)}; }
inline Color Scale(Color c, float s) { return {c.r * s, c.g * s, c.b * s, c.a}; }

// deterministic hash noise
inline float Hash1(float x) { float s = std::sin(x * 127.1f) * 43758.5453f; return s - std::floor(s); }
inline float Hash3(const Vec3& p) { return Hash1(p.x * 1.7f + p.y * 9.2f + p.z * 3.1f); }

// ---------- platform services (implemented per platform) ----------
namespace Platform {
bool LoadAsset(const std::string& path, std::vector<uint8_t>& out);
std::string DataDir();                      // private persistent dir for settings
double NowSeconds();
std::string LocalTimestamp();               // "2026-12-05_14-03-22"
}

// Shared media saving (MediaStore on Android, ./captures on desktop). Callbacks run on the main thread.
struct MediaResult { bool ok = false; std::string displayPath; std::string error; };
struct IMediaSaver {
    virtual ~IMediaSaver() = default;
    // RGBA8 top-down pixels. Writes JPEG to Pictures/Cheets Demise.
    virtual void SavePhoto(const std::string& name, int w, int h, std::vector<uint8_t>&& rgba, std::function<void(MediaResult)> done) = 0;
    virtual int64_t FreeBytes() = 0;
};

// One recorded clip. Video frames come from a GL texture; audio from the game mixer tap.
struct IClipRecorder {
    virtual ~IClipRecorder() = default;
    virtual bool Begin(const std::string& name, int w, int h, int fps, int sampleRate, std::string& err) = 0;
    virtual void SubmitFrame(unsigned glTexture, double t) = 0;   // called on GL thread with context current
    virtual void SubmitAudio(const int16_t* stereo, int frames) = 0; // any thread
    virtual void End(std::function<void(MediaResult)> done) = 0;  // finalises asynchronously
    virtual bool Failed(std::string* why) = 0;                      // e.g. storage full mid-clip
};
struct IRecorderFactory { virtual ~IRecorderFactory() = default; virtual IClipRecorder* Create() = 0; };

// Speech: push-to-talk recognition. Results delivered on main thread via Poll().
enum class SpeechState { Unavailable, Idle, Listening, Processing };
struct SpeechEvent { enum Kind { Partial, Final, Error, NoMatch } kind; std::string text; };
struct ISpeech {
    virtual ~ISpeech() = default;
    virtual void Start() = 0;
    virtual void Stop() = 0;      // end of utterance -> Final/Error later
    virtual void Cancel() = 0;
    virtual bool Poll(SpeechEvent& e) = 0;
    virtual std::string Backend() = 0;   // "Android", "Wit.ai", "none"
    virtual bool MicPermitted() = 0;
    virtual void RequestMic() = 0;
    virtual float InputLevel() = 0;      // 0..1 for the test meter
    virtual void PickKeyFile() = 0;      // opens system file picker for wit token
    virtual bool HasKey() = 0;
};
