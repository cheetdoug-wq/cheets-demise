#include "gfx.h"
#include "stb_image.h"
#include <sstream>

#ifndef GL_OVR_multiview
typedef void (*PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC)(GLenum, GLenum, GLuint, GLint, GLint, GLsizei);
#endif

static uint8_t U8(float v) { return (uint8_t)Clamp(v * 255.f + .5f, 0, 255); }
static int8_t S8(float v) { return (int8_t)Clamp(v * 127.f, -127, 127); }

// ----------------------------------------------------------------- MeshBuilder
uint32_t MeshBuilder::Add(const Vec3& p0, const Vec3& n0, const Surf& s, float ao) {
    Vec3 p = xf * p0, n = Normalize(xf.q * n0);
    Vertex x{};
    x.px = p.x; x.py = p.y; x.pz = p.z; x.nx = S8(n.x); x.ny = S8(n.y); x.nz = S8(n.z);
    x.r = U8(s.c.r); x.g = U8(s.c.g); x.b = U8(s.c.b); x.ao = U8(ao);
    x.rough = U8(s.rough); x.metal = U8(s.metal); x.emit = U8(s.emit); x.mat = s.mat;
    x.wear = U8(s.wear); x.bone = bone; x.group = group;
    v.push_back(x); return (uint32_t)v.size() - 1;
}
void MeshBuilder::Quad(const Vec3& o, const Vec3& u, const Vec3& w, const Surf& s, bool flip) {
    Vec3 n = Normalize(Cross(u, w)); if (flip) n = -n;
    int nu = 1, nw = 1;
    if (maxCell > 0) { nu = std::max(1, (int)std::ceil(Length(u) / maxCell)); nw = std::max(1, (int)std::ceil(Length(w) / maxCell)); nu = std::min(nu, 40); nw = std::min(nw, 40); }
    uint32_t base = (uint32_t)v.size();
    for (int j = 0; j <= nw; j++) for (int i = 0; i <= nu; i++) Add(o + u * (float(i) / nu) + w * (float(j) / nw), n, s);
    for (int j = 0; j < nw; j++) for (int i = 0; i < nu; i++) {
        uint32_t a = base + j * (nu + 1) + i, b = a + 1, c = a + nu + 2, d = a + nu + 1;
        if (!flip) { Tri(a, b, c); Tri(a, c, d); } else { Tri(a, c, b); Tri(a, d, c); }
    }
}
void MeshBuilder::Box(const Vec3& c, const Vec3& h, const Surf& s, const Quat& q, unsigned mask) {
    Vec3 X = q * Vec3(h.x, 0, 0), Y = q * Vec3(0, h.y, 0), Z = q * Vec3(0, 0, h.z);
    // +X -X +Y -Y +Z -Z
    if (mask & 1) Quad(c + X - Y + Z, -Z * 2, Y * 2, s);
    if (mask & 2) Quad(c - X - Y - Z, Z * 2, Y * 2, s);
    if (mask & 4) Quad(c - X + Y + Z, X * 2, -Z * 2, s);
    if (mask & 8) Quad(c - X - Y - Z, X * 2, Z * 2, s);
    if (mask & 16) Quad(c - X - Y + Z, X * 2, Y * 2, s);
    if (mask & 32) Quad(c + X - Y - Z, -X * 2, Y * 2, s);
}
void MeshBuilder::RoundBox(const Vec3& c, const Vec3& h, float r, const Surf& s, const Quat& q, int seg) {
    // superellipsoid-like: sphere mapped onto box with rounded edges
    r = std::min(r, std::min(h.x, std::min(h.y, h.z)));
    Vec3 inner{h.x - r, h.y - r, h.z - r};
    int N = seg * 4; uint32_t base = (uint32_t)v.size();
    for (int j = 0; j <= N; j++) {
        float th = PI * j / N;
        for (int i = 0; i <= N; i++) {
            float ph = 2 * PI * i / N;
            Vec3 n{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
            Vec3 core{n.x > 0 ? inner.x : -inner.x, n.y > 0 ? inner.y : -inner.y, n.z > 0 ? inner.z : -inner.z};
            // snap normals to faces when far from edges for flatter sides
            Add(c + q * (core + n * r), q * n, s);
        }
    }
    for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) {
        uint32_t a = base + j * (N + 1) + i, b = a + 1, d = a + N + 1, e = d + 1;
        Tri(a, e, b); Tri(a, d, e);
    }
}
void MeshBuilder::Cylinder(const Vec3& a, const Vec3& b, float r0, float r1, const Surf& s, int seg, bool caps) {
    Vec3 ax = Normalize(b - a), t = Normalize(Cross(ax, std::fabs(ax.y) < .9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0))), bt = Cross(ax, t);
    uint32_t base = (uint32_t)v.size();
    float slope = (r0 - r1) / std::max(1e-4f, Length(b - a));
    for (int i = 0; i <= seg; i++) {
        float an = 2 * PI * i / seg; Vec3 d = t * std::cos(an) + bt * std::sin(an);
        Vec3 n = Normalize(d + ax * slope);
        Add(a + d * r0, n, s); Add(b + d * r1, n, s);
    }
    for (int i = 0; i < seg; i++) { uint32_t k = base + i * 2; Tri(k, k + 2, k + 1); Tri(k + 1, k + 2, k + 3); }
    if (caps) for (int e = 0; e < 2; e++) {
        Vec3 c = e ? b : a; float r = e ? r1 : r0; Vec3 n = e ? ax : -ax; if (r <= 0) continue;
        uint32_t cb = Add(c, n, s);
        for (int i = 0; i <= seg; i++) { float an = 2 * PI * i / seg; Add(c + (t * std::cos(an) + bt * std::sin(an)) * r, n, s); }
        for (int i = 0; i < seg; i++) { if (e) Tri(cb, cb + 1 + i, cb + 2 + i); else Tri(cb, cb + 2 + i, cb + 1 + i); }
    }
}
void MeshBuilder::Sphere(const Vec3& c, float r, const Surf& s, int seg, Vec3 sc) {
    uint32_t base = (uint32_t)v.size(); int N = seg;
    for (int j = 0; j <= N; j++) {
        float th = PI * j / N;
        for (int i = 0; i <= 2 * N; i++) {
            float ph = PI * i / N; Vec3 n{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
            Add(c + Vec3(n.x * sc.x, n.y * sc.y, n.z * sc.z) * r, Normalize(Vec3(n.x / sc.x, n.y / sc.y, n.z / sc.z)), s);
        }
    }
    for (int j = 0; j < N; j++) for (int i = 0; i < 2 * N; i++) {
        uint32_t a = base + j * (2 * N + 1) + i, b = a + 1, d = a + 2 * N + 1, e = d + 1;
        Tri(a, e, b); Tri(a, d, e);
    }
}
void MeshBuilder::Capsule(const Vec3& a, const Vec3& b, float r, const Surf& s, int seg) {
    Vec3 ax = b - a; float L = Length(ax); Vec3 d = L > 1e-5f ? ax / L : Vec3(0, 1, 0);
    Quat q = FromTo({0, 1, 0}, d); uint32_t base = (uint32_t)v.size(); int H = seg / 2;
    int rows = 0;
    for (int hemi = 0; hemi < 2; hemi++) for (int j = 0; j <= H; j++) {
        float th = hemi == 0 ? (PI * .5f) * j / H : PI * .5f + (PI * .5f) * j / H;
        Vec3 off = hemi == 0 ? Vec3(0, L, 0) : Vec3(0, 0, 0);
        for (int i = 0; i <= seg; i++) {
            float ph = 2 * PI * i / seg; Vec3 n{std::sin(th) * std::cos(ph), std::cos(th), std::sin(th) * std::sin(ph)};
            Add(a + q * (off + n * r), q * n, s);
        }
        rows++;
    }
    for (int j = 0; j < rows - 1; j++) for (int i = 0; i < seg; i++) {
        uint32_t k = base + j * (seg + 1) + i, k2 = k + seg + 1;
        Tri(k, k2 + 1, k + 1); Tri(k, k2, k2 + 1);
    }
}
void MeshBuilder::Torus(const Vec3& c, const Vec3& axis, float R, float r, const Surf& s, int seg, int side, float arc) {
    Vec3 ax = Normalize(axis), t = Normalize(Cross(ax, std::fabs(ax.y) < .9f ? Vec3(0, 1, 0) : Vec3(1, 0, 0))), bt = Cross(ax, t);
    uint32_t base = (uint32_t)v.size();
    for (int i = 0; i <= seg; i++) {
        float u = arc * i / seg; Vec3 d = t * std::cos(u) + bt * std::sin(u);
        for (int j = 0; j <= side; j++) {
            float w = 2 * PI * j / side; Vec3 n = d * std::cos(w) + ax * std::sin(w);
            Add(c + d * R + n * r, n, s);
        }
    }
    for (int i = 0; i < seg; i++) for (int j = 0; j < side; j++) {
        uint32_t a = base + i * (side + 1) + j, b = a + side + 1;
        Tri(a, b, a + 1); Tri(a + 1, b, b + 1);
    }
}
void MeshBuilder::Tube(const std::vector<Vec3>& pts, float r, const Surf& s, int side) {
    if (pts.size() < 2) return;
    uint32_t base = (uint32_t)v.size(); Vec3 prevT{0, 1, 0};
    for (size_t i = 0; i < pts.size(); i++) {
        Vec3 dir = Normalize(i + 1 < pts.size() ? pts[i + 1] - pts[i] : pts[i] - pts[i - 1]);
        Vec3 t = Normalize(Cross(dir, prevT)); if (Length(t) < .1f) t = Normalize(Cross(dir, {1, 0, 0}));
        Vec3 bt = Cross(t, dir); prevT = bt;
        for (int j = 0; j <= side; j++) { float a = 2 * PI * j / side; Vec3 n = t * std::cos(a) + bt * std::sin(a); Add(pts[i] + n * r, n, s); }
    }
    for (size_t i = 0; i + 1 < pts.size(); i++) for (int j = 0; j < side; j++) {
        uint32_t a = base + (uint32_t)i * (side + 1) + j, b = a + side + 1;
        Tri(a, b, a + 1); Tri(a + 1, b, b + 1);
    }
}
void MeshBuilder::Append(const MeshBuilder& o) {
    uint32_t base = (uint32_t)v.size(); v.insert(v.end(), o.v.begin(), o.v.end());
    for (auto i : o.idx) idx.push_back(base + i);
}

// ----------------------------------------------------------------- Mesh
void Mesh::Upload(const MeshBuilder& b, bool keepCpu, bool dyn) {
    dynamic = dyn || keepCpu;
    if (!vao) { glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ibo); }
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, b.v.size() * sizeof(Vertex), b.v.data(), dynamic ? GL_DYNAMIC_DRAW : GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, b.idx.size() * 4, b.idx.data(), GL_STATIC_DRAW);
    const GLsizei st = sizeof(Vertex);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, st, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_BYTE, GL_TRUE, st, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)16);
    glEnableVertexAttribArray(3); glVertexAttribPointer(3, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)20);
    glEnableVertexAttribArray(4); glVertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, st, (void*)24);
    glEnableVertexAttribArray(5); glVertexAttribIPointer(5, 4, GL_UNSIGNED_BYTE, st, (void*)28);
    glBindVertexArray(0);
    count = (int)b.idx.size();
    bmin = {1e9f, 1e9f, 1e9f}; bmax = {-1e9f, -1e9f, -1e9f};
    for (auto& x : b.v) { bmin = {std::min(bmin.x, x.px), std::min(bmin.y, x.py), std::min(bmin.z, x.pz)}; bmax = {std::max(bmax.x, x.px), std::max(bmax.y, x.py), std::max(bmax.z, x.pz)}; }
    if (keepCpu) cpu = b.v; else cpu.clear();
}
void Mesh::UpdateVertices() {
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferSubData(GL_ARRAY_BUFFER, 0, cpu.size() * sizeof(Vertex), cpu.data());
}
void Mesh::Draw() const { if (!count) return; glBindVertexArray(vao); glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, 0); }
Mesh::~Mesh() { if (vao) { glDeleteVertexArrays(1, &vao); glDeleteBuffers(1, &vbo); glDeleteBuffers(1, &ibo); } }

