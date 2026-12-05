// Cheet's Demise — rendering (GLES 3.2, single-pass multiview for the headset)
#pragma once
#include "core.h"
#include <GLES3/gl32.h>
#include <GLES2/gl2ext.h>
#include <memory>
#include <unordered_map>

// Material ids interpreted by the uber shader (procedural detail, no texture fetches)
enum Mat : uint8_t {
    M_PLAIN = 0, M_TILE, M_PAVEMENT, M_PAINTED, M_RUBBER, M_FABRIC, M_GLASS, M_WOOD, M_SCREEN,
    M_CONCRETE, M_SKIN, M_PUDDLE, M_NEON, M_PHOTO, M_GLOW, M_PAPER, M_METAL, M_HAIR, M_GRATE, M_LINE
};

struct Vertex {
    float px, py, pz;
    int8_t nx, ny, nz, nw;
    uint8_t r, g, b, ao;          // albedo + ambient occlusion
    uint8_t rough, metal, emit, mat;
    uint8_t br, bg, bb, wear;     // baked static light, edge wear
    uint8_t bone, group, s0, s1;  // rigid-skin bone index, deform group
};
static_assert(sizeof(Vertex) == 32, "vertex layout");

struct Surf { // material description used while building meshes
    Color c{0.7f, 0.7f, 0.7f, 1}; float rough = 0.7f, metal = 0, emit = 0; Mat mat = M_PLAIN; float wear = 0;
};
inline Surf S(uint32_t hex, Mat m = M_PLAIN, float rough = 0.7f, float metal = 0, float emit = 0, float wear = 0) {
    Surf s; s.c = Hex(hex); s.mat = m; s.rough = rough; s.metal = metal; s.emit = emit; s.wear = wear; return s;
}

struct MeshBuilder {
    std::vector<Vertex> v; std::vector<uint32_t> idx;
    uint8_t bone = 0, group = 0;
    float maxCell = 0;            // >0: subdivide quads so static lighting can be baked per vertex
    Pose xf{};                    // transform applied to added geometry
    uint32_t Add(const Vec3& p, const Vec3& n, const Surf& s, float ao = 1);
    void Tri(uint32_t a, uint32_t b, uint32_t c) { idx.push_back(a); idx.push_back(b); idx.push_back(c); }
    void Quad(const Vec3& o, const Vec3& u, const Vec3& w, const Surf& s, bool flip = false); // o, o+u, o+u+w, o+w
    void Box(const Vec3& c, const Vec3& half, const Surf& s, const Quat& q = {}, unsigned faceMask = 63);
    void RoundBox(const Vec3& c, const Vec3& half, float r, const Surf& s, const Quat& q = {}, int seg = 3);
    void Cylinder(const Vec3& a, const Vec3& b, float r0, float r1, const Surf& s, int seg = 16, bool caps = true);
    void Capsule(const Vec3& a, const Vec3& b, float r, const Surf& s, int seg = 12);
    void Sphere(const Vec3& c, float r, const Surf& s, int seg = 12, Vec3 scale = {1, 1, 1});
    void Torus(const Vec3& c, const Vec3& axis, float R, float r, const Surf& s, int seg = 24, int side = 8, float arc = 2 * PI);
    void Tube(const std::vector<Vec3>& pts, float r, const Surf& s, int side = 6);
    void Append(const MeshBuilder& o);
    void Clear() { v.clear(); idx.clear(); }
};

struct Mesh {
    GLuint vao = 0, vbo = 0, ibo = 0; int count = 0; bool dynamic = false;
    Vec3 bmin, bmax;
    std::vector<Vertex> cpu;      // kept for meshes that deform on the CPU (dents)
    void Upload(const MeshBuilder& b, bool keepCpu = false, bool dyn = false);
    void UpdateVertices();        // re-upload cpu[]
    void Draw() const;
    ~Mesh();
};
using MeshPtr = std::shared_ptr<Mesh>;

struct Light { Vec3 pos; Color color; float range = 6; Vec3 dir{0, -1, 0}; float cosOuter = -2; float cosInner = -1; };

struct DrawItem {
    const Mesh* mesh = nullptr; Mat4 model; const Mat4* bones = nullptr; int boneCount = 0;
    Color tint{1, 1, 1, 1}; Vec3 ambient{0, 0, 0}; Vec4 deform{0, 0, 0, 0}; Vec4 deform2{0, 0, 0, 0}; bool dynamicLit = true;
    bool transparent = false; float sortKey = 0; bool mirrored = false;
};

struct Font {
    struct G { float x, y, w, h, xo, yo, adv; };
    std::unordered_map<uint32_t, G> glyphs; float em = 32, asc = 30; GLuint tex = 0; int tw = 1, th = 1;
    bool Load();
    float Width(const std::string& s, float size) const;
};

struct TextItem { std::string text; Pose pose; float size; Color color; int align; float maxWidth; bool overlay; };
struct QuadItem { Pose pose; float w, h; Color color; bool overlay; GLuint tex = 0; float radius = 0; };

struct View { Mat4 viewProj[2]; Vec3 eye[2]; int count = 1; };

struct Renderer {
    GLuint prog[2] = {0, 0}, textProg[2] = {0, 0}, quadProg[2] = {0, 0}, rainProg[2] = {0, 0}, vignetteProg[2] = {0, 0}, blitProg = 0;
    Font font; GLuint textVao = 0, textVbo = 0, quadVao = 0, quadVbo = 0, rainVao = 0, rainVbo = 0;
    std::vector<DrawItem> opaque, transp; std::vector<TextItem> texts; std::vector<QuadItem> quads;
    std::vector<Light> lights; Color fogColor{0.02f, 0.025f, 0.04f, 1}; float fogDensity = 0.02f;
    Vec3 hemiSky{0.05f, 0.06f, 0.09f}, hemiGround{0.02f, 0.02f, 0.02f};
    float time = 0, neonFlicker = 1, rainAmount = 1, wetness = 0;
    int maxLights = 8; bool drawRain = true;
    Vec3 rainCenter; GLuint skipTex = 0;

    bool Init(bool multiviewAvailable);
    void BeginFrame() { opaque.clear(); transp.clear(); texts.clear(); quads.clear(); }
    void Add(const DrawItem& d) { (d.transparent ? transp : opaque).push_back(d); }
    void Text(const std::string& s, const Pose& p, float size, Color c = {1, 1, 1, 1}, int align = 0, float maxW = 0, bool overlay = false) {
        texts.push_back({s, p, size, c, align, maxW, overlay});
    }
    void Panel(const Pose& p, float w, float h, Color c, bool overlay = false, GLuint tex = 0, float radius = 0) { quads.push_back({p, w, h, c, overlay, tex, radius}); }
    // multiview=true renders both eyes in one pass (view.count==2)
    void Render(const View& view, bool multiview, bool lowCost, float vignette);
    void Blit(GLuint tex, float x0, float y0, float x1, float y1);
private:
    void DrawList(std::vector<DrawItem>& list, int pv, const View& view, bool lowCost);
    void DrawRain(int pv, const View& view);
    void DrawTextAndQuads(int pv, const View& view, bool overlay);
    void SetLights(GLuint p, bool lowCost);
};

struct RenderTarget {
    GLuint fbo = 0, color = 0, depth = 0; int w = 0, h = 0;
    bool Create(int w, int h);
    void Destroy();
};

GLuint CompileProgram(const char* vs, const char* fs, const char* defines);
std::vector<std::string> WrapText(const Font& f, const std::string& s, float size, float maxW);