// ----------------------------------------------------------------- shaders
static const char* kHeader = R"(#version 300 es
)";
static const char* kVSHead = R"(
#ifdef MULTIVIEW
#extension GL_OVR_multiview2 : require
layout(num_views=2) in;
#define VIEWID gl_ViewID_OVR
#else
#define VIEWID 0u
#endif
precision highp float;
uniform mat4 uVP[2]; uniform vec3 uEye[2];
)";

static const char* kMainVS = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec4 aNrm; layout(location=2) in vec4 aCol;
layout(location=3) in vec4 aPar; layout(location=4) in vec4 aBake; layout(location=5) in uvec4 aExt;
uniform mat4 uModel; uniform mat4 uBones[24]; uniform int uSkin; uniform vec4 uDeform; uniform vec4 uDeform2;
out vec3 vPos; out vec3 vNrm; out vec4 vCol; out vec4 vPar; out vec4 vBake; out vec3 vView; out vec3 vLocal;
void main(){
  vec4 lp = vec4(aPos,1.0); vec3 ln = aNrm.xyz;
  if(uSkin==1){ mat4 B = uBones[aExt.x]; lp = B*lp; ln = mat3(B)*ln; }
  if(uDeform.w > 0.0){ float d = distance(lp.xyz, uDeform.xyz); float f = uDeform.w*exp(-d*d/(uDeform2.w*uDeform2.w)); lp.xyz += uDeform2.xyz*f; }
  vec4 wp = uModel*lp; vPos = wp.xyz; vNrm = mat3(uModel)*ln; vCol = aCol; vPar = aPar; vBake = aBake; vLocal = aPos;
  vView = uEye[VIEWID] - wp.xyz;
  gl_Position = uVP[VIEWID]*wp;
}
)";

static const char* kMainFS = R"(
precision highp float;
in vec3 vPos; in vec3 vNrm; in vec4 vCol; in vec4 vPar; in vec4 vBake; in vec3 vView; in vec3 vLocal;
uniform vec4 uTint; uniform vec3 uAmbient; uniform int uDynLit; uniform int uNumL;
uniform vec4 uLPos[8]; uniform vec4 uLCol[8]; uniform vec4 uLDir[8]; uniform float uLIn[8];
uniform vec3 uFogC; uniform float uFog; uniform float uTime; uniform float uNeon; uniform float uGamma;
uniform vec3 uSky; uniform vec3 uGround; uniform vec4 uSign; uniform float uWet;
out vec4 oCol;
float h3(vec3 p){ p = fract(p*0.3183099+0.1); p *= 17.0; return fract(p.x*p.y*p.z*(p.x+p.y+p.z)); }
float vnoise(vec3 x){ vec3 i=floor(x), f=fract(x); f=f*f*(3.0-2.0*f);
  return mix(mix(mix(h3(i),h3(i+vec3(1,0,0)),f.x),mix(h3(i+vec3(0,1,0)),h3(i+vec3(1,1,0)),f.x),f.y),
             mix(mix(h3(i+vec3(0,0,1)),h3(i+vec3(1,0,1)),f.x),mix(h3(i+vec3(0,1,1)),h3(i+vec3(1,1,1)),f.x),f.y),f.z); }
float fbm(vec3 p){ return 0.55*vnoise(p)+0.3*vnoise(p*2.1)+0.15*vnoise(p*4.3); }
void main(){
  vec3 N = normalize(vNrm); vec3 V = normalize(vView);
  vec3 alb = vCol.rgb*uTint.rgb; float ao = vCol.a; float rough = vPar.x; float metal = vPar.y; float emit = vPar.z*4.0;
  int mat = int(vPar.w*255.0+0.5); float alpha = uTint.a; vec3 P = vPos; float wear = vBake.a;
  vec3 emitCol = alb;
  if(mat==1){ // chipped tile floor
    vec2 g = P.xz/0.3; vec2 f = fract(g); vec2 id = floor(g);
    float grout = step(f.x,0.04)+step(f.y,0.04);
    float tv = h3(vec3(id,1.0)); alb *= 0.85+0.3*tv; if(tv>0.93) alb*=vec3(0.75,0.8,0.85);
    float chip = step(0.86, h3(vec3(id,7.0)))*step(length(f-vec2(h3(vec3(id,3.0)),h3(vec3(id,4.0))))+0.0, 0.16);
    alb = mix(alb, vec3(0.32,0.3,0.27), clamp(grout,0.0,1.0)*0.8); alb = mix(alb, vec3(0.45,0.42,0.38), chip);
    rough = mix(0.35, 0.9, max(clamp(grout,0.0,1.0), chip));
  } else if(mat==2 || mat==11){ // wet pavement / puddle
    float n = fbm(P*vec3(3.0,3.0,3.0)); alb *= 0.7+0.5*n; rough = mix(0.55, 0.22, uWet);
    if(mat==11){ alb *= 0.35; rough = 0.04;
      float rip = sin(length(fract(P.xz*1.7)-0.5)*40.0 - uTime*9.0)*0.5+0.5; N = normalize(N + vec3(rip-0.5,0,0)*0.05); }
  } else if(mat==3){ // worn painted metal
    float n = fbm(P*14.0); float edge = smoothstep(0.62, 0.7, n + wear*0.45);
    alb = mix(alb, vec3(0.5,0.5,0.52), edge); metal = mix(metal, 0.8, edge); rough = mix(rough, 0.35, edge);
    alb *= 0.9+0.2*fbm(P*3.0);
  } else if(mat==4){ alb *= 0.85+0.2*vnoise(P*120.0); }
  else if(mat==5){ float w = sin(P.x*900.0)*sin(P.y*900.0+P.z*900.0); alb *= 0.9+0.08*w; float st = step(0.92, fract((P.y+P.x)*25.0)); alb = mix(alb, alb*1.25, st*0.3); }
  else if(mat==7){ float gr = sin((P.x+fbm(P*4.0)*0.4)*90.0)*0.5+0.5; alb *= 0.8+0.25*gr; }
  else if(mat==9){ alb *= 0.75+0.45*fbm(P*2.3); }
  else if(mat==10){ alb *= 0.95+0.05*vnoise(P*60.0); }
  else if(mat==13){ vec2 c = floor(vLocal.xy*14.0); float k = h3(vec3(c,5.0)); alb = mix(vec3(0.75,0.68,0.55), vec3(0.4+0.4*k,0.45,0.55-0.3*k), 0.6)*0.8; }
  else if(mat==15){ float ln = step(0.85, fract(vLocal.y*38.0)); alb *= 1.0-0.25*ln; float ink = step(0.7, vnoise(vLocal*vec3(90.0,40.0,1.0)))*step(0.6,fract(vLocal.y*38.0)); alb = mix(alb, vec3(0.1,0.15,0.35), ink*0.7); }
  else if(mat==16){ alb *= 0.85+0.2*fbm(P*20.0); }
  else if(mat==17){ alb *= 0.8+0.3*sin(dot(P,vec3(300.0,500.0,200.0))); }
  else if(mat==18){ vec2 g = fract(P.xz*12.0); float hole = step(0.25,g.x)*step(0.25,g.y); alb *= mix(1.0,0.08,hole); }
  else if(mat==19){ alb *= 0.8+0.3*fbm(P*9.0); float worn = step(0.55, fbm(P*6.0)); alb = mix(alb, vec3(0.2), worn*0.6); }
  // lighting
  vec3 irr = vBake.rgb*4.0 + uAmbient + mix(uGround, uSky, N.y*0.5+0.5)*ao;
  if(mat==10){ irr += uAmbient*0.15; }
  vec3 col = alb*irr*ao*(1.0-metal*0.6);
  vec3 F0 = mix(vec3(0.04), alb, metal); float shin = exp2(10.0*(1.0-rough)+1.0);
  if(uDynLit==1){
    for(int i=0;i<8;i++){ if(i>=uNumL) break;
      vec3 Lv = uLPos[i].xyz - P; float d = length(Lv); vec3 L = Lv/d;
      float att = clamp(1.0 - d/uLPos[i].w, 0.0, 1.0); att *= att;
      if(uLDir[i].w > -1.5){ float c = dot(-L, uLDir[i].xyz); att *= smoothstep(uLDir[i].w, uLIn[i], c); }
      float ndl = max(dot(N,L),0.0); vec3 H = normalize(L+V);
      float spec = pow(max(dot(N,H),0.0), shin)*(shin+8.0)/25.0;
      col += uLCol[i].rgb*att*(alb*ndl*(1.0-metal*0.8) + F0*spec*ndl);
    }
  }
  if(mat==2 || mat==11){ // fake wet reflections: sky + neon sign mirrored
    vec3 R = reflect(-V, N); float fres = pow(1.0-max(dot(N,V),0.0), 4.0);
    vec3 env = uSky*0.6;
    if(R.z < -0.05 || R.z > 0.05){ float t = (uSign.z - P.z)/R.z; vec3 hp = P + R*t;
      if(t > 0.0){ vec2 dd = abs(hp.xy - uSign.xy); float inside = (1.0-smoothstep(1.6, 2.2, dd.x))*(1.0-smoothstep(0.2,0.5, abs(dd.y)));
        float lit = step(hp.x, uSign.x+0.2); env += vec3(1.0,0.2,0.35)*inside*lit*uNeon*1.8; } }
    col += env*(0.25+0.75*fres)*(1.0-rough)*(mat==11?1.4:uWet);
  }
  if(mat==12){ emitCol = alb*uNeon; }
  col += emitCol*emit;
  if(mat==6){ float sc = step(0.985, vnoise(P*vec3(200.0,8.0,200.0))); alpha = 0.18 + sc*0.3 + pow(1.0-abs(dot(N,V)),3.0)*0.4; col += vec3(0.05)*sc; }
  if(mat==8){ col = alb*0.15 + vec3(0.02,0.03,0.03); }
  // fog
  float fd = length(vView); float fogF = 1.0 - exp(-fd*uFog); col = mix(col, uFogC, fogF);
  col = col/(1.0+col*0.35); // gentle tone curve
  if(uGamma > 0.5) col = pow(max(col, vec3(0.0)), vec3(1.0/2.2));
  oCol = vec4(col, alpha);
}
)";

static const char* kTextVS = R"(
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec4 aCol;
out vec2 vUV; out vec4 vCol;
void main(){ vUV=aUV; vCol=aCol; gl_Position = uVP[VIEWID]*vec4(aPos,1.0); }
)";
static const char* kTextFS = R"(
precision highp float; in vec2 vUV; in vec4 vCol; uniform sampler2D uTex; uniform float uGamma; uniform int uMode; uniform vec4 uRect; out vec4 oCol;
void main(){
  if(uMode==0){ float d = texture(uTex, vUV).r; float w = max(fwidth(d), 0.02); float a = smoothstep(0.5-w, 0.5+w, d);
    vec3 c = vCol.rgb; if(uGamma>0.5) c = pow(c, vec3(1.0/2.2)); oCol = vec4(c, vCol.a*a); if(oCol.a<0.01) discard; }
  else { vec4 c = vCol; if(uMode==2){ c.rgb *= texture(uTex, vUV).rgb; }
    // rounded corners: uRect = (w, h, radius, 0) in metres, vUV in 0..1
    vec2 p = (vUV-0.5)*uRect.xy; vec2 q = abs(p) - (uRect.xy*0.5 - uRect.z); float d = length(max(q,0.0)) - uRect.z;
    float aa = max(fwidth(d), 1e-4); c.a *= 1.0 - smoothstep(-aa, aa, d);
    if(uGamma>0.5 && uMode!=2) c.rgb = pow(c.rgb, vec3(1.0/2.2)); oCol = c; if(oCol.a<0.01) discard; }
}
)";
static const char* kRainVS = R"(
layout(location=0) in vec4 aSeed; uniform vec3 uCenter; uniform float uTime; uniform vec4 uIndoor[8];
out float vA;
void main(){
  vec3 box = vec3(14.0, 9.0, 14.0);
  vec3 p = aSeed.xyz*box; p.y -= uTime*7.5; p.x -= uTime*0.6;
  p = mod(p - (uCenter - box*0.5), box) + (uCenter - box*0.5);
  p.y += aSeed.w*0.22; vA = 0.18 + 0.12*fract(aSeed.x*31.0);
  bool inside = false;
  for(int i=0;i<4;i++){ vec3 mn = uIndoor[i*2].xyz, mx = uIndoor[i*2+1].xyz; if(all(greaterThan(p,mn)) && all(lessThan(p,mx))) inside = true; }
  if(inside || p.y < 0.0) { gl_Position = vec4(2.0,2.0,2.0,1.0); return; }
  gl_Position = uVP[VIEWID]*vec4(p,1.0);
}
)";
static const char* kRainFS = R"(
precision mediump float; in float vA; uniform float uGamma; out vec4 oCol;
void main(){ oCol = vec4(0.55,0.6,0.7, vA); }
)";
static const char* kVigVS = R"(
layout(location=0) in vec2 aP; out vec2 vP; void main(){ vP=aP; gl_Position=vec4(aP,0.0,1.0); }
)";
static const char* kVigFS = R"(
precision mediump float; in vec2 vP; uniform float uAmt; out vec4 oCol;
void main(){ float r = length(vP); float a = smoothstep(1.0-uAmt*0.55, 1.15-uAmt*0.45, r)*uAmt; oCol = vec4(0.0,0.0,0.0,a); }
)";
static const char* kBlitFS = R"(
precision mediump float; in vec2 vP; uniform sampler2D uTex; uniform vec4 uUV; out vec4 oCol;
void main(){ vec2 uv = mix(uUV.xy, uUV.zw, vP*0.5+0.5); oCol = vec4(texture(uTex, uv).rgb, 1.0); }
)";

static GLuint Compile(GLenum type, const std::string& src) {
    GLuint s = glCreateShader(type); const char* c = src.c_str(); glShaderSource(s, 1, &c, nullptr); glCompileShader(s);
    GLint ok; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, 2048, nullptr, log); LOGE("shader error: %s", log); }
    return s;
}
GLuint CompileProgram(const char* vs, const char* fs, const char* defines) {
    std::string vsrc = std::string(kHeader) + defines + kVSHead + vs;
    std::string fsrc = std::string(kHeader) + defines + (strstr(defines, "MULTIVIEW") ? "#extension GL_OVR_multiview2 : require\n" : "") + fs;
    GLuint p = glCreateProgram();
    GLuint a = Compile(GL_VERTEX_SHADER, vsrc), b = Compile(GL_FRAGMENT_SHADER, fsrc);
    glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p);
    GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; glGetProgramInfoLog(p, 2048, nullptr, log); LOGE("link error: %s", log); }
    glDeleteShader(a); glDeleteShader(b);
    return p;
}

// ----------------------------------------------------------------- font / text
bool Font::Load() {
    std::vector<uint8_t> png, txt;
    if (!Platform::LoadAsset("font/sdf.png", png) || !Platform::LoadAsset("font/sdf.txt", txt)) return false;
    int w, h, c; uint8_t* px = stbi_load_from_memory(png.data(), (int)png.size(), &w, &h, &c, 1);
    if (!px) return false;
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    stbi_image_free(px); tw = w; th = h;
    std::istringstream ss(std::string(txt.begin(), txt.end()));
    float desc; ss >> em >> asc >> desc;
    uint32_t cp; G g;
    while (ss >> cp >> g.x >> g.y >> g.w >> g.h >> g.xo >> g.yo >> g.adv) glyphs[cp] = g;
    return true;
}
static std::vector<uint32_t> Utf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = s[i];
        if (c < 0x80) { out.push_back(c); i++; }
        else if ((c >> 5) == 6 && i + 1 < s.size()) { out.push_back(((c & 31) << 6) | (s[i + 1] & 63)); i += 2; }
        else if ((c >> 4) == 14 && i + 2 < s.size()) { out.push_back(((c & 15) << 12) | ((s[i + 1] & 63) << 6) | (s[i + 2] & 63)); i += 3; }
        else { i++; }
    }
    return out;
}
float Font::Width(const std::string& s, float size) const {
    float w = 0; for (auto cp : Utf8(s)) { auto it = glyphs.find(cp); if (it != glyphs.end()) w += it->second.adv; }
    return w / em * size;
}
std::vector<std::string> WrapText(const Font& f, const std::string& s, float size, float maxW) {
    std::vector<std::string> lines; std::string cur, word;
    auto flush = [&]() { if (!word.empty()) { std::string t = cur.empty() ? word : cur + " " + word; if (maxW > 0 && f.Width(t, size) > maxW && !cur.empty()) { lines.push_back(cur); cur = word; } else cur = t; word.clear(); } };
    for (char c : s) { if (c == ' ') flush(); else if (c == '\n') { flush(); lines.push_back(cur); cur.clear(); } else word += c; }
    flush(); if (!cur.empty()) lines.push_back(cur);
    return lines;
}

// ----------------------------------------------------------------- render targets
bool RenderTarget::Create(int w_, int h_) {
    w = w_; h = h_;
    glGenTextures(1, &color); glBindTexture(GL_TEXTURE_2D, color);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    bool ok = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}
void RenderTarget::Destroy() { if (fbo) { glDeleteFramebuffers(1, &fbo); glDeleteTextures(1, &color); glDeleteRenderbuffers(1, &depth); fbo = 0; } }

// ----------------------------------------------------------------- renderer
bool Renderer::Init(bool mv) {
    const char* defs[2] = {"", "#define MULTIVIEW 1\n"};
    for (int i = 0; i < (mv ? 2 : 1); i++) {
        prog[i] = CompileProgram(kMainVS, kMainFS, defs[i]);
        textProg[i] = CompileProgram(kTextVS, kTextFS, defs[i]);
        rainProg[i] = CompileProgram(kRainVS, kRainFS, defs[i]);
        vignetteProg[i] = CompileProgram(kVigVS, kVigFS, defs[i]);
    }
    blitProg = CompileProgram(kVigVS, kBlitFS, "");
    if (!font.Load()) LOGE("font load failed");
    glGenVertexArrays(1, &textVao); glGenBuffers(1, &textVbo);
    glBindVertexArray(textVao); glBindBuffer(GL_ARRAY_BUFFER, textVbo);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, (void*)0);
    glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, (void*)20);
    glGenVertexArrays(1, &quadVao); glGenBuffers(1, &quadVbo);
    float q[] = {-1, -1, 1, -1, 1, 1, -1, -1, 1, 1, -1, 1};
    glBindVertexArray(quadVao); glBindBuffer(GL_ARRAY_BUFFER, quadVbo); glBufferData(GL_ARRAY_BUFFER, sizeof(q), q, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, 0);
    // rain streaks: pairs of vertices sharing a seed, w = 0 top / 1 bottom
    std::vector<float> rv; const int N = 2600;
    for (int i = 0; i < N; i++) { float a = Hash1(i * 1.31f), b = Hash1(i * 7.17f + 3), c = Hash1(i * 3.71f + 9); rv.insert(rv.end(), {a, b, c, 0.f, a, b, c, 1.f}); }
    glGenVertexArrays(1, &rainVao); glGenBuffers(1, &rainVbo);
    glBindVertexArray(rainVao); glBindBuffer(GL_ARRAY_BUFFER, rainVbo); glBufferData(GL_ARRAY_BUFFER, rv.size() * 4, rv.data(), GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 16, 0);
    glBindVertexArray(0);
    return prog[0] != 0;
}

static float gGamma = 0; // set per Render call: 1 when target is not sRGB
static Vec4 gIndoor[8];
static Vec4 gSign;
void SetIndoorBoxes(const Vec4* boxes) { memcpy(gIndoor, boxes, sizeof(gIndoor)); }
void SetSignRect(Vec4 s) { gSign = s; }
void SetOutputGamma(bool manual) { gGamma = manual ? 1.f : 0.f; }

void Renderer::SetLights(GLuint p, bool lowCost) {
    int n = std::min((int)lights.size(), lowCost ? 4 : maxLights);
    float pos[32], col[32], dir[32], in[8];
    for (int i = 0; i < n; i++) {
        auto& l = lights[i];
        pos[i * 4] = l.pos.x; pos[i * 4 + 1] = l.pos.y; pos[i * 4 + 2] = l.pos.z; pos[i * 4 + 3] = l.range;
        col[i * 4] = l.color.r; col[i * 4 + 1] = l.color.g; col[i * 4 + 2] = l.color.b; col[i * 4 + 3] = 1;
        dir[i * 4] = l.dir.x; dir[i * 4 + 1] = l.dir.y; dir[i * 4 + 2] = l.dir.z; dir[i * 4 + 3] = l.cosOuter; in[i] = l.cosInner;
    }
    glUniform1i(glGetUniformLocation(p, "uNumL"), n);
    if (n) {
        glUniform4fv(glGetUniformLocation(p, "uLPos"), n, pos); glUniform4fv(glGetUniformLocation(p, "uLCol"), n, col);
        glUniform4fv(glGetUniformLocation(p, "uLDir"), n, dir); glUniform1fv(glGetUniformLocation(p, "uLIn"), n, in);
    }
}

static void SetView(GLuint p, const View& v) {
    glUniformMatrix4fv(glGetUniformLocation(p, "uVP"), 2, GL_FALSE, v.viewProj[0].m);
    float e[6] = {v.eye[0].x, v.eye[0].y, v.eye[0].z, v.eye[1].x, v.eye[1].y, v.eye[1].z};
    glUniform3fv(glGetUniformLocation(p, "uEye"), 2, e);
}

void Renderer::DrawList(std::vector<DrawItem>& list, int pv, const View& view, bool lowCost) {
    GLuint p = prog[pv]; glUseProgram(p); SetView(p, view); SetLights(p, lowCost);
    glUniform3f(glGetUniformLocation(p, "uFogC"), fogColor.r, fogColor.g, fogColor.b);
    glUniform1f(glGetUniformLocation(p, "uFog"), fogDensity); glUniform1f(glGetUniformLocation(p, "uTime"), time);
    glUniform1f(glGetUniformLocation(p, "uNeon"), neonFlicker); glUniform1f(glGetUniformLocation(p, "uGamma"), gGamma);
    glUniform3f(glGetUniformLocation(p, "uSky"), hemiSky.x, hemiSky.y, hemiSky.z);
    glUniform3f(glGetUniformLocation(p, "uGround"), hemiGround.x, hemiGround.y, hemiGround.z);
    glUniform4f(glGetUniformLocation(p, "uSign"), gSign.x, gSign.y, gSign.z, gSign.w);
    glUniform1f(glGetUniformLocation(p, "uWet"), wetness);
    GLint uModel = glGetUniformLocation(p, "uModel"), uTint = glGetUniformLocation(p, "uTint"), uAmb = glGetUniformLocation(p, "uAmbient"),
          uSkin = glGetUniformLocation(p, "uSkin"), uBones = glGetUniformLocation(p, "uBones"), uDyn = glGetUniformLocation(p, "uDynLit"),
          uDef = glGetUniformLocation(p, "uDeform"), uDef2 = glGetUniformLocation(p, "uDeform2");
    for (auto& d : list) {
        glUniformMatrix4fv(uModel, 1, GL_FALSE, d.model.m);
        glFrontFace(d.mirrored ? GL_CW : GL_CCW);
        glUniform4f(uTint, d.tint.r, d.tint.g, d.tint.b, d.tint.a);
        glUniform3f(uAmb, d.ambient.x, d.ambient.y, d.ambient.z);
        glUniform1i(uDyn, d.dynamicLit ? 1 : 0);
        glUniform4f(uDef, d.deform.x, d.deform.y, d.deform.z, d.deform.w); glUniform4f(uDef2, d.deform2.x, d.deform2.y, d.deform2.z, d.deform2.w);
        if (d.bones) { glUniform1i(uSkin, 1); glUniformMatrix4fv(uBones, std::min(d.boneCount, 24), GL_FALSE, d.bones[0].m); }
        else glUniform1i(uSkin, 0);
        d.mesh->Draw();
    }
    glFrontFace(GL_CCW);
}

void Renderer::DrawRain(int pv, const View& view) {
    GLuint p = rainProg[pv]; glUseProgram(p); SetView(p, view);
    glUniform3f(glGetUniformLocation(p, "uCenter"), rainCenter.x, rainCenter.y, rainCenter.z);
    glUniform1f(glGetUniformLocation(p, "uTime"), time);
    glUniform4fv(glGetUniformLocation(p, "uIndoor"), 8, &gIndoor[0].x);
    glBindVertexArray(rainVao); glDrawArrays(GL_LINES, 0, 2600 * 2);
}

void Renderer::DrawTextAndQuads(int pv, const View& view, bool overlay) {
    GLuint p = textProg[pv]; glUseProgram(p); SetView(p, view);
    glUniform1f(glGetUniformLocation(p, "uGamma"), gGamma);
    GLint uMode = glGetUniformLocation(p, "uMode"), uRect = glGetUniformLocation(p, "uRect");
    glBindVertexArray(textVao); glBindBuffer(GL_ARRAY_BUFFER, textVbo);
    std::vector<float> vb;
    auto pushV = [&](const Vec3& P, float u, float v, const Color& c) { vb.insert(vb.end(), {P.x, P.y, P.z, u, v, c.r, c.g, c.b, c.a}); };
    // quads first (panel backgrounds), each drawn separately to allow textures + corner radius
    glActiveTexture(GL_TEXTURE0);
    // panels write depth so a button queued before its background still wins (it sits a few mm in front)
    if (!overlay) glDepthMask(GL_TRUE);
    for (auto& q : quads) {
        if (q.overlay != overlay || (q.tex && q.tex == skipTex)) continue;
        vb.clear();
        Vec3 r = q.pose.q * Vec3(q.w * .5f, 0, 0), u = q.pose.q * Vec3(0, q.h * .5f, 0), c = q.pose.p;
        pushV(c - r - u, 0, 0, q.color); pushV(c + r - u, 1, 0, q.color); pushV(c + r + u, 1, 1, q.color);
        pushV(c - r - u, 0, 0, q.color); pushV(c + r + u, 1, 1, q.color); pushV(c - r + u, 0, 1, q.color);
        glBufferData(GL_ARRAY_BUFFER, vb.size() * 4, vb.data(), GL_STREAM_DRAW);
        glUniform1i(uMode, q.tex ? 2 : 1); glUniform4f(uRect, q.w, q.h, q.radius, 0);
        if (q.tex) glBindTexture(GL_TEXTURE_2D, q.tex);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glDepthMask(GL_FALSE);
    vb.clear();
    for (auto& t : texts) {
        if (t.overlay != overlay) continue;
        float s = t.size / font.em;
        auto lines = WrapText(font, t.text, t.size, t.maxWidth);
        float lh = t.size * 1.22f;
        for (size_t li = 0; li < lines.size(); li++) {
            float w = font.Width(lines[li], t.size);
            float x = t.align == 1 ? -w * .5f : (t.align == 2 ? -w : 0);
            float y = -(float)li * lh;
            for (auto cp : Utf8(lines[li])) {
                auto it = font.glyphs.find(cp); if (it == font.glyphs.end()) continue; auto& g = it->second;
                float x0 = x + g.xo * s, y0 = y - g.yo * s, x1 = x0 + g.w * s, y1 = y0 - g.h * s;
                float u0 = g.x / font.tw, v0 = g.y / font.th, u1 = (g.x + g.w) / font.tw, v1 = (g.y + g.h) / font.th;
                Vec3 a = t.pose * Vec3(x0, y0, 0), b = t.pose * Vec3(x1, y0, 0), c = t.pose * Vec3(x1, y1, 0), d = t.pose * Vec3(x0, y1, 0);
                pushV(a, u0, v0, t.color); pushV(b, u1, v0, t.color); pushV(c, u1, v1, t.color);
                pushV(a, u0, v0, t.color); pushV(c, u1, v1, t.color); pushV(d, u0, v1, t.color);
                x += g.adv * s;
            }
        }
    }
    if (!vb.empty()) {
        glBufferData(GL_ARRAY_BUFFER, vb.size() * 4, vb.data(), GL_STREAM_DRAW);
        glUniform1i(uMode, 0); glBindTexture(GL_TEXTURE_2D, font.tex);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei)(vb.size() / 9));
    }
}

void Renderer::Render(const View& view, bool multiview, bool lowCost, float vignette) {
    int pv = multiview ? 1 : 0;
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glEnable(GL_CULL_FACE); glCullFace(GL_BACK); glFrontFace(GL_CCW);
    glDisable(GL_BLEND);
    glClearColor(fogColor.r, fogColor.g, fogColor.b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    DrawList(opaque, pv, view, lowCost);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (drawRain && !lowCost) { glDepthMask(GL_FALSE); DrawRain(pv, view); glDepthMask(GL_TRUE); }
    // transparent back-to-front
    Vec3 e = view.eye[0];
    for (auto& d : transp) { Vec3 c{d.model.m[12], d.model.m[13], d.model.m[14]}; d.sortKey = Length(c - e); }
    std::sort(transp.begin(), transp.end(), [](const DrawItem& a, const DrawItem& b) { return a.sortKey > b.sortKey; });
    glDepthMask(GL_FALSE); glDisable(GL_CULL_FACE);
    DrawList(transp, pv, view, lowCost);
    DrawTextAndQuads(pv, view, false);
    glDisable(GL_DEPTH_TEST);
    if (!lowCost) DrawTextAndQuads(pv, view, true);
    if (vignette > 0.01f) {
        glUseProgram(vignetteProg[pv]); glUniform1f(glGetUniformLocation(vignetteProg[pv], "uAmt"), vignette);
        glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 6);
    }
    glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    glBindVertexArray(0);
}

void Renderer::Blit(GLuint tex, float x0, float y0, float x1, float y1) {
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glUseProgram(blitProg); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tex);
    glUniform4f(glGetUniformLocation(blitProg, "uUV"), x0, y0, x1, y1);
    glBindVertexArray(quadVao); glDrawArrays(GL_TRIANGLES, 0, 6); glBindVertexArray(0);
}
