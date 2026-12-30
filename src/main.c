/* PS Vita layer: controller, files and drawing with vitaGL. Shaders are the browser game's, rewritten in Cg. */
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/clib.h>
#include <psp2/ctrl.h>
#include <psp2/power.h>
#include <psp2/rtc.h>
#include <psp2/io/stat.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/threadmgr.h>
#include <vitaGL.h>
#include <vitashark.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "game.h"
#include "level.h"
#include "audio.h"

int _newlib_heap_size_user = 48*1024*1024;   /* the rest is left for graphics memory */

#define SCR_W 960
#define SCR_H 544
#define RT_W 720
#define RT_H 408
#define STR 15

static void logf_(const char *a, const char *b) {
  sceIoMkdir("ux0:data/chestcam", 0777);
  FILE *f = fopen("ux0:data/chestcam/log.txt", "a"); if (!f) return;
  fprintf(f, "%s %s\n", a, b); fclose(f);
}
static int exists(const char *path) { SceIoStat st; return sceIoGetstat(path, &st) >= 0; }
static void step(const char *what) { logf_("step:", what); }
static void *load(const char *name, int *size) {
  step(name);
  char path[128]; snprintf(path, sizeof path, "app0:data/%s", name);
  FILE *f = fopen(path, "rb"); if (!f) { logf_("missing", name); sceKernelExitProcess(0); }
  fseek(f, 0, SEEK_END); int n = ftell(f); fseek(f, 0, SEEK_SET);
  void *p = malloc(n ? n : 1); if (!p || (int)fread(p, 1, n, f) != n) { logf_("could not read", name); sceKernelExitProcess(0); }
  fclose(f); if (size) *size = n; return p;
}
static GLuint texture(const char *name, int w, int h, int repeat) {
  void *px = load(name, NULL); GLuint t; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px); free(px);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  if (repeat) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, repeat ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
  if (w == 1024 && h == 512) { glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_NEAREST); }   /* the font */
  return t;
}

/* ---------------- shaders ---------------- */
static const char *LIT_V =
"void main(float3 aP, float3 aN, float3 aC, float2 aUV, float2 aUV2, float2 aM,\n"
" uniform float4 vp0, uniform float4 vp1, uniform float4 vp2, uniform float4 vp3, uniform float4 m0, uniform float4 m1, uniform float4 m2,\n"
" out float4 pos : POSITION, out float3 W : TEXCOORD0, out float3 N : TEXCOORD1, out float3 C : TEXCOORD2, out float4 UV : TEXCOORD3, out float2 M : TEXCOORD4) {\n"
" float4 p = float4(aP, 1.0); W = float3(dot(m0, p), dot(m1, p), dot(m2, p)); float4 w = float4(W, 1.0);\n"
" pos = float4(dot(vp0, w), dot(vp1, w), dot(vp2, w), dot(vp3, w));\n"
" N = float3(dot(m0.xyz, aN), dot(m1.xyz, aN), dot(m2.xyz, aN)); C = aC; UV = float4(aUV, aUV2); M = aM; }\n";
static const char *LIT_F =
"float4 main(float3 W : TEXCOORD0, float3 N : TEXCOORD1, float3 C : TEXCOORD2, float4 UV : TEXCOORD3, float2 M : TEXCOORD4,\n"
" uniform sampler2D tex : TEXUNIT0, uniform sampler2D lm : TEXUNIT1, uniform float4 opt, uniform float3 amb, uniform float3 dirCol, uniform float3 ldir,\n"
" uniform float3 eye, uniform float3 torchPos, uniform float3 torchDir, uniform float3 flashPos, uniform float3 fogCol) : COLOR {\n"
" float useLM = opt.x, torch = opt.y, flash = opt.z;\n"
" float3 n = normalize(N); float3 alb = tex2D(tex, UV.xy).rgb*C; float3 L;\n"
" if (useLM > 0.5) L = tex2D(lm, UV.zw).rgb*2.0; else L = amb*(0.8+0.3*n.y) + dirCol*max(dot(n, ldir), 0.0);\n"
" float3 tc = eye - W; float dist = length(tc); float3 V = tc/dist;\n"
" float3 f = flashPos - W; float fd = dot(f, f) + 0.001; L += float3(1.0, 0.66, 0.34)*(flash*max(dot(n, f*rsqrt(fd)), 0.15)/(1.0 + fd*0.4));\n"
" float3 t = W - torchPos; float td = length(t) + 0.001; float ca = dot(t/td, torchDir);\n"
" float cone = smoothstep(0.9, 0.945, ca)*0.75 + smoothstep(0.74, 0.93, ca)*0.3;\n"
" L += float3(1.0, 0.96, 0.9)*(torch*cone*max(dot(n, -t/td), 0.05)*1.6/(1.0 + td*td*0.014));\n"
" float3 col = alb*L;\n"
" if (M.x > 0.0) { float3 h = normalize(ldir + V); col += (dirCol + amb*0.4 + flash*0.15)*(pow(max(dot(n, h), 0.0), 30.0)*M.x) + (amb + dirCol*0.3)*(pow(1.0 - max(dot(n, V), 0.0), 3.0)*M.x*0.55); }\n"
" col = lerp(col, C, M.y); col = lerp(col, fogCol, (1.0 - exp(-max(dist - 4.0, 0.0)*0.02))*(1.0 - M.y));\n"
" return float4(col, 1.0); }\n";
static const char *FX_V =
"void main(float3 aP, float2 aUV, float4 aC, uniform float4 vp0, uniform float4 vp1, uniform float4 vp2, uniform float4 vp3,\n"
" out float4 pos : POSITION, out float2 U : TEXCOORD0, out float4 C : TEXCOORD1) {\n"
" float4 p = float4(aP, 1.0); pos = float4(dot(vp0, p), dot(vp1, p), dot(vp2, p), dot(vp3, p)); U = aUV; C = aC; }\n";
static const char *FX_F =
"float4 main(float2 U : TEXCOORD0, float4 C : TEXCOORD1) : COLOR { float a = 1.0 - smoothstep(0.0, 1.0, length(U)); return float4(C.rgb, C.a*a); }\n";
static const char *TXT_F =
"float4 main(float2 U : TEXCOORD0, float4 C : TEXCOORD1, uniform sampler2D tex : TEXUNIT0) : COLOR { return float4(C.rgb, C.a*tex2D(tex, U).a); }\n";
static const char *QUAD_V =
"void main(float2 aP, out float4 pos : POSITION, out float2 v : TEXCOORD0) { v = aP*0.5 + 0.5; pos = float4(aP, 0.0, 1.0); }\n";
static const char *LENS_F =
"float4 main(float2 v : TEXCOORD0, uniform sampler2D tex : TEXUNIT0, uniform float4 p0, uniform float4 p1, uniform float4 sc) : COLOR {\n"
" float time = p0.x, asp = p0.y, hurt = p0.z, dark = p0.w; float2 blur = p1.xy, px = p1.zw;\n"
" float2 p = v*2.0 - 1.0; float2 a = float2(p.x*asp, p.y)/sqrt(asp*asp + 1.0); float r = dot(a, a);\n"
" float2 u = p*(1.0 + 0.56*r)/1.43*0.5 + 0.5; u.x += blur.x*(v.y - 0.5)*2.6;\n"
" float2 ca = (u - 0.5)*(r*0.022); float3 mid = tex2D(tex, u).rgb;\n"
" float3 c = float3(tex2D(tex, u + ca).r, mid.g, tex2D(tex, u - ca).b);\n"
" float3 mb = (tex2D(tex, u + blur).rgb + tex2D(tex, u - blur).rgb)*0.5; c = lerp(c, mb, clamp(length(blur)*80.0, 0.0, 0.8));\n"
" c = lerp(c, sqrt(saturate(c))*0.9 + 0.02, sc.x*0.7);\n"   /* a scope gathers light */
" c = max((c - 0.45)*1.1 + 0.47, 0.0); c = c/(1.0 + max(c - 0.78, 0.0)*0.4);\n"
" c = max((c - 0.45)*1.1 + 0.47, 0.0); c = c/(1.0 + max(c - 0.78, 0.0)*0.4);\n"
" float l = dot(c, float3(0.299, 0.587, 0.114)); c = lerp(float3(l, l, l), c, 0.68)*float3(0.975, 1.012, 0.97); c = c*0.955 + 0.022;\n"
" float2 g = frac(floor(v*float2(720.0, 408.0))*float2(0.1031, 0.1137) + frac(time*7.3)*9.1); g += dot(g, g.yx + 19.19);\n"
" c += (frac((g.x + g.y)*g.x) - 0.5)*(0.038 + 0.06*max(0.0, 0.3 - l));\n"
" c *= 1.0 - smoothstep(0.36, 0.95, r)*0.6;\n"
" c = lerp(c, float3(0.72, 0.02, 0.01), clamp(hurt*(0.5 + 0.5*smoothstep(0.05, 0.7, r)), 0.0, 0.85)); c *= 1.0 - dark;\n"
" float2 e = abs(u - 0.5)*2.0; c *= (1.0 - smoothstep(0.955, 1.005, max(e.x, e.y)))*(1.0 - smoothstep(0.93, 1.02, r));\n"
" float d = length(float2(p.x*asp, p.y)); c *= 1.0 - smoothstep(0.8, 0.83, d)*sc.x;\n"
" float ln = min(step(abs(p.y), 0.006) + step(abs(p.x), 0.0035), 1.0); c *= 1.0 - ln*sc.x*step(0.035, d)*0.85;\n"
" c = lerp(c, float3(0.2, 0.21, 0.23), sc.x*step(0.772, d)*step(d, 0.812));\n"   /* the rim of the tube */
" c = lerp(c, float3(1.0, 0.16, 0.1), sc.x*step(d, 0.009));\n"
" return float4(c, 1.0); }\n";

typedef struct { GLuint p; GLint vp[4], m[3], opt, amb, dirCol, ldir, eye, torchPos, torchDir, flashPos, fogCol, p0, p1, sc; } Prog;
static Prog lit, fx, txt, lens;
/* the shader compiler's own messages go to the log */
static void compiler_log(const char *msg, shark_log_level level, int line) {
  char s[700]; snprintf(s, sizeof s, "line %d: %s", line, msg); logf_(level == SHARK_LOG_ERROR ? "compile error," : "compiler note,", s);
}
static Prog program(const char *vs, const char *fs, const char **attrs, int n) {
  Prog P; memset(&P, 0, sizeof P); P.p = glCreateProgram();
  const char *src[2] = { vs, fs }; GLenum type[2] = { GL_CG_VERTEX_SHADER_EXT, GL_CG_FRAGMENT_SHADER_EXT };
  for (int i = 0; i < 2; i++) {
    GLuint s = glCreateShader(type[i]); glShaderSource(s, 1, &src[i], NULL); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { logf_("shader did not compile:", i ? "fragment" : "vertex"); sceKernelDelayThread(500000); sceKernelExitProcess(0); }
    step(i ? "  fragment compiled" : "  vertex compiled");
    glAttachShader(P.p, s);
  }
  for (int i = 0; i < n; i++) glBindAttribLocation(P.p, i, attrs[i]);
  glLinkProgram(P.p);
  static const char *vpn[4] = {"vp0","vp1","vp2","vp3"}, *mn[3] = {"m0","m1","m2"};
  for (int i = 0; i < 4; i++) P.vp[i] = glGetUniformLocation(P.p, vpn[i]);
  for (int i = 0; i < 3; i++) P.m[i] = glGetUniformLocation(P.p, mn[i]);
#define U(f) P.f = glGetUniformLocation(P.p, #f)
  U(opt); U(amb); U(dirCol); U(ldir); U(eye); U(torchPos); U(torchDir); U(flashPos); U(fogCol); U(p0); U(p1); U(sc);
  return P;
}
static void set_rows(const GLint *loc, const Mat *m, int rows) {
  for (int r = 0; r < rows; r++) { float v[4] = { m->m[r], m->m[r+4], m->m[r+8], m->m[r+12] }; glUniform4fv(loc[r], 1, v); }
}
static void v3(GLint loc, float a, float b, float c) { float v[3] = {a,b,c}; glUniform3fv(loc, 1, v); }
static void v4(GLint loc, float a, float b, float c, float d) { float v[4] = {a,b,c,d}; glUniform4fv(loc, 1, v); }

/* ---------------- meshes: split into blocks so that what is behind the camera is skipped ---------------- */
#define CELLS 8
typedef struct { GLuint vbo; int nblock; struct { int first, count; float lo[3], hi[3]; } block[CELLS*CELLS]; } Mesh;
static Mesh mesh(const char *name, int split) {   /* split: the width of the area to cut into blocks, or 0 */
  char file[64]; snprintf(file, sizeof file, "%s.mesh", name);
  int size; float *a = load(file, &size); int tris = size/(STR*4*3);
  Mesh M; memset(&M, 0, sizeof M);
  float *out = malloc(size ? size : 1); int *cell = malloc((tris ? tris : 1)*sizeof(int)), at = 0;
  for (int t = 0; t < tris; t++) {
    float *v = a + t*STR*3;
    int i = split ? (int)((v[0] + v[STR] + v[2*STR])/3/split*CELLS) : 0, j = split ? (int)((v[2] + v[STR+2] + v[2*STR+2])/3/split*CELLS) : 0;
    i = i < 0 ? 0 : i >= CELLS ? CELLS-1 : i; j = j < 0 ? 0 : j >= CELLS ? CELLS-1 : j; cell[t] = j*CELLS + i;
  }
  for (int c = 0; c < CELLS*CELLS; c++) {
    int first = at; float lo[3] = {1e9f,1e9f,1e9f}, hi[3] = {-1e9f,-1e9f,-1e9f};
    for (int t = 0; t < tris; t++) if (cell[t] == c) {
      memcpy(out + at*STR, a + t*STR*3, STR*3*4);
      for (int k = 0; k < 3; k++) for (int q = 0; q < 3; q++) { float p = out[(at+k)*STR+q]; if (p < lo[q]) lo[q] = p; if (p > hi[q]) hi[q] = p; }
      at += 3;
    }
    if (at > first) { M.block[M.nblock].first = first; M.block[M.nblock].count = at - first; memcpy(M.block[M.nblock].lo, lo, 12); memcpy(M.block[M.nblock].hi, hi, 12); M.nblock++; }
  }
  if (size) glGenBuffers(1, &M.vbo), glBindBuffer(GL_ARRAY_BUFFER, M.vbo), glBufferData(GL_ARRAY_BUFFER, size, out, GL_STATIC_DRAW);
  free(a); free(out); free(cell); return M;
}
static int visible(const Mat *vp, const float *lo, const float *hi) {
  int out[5] = {0};
  for (int k = 0; k < 8; k++) {
    float x = k&1 ? hi[0] : lo[0], y = k&2 ? hi[1] : lo[1], z = k&4 ? hi[2] : lo[2], c[4];
    for (int r = 0; r < 4; r++) c[r] = vp->m[r]*x + vp->m[r+4]*y + vp->m[r+8]*z + vp->m[r+12];
    out[0] += c[0] < -c[3]; out[1] += c[0] > c[3]; out[2] += c[1] < -c[3]; out[3] += c[1] > c[3]; out[4] += c[3] < 0;
  }
  for (int i = 0; i < 5; i++) if (out[i] == 8) return 0;
  return 1;
}
static void pointers(int first) {
  static const int size[6] = {3,3,3,2,2,2}, off[6] = {0,3,6,9,11,13};
  for (int i = 0; i < 6; i++) glVertexAttribPointer(i, size[i], GL_FLOAT, GL_FALSE, STR*4, (const void*)(size_t)((first*STR + off[i])*4));
}
static void attribs(int n) { for (int i = 0; i < 6; i++) if (i < n) glEnableVertexAttribArray(i); else glDisableVertexAttribArray(i); }
static float *probe[4][2];   /* [map][day or night] */
static void light_from_probe(float x, float z, float lift_amb, float lift_dir) {
  int g = G.level == 1 ? 128 : 64; float size = LEVELS[G.level].n*3.0f;
  int i = (int)(x/size*g), j = (int)(z/size*g); i = i < 0 ? 0 : i >= g ? g-1 : i; j = j < 0 ? 0 : j >= g ? g-1 : j;
  const float *p = probe[G.level][G.night || G.level == SUBWAY] + (j*g + i)*9;
  v3(lit.amb, p[0]*(lift_amb ? 1.15f : 1) + lift_amb, p[1]*(lift_amb ? 1.15f : 1) + lift_amb, p[2]*(lift_amb ? 1.15f : 1) + lift_amb);
  v3(lit.dirCol, p[3] + lift_dir, p[4] + lift_dir, p[5] + lift_dir);
  v3(lit.ldir, p[6], p[7], p[8]);
}
static int drawn;
static float cull_far = 0;   /* metres; 0 draws everything */
static void draw(const Mesh *M, const Mat *model, const Mat *vp, int probe_each) {
  Mat I = mT(0,0,0); const Mat *m = model ? model : &I;
  glBindBuffer(GL_ARRAY_BUFFER, M->vbo); set_rows(lit.m, m, 3);
  for (int b = 0; b < M->nblock; b++) {
    if (vp && !visible(vp, M->block[b].lo, M->block[b].hi)) continue;
    if (vp && cull_far > 0) {
      float dx = fmaxf(fmaxf(M->block[b].lo[0] - G.x, 0), G.x - M->block[b].hi[0]), dz = fmaxf(fmaxf(M->block[b].lo[2] - G.z, 0), G.z - M->block[b].hi[2]);
      if (dx*dx + dz*dz > cull_far*cull_far) continue;
    }
    if (probe_each) light_from_probe((M->block[b].lo[0] + M->block[b].hi[0])/2, (M->block[b].lo[2] + M->block[b].hi[2])/2, 0, 0);
    /* large runs go in pieces the GPU library can index */
    for (int done = 0; done < M->block[b].count; done += 49152) {
      int n = M->block[b].count - done; if (n > 49152) n = 49152;
      pointers(M->block[b].first + done); glDrawArrays(GL_TRIANGLES, 0, n); drawn += n/3;
    }
  }
}

/* ---------------- sprites, light shafts and text ---------------- */
static float fxv[12000*9]; static int nfx;
static void fx_vertex(const float *p, float u, float v, const float *c) { if (nfx >= 12000) return; float *o = fxv + nfx++*9; o[0]=p[0]; o[1]=p[1]; o[2]=p[2]; o[3]=u; o[4]=v; memcpy(o+5, c, 16); }
static void fx_quad(float p[4][3], const float uv[4][2], const float *c) { static const int order[6] = {0,1,2,0,2,3}; for (int i = 0; i < 6; i++) { int k = order[i]; fx_vertex(p[k], uv[k][0], uv[k][1], c); } }
static const float SQ[4][2] = {{-1,-1},{1,-1},{1,1},{-1,1}};
static void sprite(const float *at, float s, const float *c, const float *right, const float *up) {
  float p[4][3]; for (int k = 0; k < 4; k++) for (int q = 0; q < 3; q++) p[k][q] = at[q] + right[q]*SQ[k][0]*s + up[q]*SQ[k][1]*s;
  fx_quad(p, SQ, c);
}
static void ribbon(const float *a, const float *b, float wa, float wb, const float *c) {
  float d[3] = { b[0]-a[0], b[1]-a[1], b[2]-a[2] }, e[3] = { a[0]-G.eye[0], a[1]-G.eye[1], a[2]-G.eye[2] };
  float s[3] = { d[1]*e[2]-d[2]*e[1], d[2]*e[0]-d[0]*e[2], d[0]*e[1]-d[1]*e[0] }, l = sqrtf(s[0]*s[0]+s[1]*s[1]+s[2]*s[2]); if (l < 1e-6f) return;
  for (int q = 0; q < 3; q++) s[q] /= l;
  float p[4][3], r[4][3];
  for (int q = 0; q < 3; q++) { p[0][q] = a[q]-s[q]*wa; p[1][q] = a[q]; p[2][q] = b[q]; p[3][q] = b[q]-s[q]*wb; r[0][q] = a[q]; r[1][q] = a[q]+s[q]*wa; r[2][q] = b[q]+s[q]*wb; r[3][q] = b[q]; }
  const float u1[4][2] = {{1,0},{0,0},{0,.55f},{1,.55f}}, u2[4][2] = {{0,0},{1,0},{1,.55f},{0,.55f}};
  fx_quad(p, u1, c); fx_quad(r, u2, c);
}
static void flush_list(const Prog *P, const Mat *vp, int additive, const float *v, int count) {
  if (!count) return;
  glUseProgram(P->p); set_rows(P->vp, vp, 4); glBindBuffer(GL_ARRAY_BUFFER, 0); attribs(3);
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, v); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, v+3); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, v+5);
  glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA); glDepthMask(GL_FALSE);
  glDrawArrays(GL_TRIANGLES, 0, count); glDepthMask(GL_TRUE); glDisable(GL_BLEND);
}
static void flush(const Prog *P, const Mat *vp, int additive) { flush_list(P, vp, additive, fxv, nfx); nfx = 0; }
static float txv[9000*9]; static int ntx;
static void text(float x, float y, float size, const float *col, const char *s) {
  if (size < 16) size = 16;   /* anything smaller is hard to read on the Vita's screen */
  float cw = size*.6f, w = floorf(size*13/16 + .5f), h = floorf(size*20/16 + .5f), shadow[4] = { 0, 0, 0, col[3]*.85f };
  y = floorf(y + .5f);
  for (; *s; s++, x += cw) {
    int c = (unsigned char)*s - 32; if (c <= 0 || c > 94) continue;
    float u = (c%16)*64/1024.0f, v = (c/16)*84/512.0f, u2 = u + 52/1024.0f, v2 = v + 80/512.0f;
    const float uv[4][2] = {{u,v},{u2,v},{u2,v2},{u,v2}};
    for (int pass = 0; pass < 2; pass++) {   /* a dark copy underneath keeps it readable on bright walls */
      float px = floorf(x + .5f) + (pass ? 0 : 2), py = y + (pass ? 0 : 2);
      float p[4][3] = {{px,py,0},{px+w,py,0},{px+w,py+h,0},{px,py+h,0}};
      static const int order[6] = {0,1,2,0,2,3};
      for (int i = 0; i < 6 && ntx < 9000; i++) { int k = order[i]; float *o = txv + ntx++*9; o[0] = p[k][0]; o[1] = p[k][1]; o[2] = 0; o[3] = uv[k][0]; o[4] = uv[k][1]; memcpy(o+5, pass ? col : shadow, 16); }
    }
  }
}

void plat_sound(int id, float vol, float rate, const float *at, float wait) {
  float pan = 0; int muffled = 0;
  if (at) {
    float dx = at[0] - G.x, dz = at[1] - G.z, d = hypotf(dx, dz);
    vol /= 1 + d*.16f;
    if (d > .1f) pan = (dx*cosf(G.yaw) - dz*sinf(G.yaw))/d;
    if (!sees(G.x, G.z, at[0], at[1])) { muffled = 1; vol *= .7f; }
  }
  audio_play(id, vol*.9f, rate, pan, muffled, wait);
}

#define ZKINDS 6
static Mesh zmesh[ZKINDS][7];
static const int PART_MESH[PARTS] = { 0, 1, 2, 3, 4, 3, 4, 5, 6, 5, 6 };
static void draw_zombies(const Mat *vp) {
  for (int i = 0; i < MAXZ; i++) {
    Zombie *a = &G.zed[i]; if (!a->used) continue;
    float lo[3] = { a->x - 1.3f, -.1f, a->z - 1.3f }, hi[3] = { a->x + 1.3f, 2.3f, a->z + 1.3f };
    if (!visible(vp, lo, hi)) continue;
    Mat m[PARTS]; zombie_pose(a, m);
    float flash = a->flinch*.12f;
    light_from_probe(a->x, a->z, .035f + flash, .05f);
    for (int p = 0; p < PARTS; p++) draw(&zmesh[a->model][PART_MESH[p]], &m[p], NULL, 0);
  }
}
static void flat_quad(const float *at, const float *n, float s, const float *col) {
  float u[3] = { 1, 0, 0 }, w[3] = { 0, 0, 1 };
  if (fabsf(n[1]) < .5f) { u[0] = -n[2]; u[2] = n[0]; w[1] = 1; w[2] = 0; }
  sprite(at, s, col, u, w);
}
static void draw_bits(const Mat *vp) {
  for (int i = 0; i < MAXZ; i++) {
    Zombie *a = &G.zed[i]; if (!a->used) continue;
    float at[3] = { a->x, .006f, a->z }, up[3] = { 0, 1, 0 }, c[4] = { 0, 0, 0, .5f };
    flat_quad(at, up, a->r*1.7f, c);
  }
  for (int i = 0; i < G.ndecals; i++) {
    const Decal *d = &G.decals[i];
    if (d->blood) { float c[4] = { .11f, .005f, .004f, .9f }; flat_quad(d->p, d->n, d->s*1.5f, c); flat_quad(d->p, d->n, d->s, c); }
    else { float c[4] = { .015f, .012f, .01f, .95f }; flat_quad(d->p, d->n, d->s*1.5f, c); }
  }
  float right[3] = { G.cam.m[0], G.cam.m[1], G.cam.m[2] }, up[3] = { G.cam.m[4], G.cam.m[5], G.cam.m[6] };
  for (int i = 0; i < G.nparts; i++) if (!G.parts[i].add) {
    const Part *q = &G.parts[i]; float c[4] = { q->c[0], q->c[1], q->c[2], q->c[3]*q->life/q->max }; sprite(q->p, q->s, c, right, up);
  }
  flush(&fx, vp, 0);
  for (int i = 0; i < G.nparts; i++) if (G.parts[i].add) { const Part *q = &G.parts[i]; sprite(q->p, q->s, q->c, right, up); }
  flush(&fx, vp, 1);
}
static const float STATION_COL[STATIONS][3] = { { .35f, 1, .3f }, { 1, .45f, .12f }, { .3f, .55f, 1 }, { 1, .85f, .2f }, { .4f, .95f, 1 }, { 1, .35f, .75f } };
static void draw_stations(const Mat *vp) {
  for (int i = 0; i < STATIONS; i++) {
    float x = STATION_AT[i][0], z = STATION_AT[i][1], near = G.station == i ? 1.6f : 1;
    float c[4] = { STATION_COL[i][0], STATION_COL[i][1], STATION_COL[i][2], .2f*near }, a[3] = { x, 3.5f, z }, b[3] = { x, 0, z }, up[3] = { 0, 1, 0 }, at[3] = { x, .02f, z };
    ribbon(a, b, .3f, .55f, c); c[3] = .45f*near; flat_quad(at, up, 1.1f, c);
  }
  flush(&fx, vp, 1);
}
static void draw_markers(const Mat *vp) {   /* glints over unopened crates, a green column over the way out */
  float up[3] = { 0, 1, 0 };
  for (int i = 0; i < G.ncrates; i++) {
    const Crate *c = &G.crates[i]; if (c->open || hypotf(c->x - G.x, c->z - G.z) > 30) continue;
    float a[3] = { c->x, 1.6f, c->z }, b[3] = { c->x, .3f, c->z }, at[3] = { c->x, .02f, c->z }, col[4] = { 1, .75f, .25f, .22f + .08f*sinf(G.time*4) };
    ribbon(a, b, .07f, .16f, col); flat_quad(at, up, .8f, col);
  }
  float a[3] = { G.exitX, 3.5f, G.exitZ }, b[3] = { G.exitX, 0, G.exitZ }, at[3] = { G.exitX, .02f, G.exitZ }, col[4] = { .2f, 1, .25f, .2f };
  ribbon(a, b, .5f, .9f, col); col[3] = .4f; flat_quad(at, up, G.exfil > 0 ? 5.0f : 2.5f, col);
  flush(&fx, vp, 1);
}
static void box2d(float x, float y, float w, float h, const float *col) {   /* a solid rectangle on screen */
  float p[4][3] = {{x,y,0},{x+w,y,0},{x+w,y+h,0},{x,y+h,0}}; const float uv[4][2] = {{0,0},{0,0},{0,0},{0,0}}; fx_quad(p, uv, col);
}
/* the view down a scope when the lens effect is off (the lens shader draws it otherwise) */
static void ring2d(float r0, float r1, const float *col) {
  const float uv[4][2] = {{0,0},{0,0},{0,0},{0,0}};
  for (int i = 0; i < 48; i++) {
    float a = i*6.28318f/48, b = (i + 1)*6.28318f/48, cx = SCR_W/2.0f, cy = SCR_H/2.0f;
    float p[4][3] = {{cx + cosf(a)*r0, cy + sinf(a)*r0, 0}, {cx + cosf(a)*r1, cy + sinf(a)*r1, 0}, {cx + cosf(b)*r1, cy + sinf(b)*r1, 0}, {cx + cosf(b)*r0, cy + sinf(b)*r0, 0}};
    fx_quad(p, uv, col);
  }
}
static void scope_overlay(const Mat *screen, float k) {
  float R = SCR_H/2.0f, cx = SCR_W/2.0f, cy = SCR_H/2.0f;
  float lift[4] = { .6f, .65f, .65f, .1f*k }, black[4] = { 0, 0, 0, k }, rim[4] = { .2f, .21f, .23f, k }, line[4] = { 0, 0, 0, .85f*k }, dot[4] = { 1, .16f, .1f, k };
  ring2d(0, R*.8f, lift); flush(&fx, screen, 1);
  ring2d(R*.81f, SCR_W, black); ring2d(R*.772f, R*.812f, rim);
  float in = R*.035f, out = R*.772f;
  box2d(cx - out, cy - 1, out - in, 2, line); box2d(cx + in, cy - 1, out - in, 2, line);
  box2d(cx - 1, cy - out, 2, out - in, line); box2d(cx - 1, cy + in, 2, out - in, line);
  ring2d(0, 3, dot); flush(&fx, screen, 0);
}
#define MAP_PX 4.0f
static void minimap(float ox, float oy) {
  const Level *L = &LEVELS[G.level]; float k = MAP_PX/3.0f;
  float back[4] = {0,0,0,.55f}, block[4] = {.55f,.6f,.58f,.75f}, amber[4] = {1,.75f,.2f,1}, green[4] = {.2f,1,.3f,1}, white[4] = {1,1,1,1};
  box2d(ox, oy, L->n*MAP_PX, L->n*MAP_PX, back);
  for (int j = 0; j < L->n; j++) for (int i = 0; i < L->n; i++) if (L->map[j][i] == '#') box2d(ox + i*MAP_PX, oy + j*MAP_PX, MAP_PX, MAP_PX, block);
  for (int i = 0; i < G.ncrates; i++) if (!G.crates[i].open) box2d(ox + G.crates[i].x*k - 2, oy + G.crates[i].z*k - 2, 4, 4, amber);
  box2d(ox + G.exitX*k - 4, oy + G.exitZ*k - 4, 8, 8, green);
  float x = ox + G.x*k, y = oy + G.z*k, fx_ = -sinf(G.cy), fz = -cosf(G.cy);   /* you, with a tail showing which way you face */
  for (int i = 1; i <= 3; i++) box2d(x + fx_*i*3 - 1, y + fz*i*3 - 1, 2, 2, white);
  box2d(x - 3, y - 3, 6, 6, white);
  flush(&fx, &(Mat){{ 2.0f/SCR_W,0,0,0, 0,-2.0f/SCR_H,0,0, 0,0,1,0, -1,1,0,1 }}, 0);
}
static void centred(float x, float y, float size, const float *col, const char *s) { text(x - strlen(s)*size*.3f, y, size, col, s); }
/* where a point in the world ends up on screen, allowing for the curve of the lens */
static int on_screen(const Mat *vp, const float *p, int lensOn, float *sx, float *sy) {
  float c[4]; for (int r = 0; r < 4; r++) c[r] = vp->m[r]*p[0] + vp->m[r+4]*p[1] + vp->m[r+8]*p[2] + vp->m[r+12];
  if (c[3] < .1f) return 0;
  float qx = c[0]/c[3], qy = c[1]/c[3], x = qx, y = qy, asp = (float)SCR_W/SCR_H;
  if (lensOn) for (int i = 0; i < 12; i++) {
    float r = (x*x*asp*asp + y*y)/(asp*asp + 1), k = 1.43f/(1 + .56f*r);
    x += (qx*k - x)*.6f; y += (qy*k - y)*.6f;
  }
  if (fabsf(x) > .95f || fabsf(y) > .9f) return 0;
  *sx = (x*.5f + .5f)*SCR_W; *sy = (.5f - y*.5f)*SCR_H; return 1;
}
static void panel(float x, float y, float w, float h, const float *col) {   /* a soft dark patch behind menu text */
  float at[3] = { x, y, 0 }, r[3] = { w/h, 0, 0 }, u[3] = { 0, 1, 0 }; sprite(at, h, col, r, u);
}

/* ---------------- guns and hands ---------------- */
typedef struct { Mesh body, bodyx, slide, mag, magx, cyl, pump, s[4], m[3], u[4]; } GunModel;
static GunModel gm[GUNS]; static Mesh caseM, shellM, loaderM;
static const char *GUN_KEY[GUNS] = { "carbine", "smg", "shotgun", "marksman", "pistol", "revolver" };
static Mesh gun_part(int g, const char *part) {   /* a piece the gun does not have comes back empty */
  char name[48], path[96]; snprintf(name, sizeof name, "g_%s_%s", GUN_KEY[g], part); snprintf(path, sizeof path, "app0:data/%s.mesh", name);
  Mesh none; memset(&none, 0, sizeof none);
  return exists(path) ? mesh(name, 0) : none;
}
static void load_guns(void) {
  for (int g = 0; g < GUNS; g++) {
    GunModel *M = &gm[g]; char p[8];
    M->body = gun_part(g, "body"); M->bodyx = gun_part(g, "bodyx"); M->slide = gun_part(g, "slide"); M->mag = gun_part(g, "mag"); M->magx = gun_part(g, "magx"); M->cyl = gun_part(g, "cyl"); M->pump = gun_part(g, "pump");
    for (int i = 0; i < 4; i++) { snprintf(p, sizeof p, "s%d", i); M->s[i] = gun_part(g, p); snprintf(p, sizeof p, "u%d", i); M->u[i] = gun_part(g, p); }
    for (int i = 0; i < 3; i++) { snprintf(p, sizeof p, "m%d", i); M->m[i] = gun_part(g, p); }
  }
  caseM = mesh("case", 0); shellM = mesh("shell", 0); loaderM = mesh("loader", 0);
}
/* everything on the weapon except what is in the magazine well */
static void draw_gun(int g, const Mat *body, const Mat *slide, const Mat *cyl, const Mat *pump) {
  const int *att = G.load.att[g]; const GunModel *M = &gm[g];
  draw(att[ATT_MAG] && M->bodyx.nblock ? &M->bodyx : &M->body, body, NULL, 0); draw(&M->slide, slide, NULL, 0);
  draw(&M->s[att[ATT_SIGHT]], g == GUN_PISTOL ? slide : body, NULL, 0); draw(&M->m[att[ATT_MUZZLE]], body, NULL, 0); draw(&M->u[att[ATT_UNDER]], body, NULL, 0);
  draw(&M->pump, pump, NULL, 0); draw(&M->cyl, cyl, NULL, 0);
}
static const Mesh *gun_mag(int g) { return G.load.att[g][ATT_MAG] && gm[g].magx.nblock ? &gm[g].magx : &gm[g].mag; }
/* a whole gun sitting still, for the bench and the menu */
static void draw_still(int g, const Mat *at) {
  Mat cyl = mmul(*at, mT(GUN[g].cyl[0], GUN[g].cyl[1], GUN[g].cyl[2])), mag = mmul(*at, mT(GUN[g].well[0], GUN[g].well[1], GUN[g].well[2]));
  draw_gun(g, at, at, &cyl, at);
  if (g != GUN_SHOTGUN && g != GUN_REVOLVER) draw(gun_mag(g), &mag, NULL, 0);
}

/* ---------------- things built here: shutters, machines, the knife, grenades, the trains ---------------- */
typedef struct { float *v; int n, max; } Shape;
static void shape_vertex(Shape *s, const float *p, const float *n, const float *c, float u, float v, float spec, float glow) {
  if (s->n >= s->max) { s->max = s->max ? s->max*2 : 600; s->v = realloc(s->v, s->max*STR*4); if (!s->v) { logf_("out of memory", "shape"); sceKernelExitProcess(0); } }
  float *o = s->v + s->n++*STR;
  memcpy(o, p, 12); memcpy(o+3, n, 12); memcpy(o+6, c, 12); o[9] = u; o[10] = v; o[11] = o[12] = 0; o[13] = spec; o[14] = glow;
}
static void box3(Shape *s, float x, float y, float z, float hx, float hy, float hz, float r, float g, float b, float spec, float glow) {
  float c[3] = { r, g, b }, h[3] = { hx, hy, hz }, at[3] = { x, y, z };
  for (int axis = 0; axis < 3; axis++) for (int side = -1; side <= 1; side += 2) {
    int a = (axis + 1) % 3, d = (axis + 2) % 3; float n[3] = {0,0,0}, p[4][3]; n[axis] = side;
    for (int k = 0; k < 4; k++) { p[k][axis] = at[axis] + side*h[axis]; p[k][a] = at[a] + (k == 1 || k == 2 ? h[a] : -h[a]); p[k][d] = at[d] + (k >= 2 ? h[d] : -h[d]); }
    static const int order[6] = {0,1,2,0,2,3};
    for (int i = 0; i < 6; i++) { int k = order[i]; shape_vertex(s, p[k], n, c, p[k][a], p[k][d], spec, glow); }
  }
}
static void ball(Shape *s, float x, float y, float z, float rad, float r, float g, float b) {
  float c[3] = { r, g, b };
  for (int j = 0; j < 6; j++) for (int i = 0; i < 8; i++) {
    static const int q[6][2] = {{0,0},{1,0},{1,1},{0,0},{1,1},{0,1}};
    for (int k = 0; k < 6; k++) {
      float lat = (j + q[k][1])/6.0f*3.14159f - 1.5708f, lon = (i + q[k][0])/8.0f*6.28319f;
      float n[3] = { cosf(lat)*cosf(lon), sinf(lat), cosf(lat)*sinf(lon) }, p[3] = { x + n[0]*rad, y + n[1]*rad, z + n[2]*rad };
      shape_vertex(s, p, n, c, p[0]*4, p[1]*4, .35f, 0);
    }
  }
}
static Mesh finish(Shape *s) {
  Mesh M; memset(&M, 0, sizeof M);
  glGenBuffers(1, &M.vbo); glBindBuffer(GL_ARRAY_BUFFER, M.vbo); glBufferData(GL_ARRAY_BUFFER, s->n*STR*4, s->v, GL_STATIC_DRAW);
  M.nblock = 1; M.block[0].first = 0; M.block[0].count = s->n;
  free(s->v); memset(s, 0, sizeof *s); return M;
}
static Mesh nadeM, knifeM, shutterM[2], machineM[PERKS], boardM, nadeBoxM;
#define DECOR 16
static struct { Mesh m; float x, z; } decor[DECOR]; static int ndecor;
static void build_extras(void) {
  Shape s; memset(&s, 0, sizeof s);
  ball(&s, 0, 0, 0, .05f, .16f, .2f, .1f); box3(&s, 0, .055f, 0, .018f, .016f, .018f, .35f, .34f, .3f, .7f, 0); box3(&s, .022f, .03f, 0, .006f, .04f, .01f, .4f, .39f, .34f, .7f, 0);
  nadeM = finish(&s);
  box3(&s, 0, -.075f, .062f, .015f, .058f, .019f, .06f, .055f, .05f, .1f, 0); box3(&s, 0, -.012f, .06f, .022f, .008f, .03f, .2f, .2f, .2f, .8f, 0);
  box3(&s, 0, .085f, .058f, .0035f, .09f, .02f, .55f, .57f, .6f, 1, 0); box3(&s, 0, .19f, .051f, .003f, .018f, .012f, .62f, .64f, .68f, 1, 0);
  knifeM = finish(&s);
  for (int d = 0; d < 2; d++) {   /* a shutter fills its square; the two faces that show are slatted */
    for (int i = 0; i < 12; i++) { float shade = i & 1 ? .17f : .24f; box3(&s, 0, .15f + i*.3f, 0, 1.495f, .148f, 1.495f - (i & 1)*.03f, shade, shade*1.02f, shade*1.05f, .5f, 0); }
    for (int i = -3; i <= 3; i++) box3(&s, d ? 0 : i*.42f, 1.05f, d ? i*.42f : 0, d ? 1.5f : .13f, .1f, d ? .13f : 1.5f, .85f, .62f, .05f, 0, .35f);
    shutterM[d] = finish(&s);
  }
  static const float body[PERKS][3] = { { .08f, .32f, .14f }, { .42f, .06f, .05f }, { .06f, .14f, .45f } };
  for (int i = 0; i < PERKS; i++) {   /* a tall drinks machine with a lit front */
    box3(&s, 0, 1, 0, .45f, 1, .28f, body[i][0], body[i][1], body[i][2], .4f, 0);
    box3(&s, 0, 1.5f, .285f, .35f, .26f, .006f, body[i][0]*2.2f, body[i][1]*2.2f, body[i][2]*2.2f, 0, .9f);
    box3(&s, 0, .85f, .285f, .3f, .26f, .006f, .02f, .02f, .025f, .8f, 0);
    for (int k = 0; k < 3; k++) box3(&s, -.18f + k*.18f, .85f, .295f, .05f, .2f, .004f, .75f, .75f, .7f, 0, .45f);
    box3(&s, 0, 2.04f, 0, .47f, .04f, .3f, .5f, .5f, .52f, .7f, 0);
    machineM[i] = finish(&s);
  }
  box3(&s, 0, 1.35f, -.26f, .72f, .3f, .02f, .2f, .13f, .07f, .1f, 0); box3(&s, 0, 1.67f, -.245f, .72f, .015f, .01f, .9f, .9f, .85f, 0, .6f); box3(&s, 0, 1.03f, -.245f, .72f, .015f, .01f, .9f, .9f, .85f, 0, .6f);
  boardM = finish(&s);
  box3(&s, 0, .3f, 0, .36f, .3f, .28f, .12f, .15f, .07f, .2f, 0); box3(&s, 0, .42f, .285f, .3f, .03f, .004f, .85f, .7f, .2f, 0, .5f);
  for (int i = -1; i <= 1; i++) ball(&s, i*.18f, .66f, 0, .06f, .17f, .21f, .1f);
  nadeBoxM = finish(&s);
#define DECOR_AT(px, pz) do { if (ndecor < DECOR) { decor[ndecor].m = finish(&s); decor[ndecor].x = px; decor[ndecor].z = pz; ndecor++; } } while (0)
  for (int car = 0; car < 2; car++) {   /* windows, doors and a stripe turn the two long blocks into train cars */
    float x0 = (car ? 11 : 3)*3.0f;
    for (int face = 0; face < 2; face++) {
      float z = face ? 15.02f : 11.98f;
      for (int half = 0; half < 2; half++) {
        float base = x0 + half*9;
        for (int w = 0; w < 4; w++) box3(&s, base + 1.1f + w*2.25f, 2.15f, z, .75f, .42f, .012f, .34f, .4f, .42f, .6f, w == 1 && half == car ? .7f : .15f);
        box3(&s, base + 4.5f, 1.2f, z, .55f, 1.2f, .016f, .07f, .08f, .09f, .5f, 0);
        box3(&s, base + 4.5f, .9f, z + (face ? .008f : -.008f), 4.5f, .09f, .008f, .5f, .05f, .04f, .3f, .1f);
        box3(&s, base + 4.5f, 2.95f, z, 4.5f, .08f, .03f, .5f, .52f, .55f, .8f, 0);
        DECOR_AT(base + 4.5f, z + (face ? 1.2f : -1.2f));
      }
    }
  }
  for (int part = 0; part < 3; part++) {   /* the track behind the trains and the yellow line at the platform edge */
    float x0 = 3 + part*18.0f;
    box3(&s, x0 + 9, .05f, 5.4f, 9, .05f, .04f, .45f, .4f, .36f, .9f, 0); box3(&s, x0 + 9, .05f, 6.9f, 9, .05f, .04f, .45f, .4f, .36f, .9f, 0);
    for (int i = 0; i < 24; i++) box3(&s, x0 + .4f + i*.75f, .012f, 6.15f, .12f, .012f, 1.05f, .13f, .09f, .06f, .05f, 0);
    box3(&s, x0 + 9, .006f, 8.6f, 9, .005f, .12f, .8f, .62f, .05f, 0, .25f);
    DECOR_AT(x0 + 9, 7);
  }
  for (int i = 0; i < 4; i++) {   /* tiled bands round the pillars */
    static const int col[4] = { 4, 8, 11, 15 }; float x = (col[i] + .5f)*3, z = 8.5f*3;
    box3(&s, x, 1.35f, z, 1.515f, .16f, 1.515f, .1f, .34f, .3f, .7f, .08f); box3(&s, x, 1.58f, z, 1.515f, .03f, 1.515f, .7f, .7f, .66f, .5f, .08f);
    DECOR_AT(x, z - 2);
  }
}
static void draw_at(const Mesh *m, float x, float z, float face, float lift) {
  Mat at = mmul(mT(x, 0, z), mRY(face)); light_from_probe(x + sinf(face)*.4f, z + cosf(face)*.4f, lift, lift); draw(m, &at, NULL, 0);
}
/* everything you can buy, the shutters and the trains */
static void draw_fixtures(void) {
  for (int i = 0; i < G.nbuys; i++) {
    const Buy *b = &G.buys[i]; if (hypotf(b->x - G.x, b->z - G.z) > 30) continue;
    if (b->kind == BUY_PERK) draw_at(&machineM[b->arg], b->x, b->z, b->face, .09f);
    else if (b->kind == BUY_NADE) draw_at(&nadeBoxM, b->x, b->z, b->face, .09f);
    else if (b->kind == BUY_GUN) {
      draw_at(&boardM, b->x, b->z, b->face, .12f);
      Mat at = mmul(mmul(mT(b->x, 1.35f, b->z), mRY(b->face)), mmul(mT(0, 0, -.19f), mRY(1.5708f))); draw_still(b->arg, &at);
    }
  }
  if (G.level != SUBWAY) return;
  for (int d = 0; d < DOORS; d++) if (!G.door[d]) for (int k = 0; k < 2; k++) {
    float x = (DOOR_CELL[d][k][0] + .5f)*3, z = (DOOR_CELL[d][k][1] + .5f)*3;
    int upright = DOOR_CELL[d][0][0] == DOOR_CELL[d][1][0];   /* its squares run north to south */
    light_from_probe(upright ? x - 2 : x, upright ? z : z + 2, .08f, .08f);
    Mat at = mT(x, 0, z); draw(&shutterM[upright], &at, NULL, 0);
  }
  for (int i = 0; i < ndecor; i++) {
    if (hypotf(decor[i].x - G.x, decor[i].z - G.z) > 36) continue;
    light_from_probe(decor[i].x, decor[i].z, .05f, .05f); draw(&decor[i].m, NULL, NULL, 0);
  }
}

/* ---------------- menus ---------------- */
enum { M_NONE, M_TITLE, M_PAUSE, M_SETTINGS, M_CONTROLS, M_BENCH };
static int menu = M_TITLE, row = 0, lensOn = 1, volume = 80;
static Loadout kept;   /* the last owned choice of everything, restored when the shop closes */
static const char *SLOT_NAME[4] = { "SIGHT", "MUZZLE", "UNDER BARREL", "MAGAZINE" };
static const char *ATT_NAME[4][4] = { { "IRON", "RED DOT", "HOLO", "3X SCOPE" }, { "NONE", "SUPPRESSOR", "COMPENSATOR", "" }, { "NONE", "FOREGRIP", "FLASHLIGHT", "LASER" }, { "STANDARD", "EXTENDED", "", "" } };
static const int ATT_COUNT[4] = { 4, 3, 4, 2 };
#define BENCH_ROWS 11   /* primary and its four parts, sidearm and its four parts, done */

static void load_save(void) {
  FILE *f = fopen("ux0:data/chestcam/save.txt", "r"); if (!f) return;
  if (fscanf(f, "%d", &G.stash) != 1) G.stash = 0;
  int night, hard, sens, shake, lens_, vol, prim, side_;
  if (fscanf(f, "%d %d %d %d %d %d %d %d", &night, &hard, &sens, &shake, &lens_, &vol, &prim, &side_) == 8) {
    G.night = !!night; G.hard = !!hard; G.sens = (sens < 50 ? 50 : sens > 200 ? 200 : sens)/100.0f; G.shakeAmt = (shake < 0 ? 0 : shake > 150 ? 150 : shake)/100.0f;
    lensOn = !!lens_; volume = vol < 0 ? 0 : vol > 100 ? 100 : vol;
    if (prim >= 0 && prim < NPRIMARY) G.load.prim = prim;
    if (side_ >= NPRIMARY && side_ < GUNS) G.load.side = side_;
    for (int g = 0; g < GUNS; g++) for (int k = 0; k < 4; k++) { int v; if (fscanf(f, "%d", &v) == 1 && v >= 0 && v < ATT_COUNT[k] && (GUN[g].allow[k] >> v & 1)) G.load.att[g][k] = v; }
    int own; if (fscanf(f, "%d", &own) == 1) { G.ownGun |= own; for (int g = 0; g < GUNS; g++) for (int k = 0; k < 4; k++) if (fscanf(f, "%d", &own) == 1) G.ownAtt[g][k] |= own; }
    /* anything not unlocked goes back to what you started with */
    if (!owns_gun(G.load.prim)) G.load.prim = GUN_CARBINE;
    if (!owns_gun(G.load.side)) G.load.side = GUN_PISTOL;
    for (int g = 0; g < GUNS; g++) for (int k = 0; k < 4; k++) if (!owns_att(g, k, G.load.att[g][k])) G.load.att[g][k] = 0;
  }
  fclose(f);
}
static void save(void) {
  sceIoMkdir("ux0:data/chestcam", 0777);
  FILE *f = fopen("ux0:data/chestcam/save.txt", "w"); if (!f) return;
  fprintf(f, "%d\n%d %d %d %d %d %d %d %d\n", G.stash, G.night, G.hard, (int)(G.sens*100 + .5f), (int)(G.shakeAmt*100 + .5f), lensOn, volume, G.load.prim, G.load.side);
  for (int g = 0; g < GUNS; g++) fprintf(f, "%d %d %d %d\n", G.load.att[g][0], G.load.att[g][1], G.load.att[g][2], G.load.att[g][3]);
  fprintf(f, "%d\n", G.ownGun);
  for (int g = 0; g < GUNS; g++) fprintf(f, "%d %d %d %d\n", G.ownAtt[g][0], G.ownAtt[g][1], G.ownAtt[g][2], G.ownAtt[g][3]);
  fclose(f);
}

enum { I_RESUME, I_RESTART, I_SETTINGS, I_CONTROLS, I_LEAVE };
static int pause_items(int *id) {
  int n = 0; id[n++] = I_RESUME;
  if (G.scene != SC_HUB) id[n++] = I_RESTART;
  id[n++] = I_SETTINGS; id[n++] = I_CONTROLS;
  if (G.scene != SC_HUB) id[n++] = I_LEAVE;
  return n;
}
static void click(float rate) { plat_sound(SND_DRY, .35f, rate, NULL, 0); }
static void restart(void) { if (G.mode == MODE_DMZ) game_dmz(); else if (G.level == SUBWAY) game_subway(); else game_zombies(); }
static void cycle(int *v, int count, int allow, int dir) { for (int i = 0; i < count; i++) { *v = (*v + dir + count) % count; if (allow >> *v & 1) return; } }

/* one press of the d-pad, a stick push, X or Circle, while a menu is open */
static void menu_input(int up, int down, int left, int right, int ok, int back, int start) {
  int dir = right - left, move = down - up;
  if (menu == M_TITLE) { if (ok || start) { menu = M_NONE; game_hub(); click(1); } return; }
  if (menu == M_PAUSE) {
    int id[6], n = pause_items(id);
    if (move) { row = (row + move + n) % n; click(1.4f); }
    if (back || start) { menu = M_NONE; click(.8f); return; }
    if (!ok) return;
    click(1);
    switch (id[row]) {
      case I_RESUME: menu = M_NONE; break;
      case I_RESTART: menu = M_NONE; restart(); break;
      case I_SETTINGS: menu = M_SETTINGS; row = 0; break;
      case I_CONTROLS: menu = M_CONTROLS; row = 0; break;
      case I_LEAVE: menu = M_NONE; game_hub(); break;
    }
  } else if (menu == M_SETTINGS) {
    if (move) { row = (row + move + 5) % 5; click(1.4f); }
    if (back || start || (ok && row == 4)) { menu = M_PAUSE; row = 0; save(); click(.8f); return; }
    if (ok && row == 2) dir = 1;
    if (!dir) return;
    click(1.2f);
    if (row == 0) { G.sens += dir*.1f; G.sens = G.sens < .5f ? .5f : G.sens > 2 ? 2 : G.sens; }
    else if (row == 1) { G.shakeAmt += dir*.25f; G.shakeAmt = G.shakeAmt < 0 ? 0 : G.shakeAmt > 1.5f ? 1.5f : G.shakeAmt; }
    else if (row == 2) lensOn = !lensOn;
    else if (row == 3) { volume += dir*10; volume = volume < 0 ? 0 : volume > 100 ? 100 : volume; audio_volume(volume/100.0f); }
  } else if (menu == M_CONTROLS) {
    if (ok || back || start) { menu = M_PAUSE; row = 0; click(.8f); }
  } else if (menu == M_BENCH) {
    if (move) { row = (row + move + BENCH_ROWS) % BENCH_ROWS; click(1.4f); }
    if (back || start || (ok && row == BENCH_ROWS - 1)) { G.load = kept; menu = M_NONE; game_rearm(); save(); plat_sound(SND_SEAT, .6f, 1.3f, NULL, 0); return; }
    if (row == BENCH_ROWS - 1) return;
    int second = row >= 5, k = row % 5, *gun = second ? &G.load.side : &G.load.prim;
    int locked = k == 0 ? !owns_gun(*gun) : !owns_att(*gun, k-1, G.load.att[*gun][k-1]);
    if (ok && locked) {   /* X buys what is being looked at */
      if (k && !owns_gun(*gun)) click(.6f);
      else if (shop_buy(*gun, k - 1, k ? G.load.att[*gun][k-1] : 0)) { plat_sound(SND_BELL, .5f, 1.7f, NULL, 0); plat_sound(SND_SEAT, .7f, 1.2f, NULL, 0); }
      else click(.6f);
    } else {
      if (ok) dir = 1;
      if (!dir) return;
      if (k == 0) { if (second) *gun = *gun == GUN_PISTOL ? GUN_REVOLVER : GUN_PISTOL; else *gun = (*gun + dir + NPRIMARY) % NPRIMARY; }
      else cycle(&G.load.att[*gun][k-1], ATT_COUNT[k-1], GUN[*gun].allow[k-1], dir);
      click(1.2f);
    }
    if (owns_gun(*gun)) {   /* remember it if it is yours */
      if (second) kept.side = *gun; else kept.prim = *gun;
      for (int q = 0; q < 4; q++) if (owns_att(*gun, q, G.load.att[*gun][q])) kept.att[*gun][q] = G.load.att[*gun][q];
    }
    save();
  }
}

static const float WHITE[4] = {1,1,1,.92f}, RED[4] = {1,.25f,.2f,1}, DIM[4] = {1,1,1,.6f}, AMBER[4] = {1,.78f,.3f,1}, GREEN[4] = {.5f,1,.45f,1}, INK[4] = {.02f,.03f,.03f,.82f}, BAR[4] = {.35f,.75f,.35f,.45f};
static Mat ortho = {{ 2.0f/SCR_W,0,0,0, 0,-2.0f/SCR_H,0,0, 0,0,1,0, -1,1,0,1 }};
static void item(float x, float y, float w, int on, const char *name, const char *value) {
  if (on) { box2d(x, y - 6, w, 32, BAR); box2d(x, y - 6, 4, 32, GREEN); }
  text(x + 16, y, 20, on ? WHITE : DIM, name);
  if (value) { char s[48]; snprintf(s, sizeof s, on ? "< %s >" : "%s", value); text(x + w - 14 - strlen(s)*12, y, 20, on ? AMBER : DIM, s); }
}
/* the solid shapes of the open menu; the words go on top in a second pass */
static void draw_menu(int words) {
  char s[96];
#define PANEL(x, y, w, h) do { if (!words) box2d(x, y, w, h, INK); } while (0)
#define ROW(x, y, w, i, name, value) do { if (words) { if (row == (i)) { text((x) + 16, y, 20, WHITE, name); } else text((x) + 16, y, 20, DIM, name); \
    const char *v_ = value; if (v_) { char t_[48]; snprintf(t_, sizeof t_, row == (i) ? "< %s >" : "%s", v_); text((x) + (w) - 14 - strlen(t_)*12, y, 20, row == (i) ? AMBER : DIM, t_); } } \
    else if (row == (i)) { box2d(x, (y) - 6, w, 32, BAR); box2d(x, (y) - 6, 4, 32, GREEN); } } while (0)
  if (menu == M_TITLE) {
    PANEL(220, 150, 520, 230);
    if (words) { centred(480, 180, 64, WHITE, "CHEST CAM"); centred(480, 266, 24, GREEN, "ZOMBIES  -  SUBWAY  -  DMZ"); centred(480, 332, 24, AMBER, "PRESS X TO START"); }
  } else if (menu == M_PAUSE) {
    static const char *name[5] = { "RESUME", "RESTART RUN", "SETTINGS", "CONTROLS", "BACK TO SAFE ROOM" };
    int id[6], n = pause_items(id);
    PANEL(0, 0, 420, SCR_H);
    if (words) { text(40, 50, 44, WHITE, "PAUSED"); }
    for (int i = 0; i < n; i++) ROW(24, 140 + i*44, 372, i, name[id[i]], (const char*)NULL);
    if (words) {
      if (G.scene != SC_HUB && G.mode == MODE_DMZ) { snprintf(s, sizeof s, "LOOT $%d  - LOST IF YOU LEAVE", G.loot); text(40, 400, 16, AMBER, s); }
      else if (G.scene != SC_HUB) { snprintf(s, sizeof s, "ROUND %d   KILLS %d   SCORE %d", G.round, G.kills, G.score); text(40, 400, 16, AMBER, s); }
      for (int i = 0; i < 2; i++) { snprintf(s, sizeof s, "%s  %d / %d", GUN[G.w[i].id].name, G.w[i].ammo, G.w[i].res); text(40, 430 + i*24, 16, i == G.slot ? WHITE : DIM, s); }
      text(40, SCR_H - 34, 16, DIM, "X SELECT   CIRCLE RESUME");
    }
  } else if (menu == M_SETTINGS) {
    PANEL(0, 0, 520, SCR_H);
    if (words) text(40, 50, 36, WHITE, "SETTINGS");
    snprintf(s, sizeof s, "%d%%", (int)(G.sens*100 + .5f)); ROW(24, 140, 470, 0, "LOOK SPEED", s);
    snprintf(s, sizeof s, "%d%%", (int)(G.shakeAmt*100 + .5f)); ROW(24, 184, 470, 1, "CAMERA SHAKE", s);
    ROW(24, 228, 470, 2, "LENS EFFECT", lensOn ? "ON" : "OFF");
    snprintf(s, sizeof s, "%d%%", volume); ROW(24, 272, 470, 3, "VOLUME", s);
    ROW(24, 340, 470, 4, "BACK", (const char*)NULL);
    if (words) text(40, SCR_H - 34, 16, DIM, "LEFT / RIGHT CHANGE   CIRCLE BACK");
  } else if (menu == M_CONTROLS) {
    static const char *t[][2] = { {"LEFT STICK", "MOVE, FORWARD TO RUN"}, {"RIGHT STICK", "LOOK"}, {"R", "FIRE"}, {"L", "AIM"}, {"SQUARE", "RELOAD"}, {"TRIANGLE", "SWAP GUN"}, {"CIRCLE", "SLIDE"}, {"X", "USE, HOLD TO SEARCH"}, {"D-PAD UP", "FLASHLIGHT"}, {"D-PAD LEFT", "KNIFE"}, {"D-PAD RIGHT", "GRENADE"}, {"START", "PAUSE"} };
    PANEL(160, 30, 640, 484);
    if (words) { centred(480, 52, 36, WHITE, "CONTROLS"); for (int i = 0; i < 12; i++) { text(210, 100 + i*30, 20, AMBER, t[i][0]); text(420, 100 + i*30, 20, WHITE, t[i][1]); } centred(480, 472, 16, DIM, "X OR CIRCLE  BACK"); }
  } else if (menu == M_BENCH) {
    PANEL(0, 0, 440, SCR_H);
    if (words) { text(28, 22, 30, WHITE, "GUN SHOP"); snprintf(s, sizeof s, "STASH $%d", G.stash); text(240, 30, 20, AMBER, s); }
    int y = 70;
    for (int i = 0; i < BENCH_ROWS; i++) {
      if (i == BENCH_ROWS - 1) { ROW(16, y + 10, 408, i, "DONE", (const char*)NULL); break; }
      int second = i >= 5, k = i % 5, g = second ? G.load.side : G.load.prim;
      int locked = k == 0 ? !owns_gun(g) : !owns_att(g, k-1, G.load.att[g][k-1]);
      char v[40]; snprintf(v, sizeof v, "%s%s", locked ? "* " : "", k == 0 ? GUN[g].name : ATT_NAME[k-1][G.load.att[g][k-1]]);
      ROW(16, y, 408, i, k == 0 ? (second ? "SIDEARM" : "PRIMARY") : SLOT_NAME[k-1], v);
      y += 39; if (i == 4) y += 14;
    }
    /* how the gun being looked at measures up */
    int g = row >= 5 && row < BENCH_ROWS - 1 ? G.load.side : G.load.prim; const GunDef *d = &GUN[g]; const int *a = G.load.att[g];
    float bars[4] = { d->dmg*d->pellets/171, .072f/d->rate, 1 - d->kick*(a[ATT_MUZZLE] == 2 ? .68f : 1)*(a[ATT_UNDER] == 1 ? .72f : 1)/2.7f, gun_cap(g)/45.0f };
    static const char *bn[4] = { "DAMAGE", "FIRE RATE", "CONTROL", "CAPACITY" };
    PANEL(470, 370, 470, 150);
    for (int i = 0; i < 4; i++) {
      float v = bars[i] < .03f ? .03f : bars[i] > 1 ? 1 : bars[i];
      if (words) text(490, 388 + i*30, 16, DIM, bn[i]); else { float back[4] = {1,1,1,.15f}; box2d(630, 392 + i*30, 290, 10, back); box2d(630, 392 + i*30, 290*v, 10, GREEN); }
    }
    if (words) {
      centred(705, 40, 30, WHITE, d->name); text(28, SCR_H - 30, 16, DIM, "LEFT / RIGHT CHANGE   CIRCLE DONE");
      int k = row % 5, gun = row >= 5 ? G.load.side : G.load.prim;
      if (row < BENCH_ROWS - 1 && (k == 0 ? !owns_gun(gun) : !owns_att(gun, k-1, a[k-1]))) {
        int price = k == 0 ? gun_price(gun) : att_price(k-1, a[k-1]);
        if (k && !owns_gun(gun)) centred(705, 326, 24, AMBER, "BUY THE GUN FIRST");
        else { snprintf(s, sizeof s, G.stash >= price ? "X  BUY  $%d" : "LOCKED  $%d", price); centred(705, 326, 30, G.stash >= price ? GREEN : RED, s); if (G.stash < price) centred(705, 90, 16, DIM, "EARN MORE IN THE DMZ"); }
      }
    }
  }
}

int main(void) {
  scePowerSetArmClockFrequency(444); scePowerSetBusClockFrequency(222);
  scePowerSetGpuClockFrequency(222); scePowerSetGpuXbarClockFrequency(166);
  sceIoRemove("ux0:data/chestcam/log.txt");
  logf_("Chest Cam", "test build 11");
  int shacc = exists("ur0:data/libshacccg.suprx") || exists("ur0:data/external/libshacccg.suprx");
  logf_("libshacccg.suprx:", shacc ? "found" : "MISSING");
  if (!shacc) { logf_("stopping:", "install libshacccg.suprx in ur0:data/ first"); sceKernelDelayThread(500000); sceKernelExitProcess(0); }
  step("starting graphics");
  vglInitExtended(0, SCR_W, SCR_H, 16*1024*1024, SCE_GXM_MULTISAMPLE_NONE);
  step("graphics started");
  shark_install_log_cb(compiler_log); shark_set_warnings_level(SHARK_WARN_LOW);
  vglWaitVblankStart(GL_TRUE);
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);

  static const char *la[6] = {"aP","aN","aC","aUV","aUV2","aM"}, *fa[3] = {"aP","aUV","aC"}, *qa[1] = {"aP"};
  step("shader: lit"); lit = program(LIT_V, LIT_F, la, 6);
  step("shader: sprites"); fx = program(FX_V, FX_F, fa, 3);
  step("shader: text"); txt = program(FX_V, TXT_F, fa, 3);
  step("shader: lens"); lens = program(QUAD_V, LENS_F, qa, 1);
  step("shaders done");
  glUseProgram(lit.p); glUniform1i(glGetUniformLocation(lit.p, "tex"), 0); glUniform1i(glGetUniformLocation(lit.p, "lm"), 1);

  GLuint tFloor = texture("t_floor.rgba",512,512,1), tWall = texture("t_wall.rgba",512,512,1), tCeil = texture("t_ceil.rgba",512,512,1),
         tWood = texture("t_wood.rgba",512,512,1), tGrain = texture("t_grain.rgba",256,256,1), tFont = texture("font.rgba",1024,512,0);
  struct { GLuint lmFloor[2], lmWall[2]; Mesh wall, floor, ceil, detail, column, wood, other, glow[2]; } maps[4];
  for (int i = 0; i < 4; i++) {
    const char *pre = i == 1 ? "b_" : i == 2 ? "s_" : i == SUBWAY ? "u_" : ""; char name[48]; int width = LEVELS[i].n*3, lm = i == 1 ? 512 : 384;
#define F(x) (snprintf(name, sizeof name, "%s%s", pre, x), name)
    for (int n = 0; n < 2; n++) {
      if (i == SUBWAY && n == 0) continue;   /* underground it is always dark */
      maps[i].lmFloor[n] = texture(F(n ? "lm_floor_night.rgba" : "lm_floor_day.rgba"), lm, lm, 0);
      maps[i].lmWall[n] = texture(F(n ? "lm_wall_night.rgba" : "lm_wall_day.rgba"), 1024, 1024, 0);
      probe[i][n] = load(F(n ? "probe_night.bin" : "probe_day.bin"), NULL);
      maps[i].glow[n] = mesh(F(n ? "glow_night" : "glow_day"), width);
    }
    maps[i].wall = mesh(F("wall"), 0); maps[i].floor = mesh(F("floor"), 0); maps[i].ceil = mesh(F("ceil"), 0);
    maps[i].detail = mesh(F("detail"), width); maps[i].column = mesh(F("column"), width); maps[i].wood = mesh(F("props_wood"), width); maps[i].other = mesh(F("props_other"), width);
  }
  Mesh handR = mesh("hand_r",0), armR = mesh("arm_r",0), pkAmmo = mesh("pk_ammo",0), pkHealth = mesh("pk_health",0);
  static const char *hands[5] = { "wrap", "mag", "slap", "pinch", "under" }, *parts[7] = { "hips", "torso", "head", "upper", "fore", "thigh", "shin" };
  Mesh handL[5], armL[5];
  for (int i = 0; i < 5; i++) { char name[32]; snprintf(name, sizeof name, "h_%s", hands[i]); handL[i] = mesh(name, 0); snprintf(name, sizeof name, "a_%s", hands[i]); armL[i] = mesh(name, 0); }
  load_guns();
  for (int z = 0; z < ZKINDS; z++) for (int i = 0; i < 7; i++) { char name[32]; snprintf(name, sizeof name, "z%d_%s", z, parts[i]); zmesh[z][i] = mesh(name, 0); }
  build_extras();
  int bytes; short *pcm = load("sounds.pcm", &bytes);
  step("starting sound"); audio_init(pcm);

  step("all files loaded");
  { char m[64]; snprintf(m, sizeof m, "%d KB", (int)(vglMemFree(VGL_MEM_ALL)/1024)); logf_("graphics memory left:", m); }
  /* the scene is drawn into this picture first, then bent by the lens shader */
  GLuint rtTex, rtFb, rtDepth;
  glGenTextures(1, &rtTex); glBindTexture(GL_TEXTURE_2D, rtTex); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, RT_W, RT_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glGenFramebuffers(1, &rtFb); glBindFramebuffer(GL_FRAMEBUFFER, rtFb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rtTex, 0);
  glGenRenderbuffers(1, &rtDepth); glBindRenderbuffer(GL_RENDERBUFFER, rtDepth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16, RT_W, RT_H);
  glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, rtDepth);

  step("ready to draw");
  int frame = 0;
#define TRACE(x) do { if (frame < 2) step(x); } while (0)
  game_defaults(); load_save(); audio_volume(volume/100.0f); game_hub();
  SceUInt64 last = sceKernelGetProcessTimeWide(); unsigned before = 0, stickBefore = 0; float fps = 30, spin = 0;
  for (;;) {
    SceCtrlData c; sceCtrlPeekBufferPositive(0, &c, 1);
    unsigned hit = c.buttons & ~before; before = c.buttons;
    unsigned stick = (c.ly < 50) | (c.ly > 205) << 1 | (c.lx < 50) << 2 | (c.lx > 205) << 3, push = stick & ~stickBefore; stickBefore = stick;
#define AXIS(v) (fabsf(((v) - 128)/127.0f) < .15f ? 0 : ((v) - 128)/127.0f)
    Pad pad = { AXIS(c.lx), AXIS(c.ly), AXIS(c.rx), AXIS(c.ry), !!(c.buttons & SCE_CTRL_RTRIGGER), !!(c.buttons & SCE_CTRL_LTRIGGER),
                !!(c.buttons & SCE_CTRL_CIRCLE), !!(c.buttons & SCE_CTRL_SQUARE), !!(c.buttons & SCE_CTRL_CROSS), !!(c.buttons & SCE_CTRL_TRIANGLE), !!(c.buttons & SCE_CTRL_UP), !!(c.buttons & SCE_CTRL_LEFT), !!(c.buttons & SCE_CTRL_RIGHT) };
    int frozen = menu != M_NONE;
    if (menu != M_NONE) {
      menu_input((hit & SCE_CTRL_UP) || (push & 1), (hit & SCE_CTRL_DOWN) || (push & 2), (hit & SCE_CTRL_LEFT) || (push & 4), (hit & SCE_CTRL_RIGHT) || (push & 8),
                 !!(hit & SCE_CTRL_CROSS), !!(hit & SCE_CTRL_CIRCLE), !!(hit & SCE_CTRL_START));
    } else if (G.scene == SC_OVER || G.scene == SC_OUT) {
      if (hit & SCE_CTRL_CROSS) restart(); else if (hit & SCE_CTRL_CIRCLE) game_hub();
    } else if (hit & SCE_CTRL_START) { menu = M_PAUSE; row = 0; frozen = 1; click(1); }
    else if ((hit & SCE_CTRL_CROSS) && G.scene == SC_HUB && G.station >= 0) {
      if (G.station == 0) game_zombies(); else if (G.station == 3) game_dmz();
      else if (G.station == 4) { menu = M_BENCH; row = 0; frozen = 1; kept = G.load; }
      else if (G.station == 5) game_subway();
      else { if (G.station == 1) G.hard = !G.hard; else G.night = !G.night; save(); }
      plat_sound(SND_SEAT, .6f, 1.3f, NULL, 0);
    }
    SceUInt64 now = sceKernelGetProcessTimeWide(); float dt = (now - last)/1000000.0f; last = now;
    fps += (1/(dt > .001f ? dt : .001f) - fps)*.05f;
    if (dt > .05f) dt = .05f;
    spin += dt;
    if (menu == M_TITLE) { Pad still = {0}; game_step(&still, dt); }
    else if (!frozen && menu == M_NONE) game_step(&pad, dt);

    if (G.banked) { save(); G.banked = 0; }
    int lv = G.level, n = G.night || lv == SUBWAY; const float *fog = n ? FOG_NIGHT : FOG_DAY, *amb = n ? AMB_NIGHT : AMB_DAY;
    float aspect = 960.0f/544.0f, gfov = 2*atanf(tanf(.73f)/aspect); gfov = gfov < .95f ? .95f : gfov > 1.25f ? 1.25f : gfov;
    Mat VP = mmul(mpersp(G.fov, aspect, .05f, 70), G.view), gunVP = mmul(mpersp(gfov, aspect, .008f, 5), G.view);
    float fwd[3] = { -sinf(G.cy)*cosf(G.cp), sinf(G.cp), -cosf(G.cy)*cosf(G.cp) };
    drawn = 0;

    glBindFramebuffer(GL_FRAMEBUFFER, lensOn ? rtFb : 0); glViewport(0, 0, lensOn ? RT_W : SCR_W, lensOn ? RT_H : SCR_H);
    glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE);
    glClearColor(fog[0], fog[1], fog[2], 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(lit.p); attribs(6); set_rows(lit.vp, &VP, 4);
    v3(lit.eye, G.eye[0], G.eye[1], G.eye[2]); v3(lit.fogCol, fog[0], fog[1], fog[2]);
    v3(lit.torchPos, G.eye[0] + fwd[0]*.25f, G.eye[1] + fwd[1]*.25f, G.eye[2] + fwd[2]*.25f); v3(lit.torchDir, fwd[0], fwd[1], fwd[2]);
    v3(lit.flashPos, G.flashPos[0], G.flashPos[1], G.flashPos[2]);
    float torch = G.torch;
    v3(lit.amb, amb[0], amb[1], amb[2]); v3(lit.dirCol, 0, 0, 0); v3(lit.ldir, 0, 1, 0);
    v4(lit.opt, 1, torch, G.flash*2.4f, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, maps[lv].lmWall[n]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tWall); draw(&maps[lv].wall, NULL, &VP, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, maps[lv].lmFloor[n]); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, tFloor); draw(&maps[lv].floor, NULL, &VP, 0);
    glBindTexture(GL_TEXTURE_2D, tCeil); draw(&maps[lv].ceil, NULL, &VP, 0);
    glBindTexture(GL_TEXTURE_2D, tGrain); draw(&maps[lv].glow[n], NULL, &VP, 0);
    cull_far = lv ? 34 : 0; draw(&maps[lv].detail, NULL, &VP, 0);
    v4(lit.opt, 0, torch, G.flash*2.4f, 0);
    cull_far = lv ? 46 : 0; draw(&maps[lv].column, NULL, &VP, 1); draw(&maps[lv].other, NULL, &VP, 1);
    glBindTexture(GL_TEXTURE_2D, tWood); draw(&maps[lv].wood, NULL, &VP, 1);
    cull_far = 0;

    /* zombies and what they drop */
    v4(lit.opt, 0, torch, G.flash*2.4f, 0); glBindTexture(GL_TEXTURE_2D, tGrain);
    draw_zombies(&VP);
    for (int i = 0; i < MAXK; i++) {
      const Pickup *p = &G.pk[i]; if (p->life <= 0 || (p->life < 5 && sinf(p->life*14) < 0)) continue;
      Mat m = mmul(mT(p->x, .02f + sinf(G.time*3)*.015f, p->z), mRY(G.time));
      light_from_probe(p->x, p->z, .12f, .1f); draw(p->kind ? &pkHealth : &pkAmmo, &m, NULL, 0);
    }
    draw_fixtures();
    for (int i = 0; i < MAXN_; i++) if (G.nade[i].used) {
      const Nade *q = &G.nade[i]; Mat at = mmul(mT(q->p[0], q->p[1], q->p[2]), mRX(q->spin)); light_from_probe(q->p[0], q->p[2], .15f, .15f); draw(&nadeM, &at, NULL, 0);
    }
    if (G.mode == MODE_DMZ && G.scene != SC_HUB) {
      v4(lit.opt, 0, torch, G.flash*2.4f, 0); glUseProgram(lit.p); attribs(6); glBindTexture(GL_TEXTURE_2D, tGrain);
      for (int i = 0; i < G.ncrates; i++) {
        const Crate *cr = &G.crates[i]; if (hypotf(cr->x - G.x, cr->z - G.z) > 40) continue;
        Mat m = mmul(mT(cr->x, 0, cr->z), mS(2.1f)); light_from_probe(cr->x, cr->z, cr->open ? 0 : .08f, .05f); draw(&pkAmmo, &m, NULL, 0);
      }
    }
    glUseProgram(lit.p); attribs(6); v4(lit.opt, 0, torch, G.flash*2.4f, 0); glBindTexture(GL_TEXTURE_2D, tGrain);
    if (G.scene == SC_HUB) for (int g = 0; g < GUNS; g++) {   /* the weapons laid out on the bench */
      Mat at = mmul(mT(g & 1 ? 3.95f : 3.45f, .945f, 11.3f + (g/2)*2.2f + .2f), mRZ(1.5708f)); light_from_probe(4, 13.5f, .08f, .1f); draw_still(g, &at);
    }
    for (int i = 0; i < G.nloose; i++) {
      const Drop *d = &G.drop[i]; light_from_probe(d->m.m[12], d->m.m[14], .08f, .08f);
      draw(d->kind == LOOSE_MAG ? gun_mag(d->gun) : d->kind == LOOSE_CASE ? &caseM : d->kind == LOOSE_SHELL ? &shellM : &loaderM, &d->m, NULL, 0);
    }
    draw_bits(&VP);
    if (G.mode == MODE_DMZ && G.scene != SC_HUB) draw_markers(&VP);
    if (G.laserOn) {
      float right[3] = { G.cam.m[0], G.cam.m[1], G.cam.m[2] }, up[3] = { G.cam.m[4], G.cam.m[5], G.cam.m[6] }, halo[4] = { 1, .05f, .02f, .55f }, core[4] = { 1, .45f, .35f, 1 };
      float d = hypotf(G.laser[0] - G.eye[0], G.laser[2] - G.eye[2]), sz = .012f + d*.0022f;
      sprite(G.laser, sz*2.6f, halo, right, up); sprite(G.laser, sz, core, right, up); flush(&fx, &VP, 1);
    }
    if (G.scene == SC_HUB) draw_stations(&VP);
    TRACE("drew warehouse");
    /* light shafts */
    float shaft[4] = { n ? .3f : 1, n ? .42f : .93f, n ? .8f : .76f, n ? .05f : .085f };
    for (int i = 0; i < LEVELS[lv].nsky; i++) { const float (*SKY)[2] = LEVELS[lv].sky; float a[3] = { SKY[i][0], 3.58f, SKY[i][1] }, b[3] = { SKY[i][0]+.9f, 0, SKY[i][1]+.7f }; ribbon(a, b, 1.15f, 1.35f, shaft); }
    shaft[3] *= .55f;
    for (int i = 0; i < LEVELS[lv].nwindows; i++) { const float *w = LEVELS[lv].windows[i]; float a[3] = { w[0]+w[2]*.05f, 2.65f, w[1]+w[3]*.05f }, b[3] = { w[0]+w[2]*2.6f, .3f, w[1]+w[3]*2.6f }; ribbon(a, b, .8f, 1.25f, shaft); }
    flush(&fx, &VP, 1);

    TRACE("drew light");
    /* gun and hands on top */
    glClear(GL_DEPTH_BUFFER_BIT); glUseProgram(lit.p); attribs(6); set_rows(lit.vp, &gunVP, 4);
    light_from_probe(G.x, G.z, n ? .065f : .1f, n ? .13f : .22f);
    v4(lit.opt, 0, 0, G.flash*1.3f, 0); glBindTexture(GL_TEXTURE_2D, tGrain);
    int wid = G.w[G.slot].id;
    if (menu == M_BENCH) {   /* the chosen gun, turning slowly beside the list */
      int g = row >= 5 && row < BENCH_ROWS - 1 ? G.load.side : G.load.prim;
      Mat at = mmul(G.cam, mT(.2f, .03f, -.8f)); at = mmul(at, mRX(.12f)); at = mmul(at, mRY(1.57f + sinf(spin*.6f)*.55f)); at = mmul(at, mT(0, 0, g < NPRIMARY ? .1f : 0));
      v3(lit.amb, .5f, .5f, .53f); v3(lit.dirCol, .75f, .72f, .68f); v3(lit.ldir, .3f, .85f, .4f);
      v4(lit.opt, 0, 0, 0, 0); draw_still(g, &at);
    } else if (G.knifeT > 0 || G.throwT > 0) {
      if (G.knifeT > 0) draw(&knifeM, &G.knife, NULL, 0);
      else if (G.throwT < .45f) { Mat at = mmul(G.knife, mT(0, -.04f, .045f)); draw(&nadeM, &at, NULL, 0); }
      draw(&handR, &G.knife, NULL, 0); draw(&armR, &G.knifeArm, NULL, 0);
    } else if (!(G.scoped > .9f)) {   /* looking through the scope, so the gun is out of the way */
      draw_gun(wid, &G.gun, &G.slide, &G.cyl, &G.pump);
      if (G.magVis) draw(G.magKind == MAG_SHELL ? &shellM : G.magKind == MAG_LOADER ? &loaderM : gun_mag(wid), &G.mag, NULL, 0);
      draw(&handR, &G.handR, NULL, 0); draw(&armR, &G.armR, NULL, 0); draw(&handL[G.handStyle], &G.handL, NULL, 0); draw(&armL[G.handStyle], &G.armL, NULL, 0);
    }
    if (G.flash > .12f && menu != M_BENCH) {
      float right[3] = { G.cam.m[0], G.cam.m[1], G.cam.m[2] }, up[3] = { G.cam.m[4], G.cam.m[5], G.cam.m[6] }, a = G.flash*1.3f > 1 ? 1 : G.flash*1.3f;
      float outer[4] = { 1, .6f, .2f, a*.85f }, inner[4] = { 1, .95f, .75f, a };
      sprite(G.flashPos, .075f*G.flashSize, outer, right, up); sprite(G.flashPos, .033f*G.flashSize, inner, right, up); flush(&fx, &gunVP, 1);
    }

    TRACE("drew gun");
    /* lens */
    glBindFramebuffer(GL_FRAMEBUFFER, 0); glViewport(0, 0, SCR_W, SCR_H); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND);
    if (lensOn) {
      static const float tri[6] = { -1,-1, 3,-1, -1,3 };
      glUseProgram(lens.p); glBindBuffer(GL_ARRAY_BUFFER, 0); attribs(1); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, rtTex);
      float low = G.hp < 60 ? (60 - G.hp)/110 : 0, dark = G.scene == SC_OVER || G.scene == SC_OUT ? .65f : menu == M_BENCH ? .35f : menu == M_TITLE ? .35f : menu != M_NONE ? .3f : 0;
      v4(lens.p0, fmodf(G.time, 100), aspect, G.hurt + low, dark); v4(lens.sc, menu == M_NONE ? G.scoped : 0, 0, 0, 0); v4(lens.p1, G.blur[0], G.blur[1], 1.0f/RT_W, 1.0f/RT_H);
      glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    TRACE("drew lens");
    /* camera overlay, in screen pixels */
    const float *white = WHITE, *red = RED, *dim = DIM, *amber = AMBER, *green = GREEN; char s[96];
    if (menu != M_NONE) { draw_menu(0); flush(&fx, &ortho, 0); draw_menu(1); }
    else {
    if (!lensOn && G.scoped > 0) scope_overlay(&ortho, G.scoped);
    if (!lensOn && G.hurt > .02f) { float c[4] = { .72f, .02f, .01f, .6f*(G.hurt > 1 ? 1 : G.hurt) }; box2d(0, 0, SCR_W, SCR_H, c); flush(&fx, &ortho, 0); }   /* the lens does this when it is on */
    if (fmodf(G.time, 1.2f) < .8f) { float at[3] = {30, 34, 0}, r[3] = {1,0,0}, u[3] = {0,1,0}; float solid[4] = {1,.2f,.15f,1}; sprite(at, 11, solid, r, u); flush(&fx, &ortho, 0); }
    text(46, 24, 18, red, "REC"); snprintf(s, sizeof s, "%02d:%02d", (int)G.time/60, (int)G.time%60); text(90, 24, 18, white, s);
    SceDateTime d; sceRtcGetCurrentClockLocalTime(&d);
    snprintf(s, sizeof s, "%04d-%02d-%02d %02d:%02d:%02d", d.year, d.month, d.day, d.hour, d.minute, d.second); text(SCR_W-230, 22, 16, white, s);
    text(SCR_W-250, 44, 16, white, "CHEST CAM 4  X60392817");
    snprintf(s, sizeof s, "TEST BUILD 12   %d FPS   %dK TRIS", (int)(fps + .5f), drawn/1000); text(22, SCR_H-24, 13, dim, s);
    if (G.scene == SC_OUT) {
      centred(480, 160, 52, green, "EXTRACTED");
      snprintf(s, sizeof s, "LOOT $%d     KILLS %d", G.loot, G.kills); centred(480, 250, 24, white, s);
      snprintf(s, sizeof s, "STASH $%d", G.stash); centred(480, 286, 28, amber, s);
      centred(480, 346, 24, amber, "X  GO BACK IN"); centred(480, 384, 24, white, "CIRCLE  BACK TO THE SAFE ROOM");
    } else if (G.scene == SC_OVER) {
      centred(480, 160, 52, red, "YOU DIED");
      if (G.mode == MODE_DMZ) snprintf(s, sizeof s, "LOST $%d OF LOOT     KILLS %d", G.loot, G.kills); else snprintf(s, sizeof s, "ROUND %d     KILLS %d     SCORE %d", G.round, G.kills, G.score); centred(480, 250, 24, white, s);
      centred(480, 330, 24, amber, "X  TRY AGAIN"); centred(480, 368, 24, white, "CIRCLE  BACK TO THE SAFE ROOM");
    } else {
      snprintf(s, sizeof s, "%s  %d / %d", GUN[G.w[G.slot].id].name, G.w[G.slot].ammo, G.w[G.slot].res); text(22, SCR_H-52, 20, G.w[G.slot].ammo <= gun_cap(G.w[G.slot].id)/4 ? amber : white, s);
      snprintf(s, sizeof s, "GRENADES %d", G.nades); text(22, SCR_H-80, 16, G.nades ? white : dim, s);
      if (G.scene == SC_PLAY || G.scene == SC_DYING) {
        if (G.mode == MODE_DMZ) {
          snprintf(s, sizeof s, "LOOT $%d", G.loot); text(22, 58, 26, amber, s);
          snprintf(s, sizeof s, "THREAT %d   EXIT %dm", G.round, (int)hypotf(G.exitX - G.x, G.exitZ - G.z)); text(22, 90, 16, green, s);
          float p[3] = { G.exitX, 2.2f, G.exitZ }, x, y;
          if (G.exfil <= 0 && on_screen(&VP, p, lensOn, &x, &y)) centred(x, y, 18, green, "EXIT");
          if (G.crate >= 0) {
            centred(480, 390, 24, amber, "HOLD X TO SEARCH");
            if (G.search > 0) { float bg[4] = {0,0,0,.6f}; box2d(380, 422, 200, 10, bg); box2d(380, 422, 200*G.search, 10, amber); flush(&fx, &ortho, 0); }
          }
          if (G.exfil > 0) {
            int in = hypotf(G.exitX - G.x, G.exitZ - G.z) < 5;
            snprintf(s, sizeof s, in ? "PICKUP IN %d" : "GET BACK TO THE SMOKE  %d", (int)ceilf(EXFIL_TIME - G.exfil)); centred(480, 92, 30, in ? green : red, s);
          }
        } else {
          snprintf(s, sizeof s, "ROUND %d", G.round); text(22, 58, 26, red, s);
          snprintf(s, sizeof s, "ZOMBIES %d   KILLS %d", G.toSpawn + G.alive, G.kills); text(22, 90, 16, white, s);
          snprintf(s, sizeof s, "POINTS %d", G.points); text(22, 112, 24, amber, s);
          if (G.perks) { snprintf(s, sizeof s, "%s%s%s", G.perks >> PERK_RELOAD & 1 ? "QUICK HANDS  " : "", G.perks >> PERK_HEALTH & 1 ? "TOUGH SKIN  " : "", G.perks >> PERK_SPEED & 1 ? "FAST FEET" : ""); text(22, 142, 16, green, s); }
          for (int i = 0; i < G.nbuys; i++) {
            const Buy *b = &G.buys[i]; if (i == G.buy || (b->kind == BUY_DOOR && G.door[b->arg])) continue;
            float p[3] = { b->x, 2.3f, b->z }, x, y;
            if (hypotf(b->x - G.x, b->z - G.z) < 10 && sees(G.x, G.z, b->x, b->z) && on_screen(&VP, p, lensOn, &x, &y)) { buy_label(i, s, sizeof s); centred(x, y, 16, b->kind == BUY_DOOR ? amber : white, s); }
          }
          if (G.buy >= 0) { char t[80]; buy_label(G.buy, s, sizeof s); snprintf(t, sizeof t, "X  %s", s); centred(480, 392, 26, amber, t); }
        }
        snprintf(s, sizeof s, "HEALTH %d%s", (int)ceilf(G.hp), G.hard ? "   HARDCORE" : ""); text(SCR_W-260, SCR_H-52, 20, G.hp < 40 ? red : white, s);
        text(SCR_W-520, SCR_H-24, 13, dim, "D-PAD LEFT KNIFE   D-PAD RIGHT GRENADE");
      } else {
        const char *name[STATIONS] = { "ZOMBIES", G.hard ? "HARDCORE: ON" : "HARDCORE: OFF", G.night ? "NIGHT" : "DAY", "DMZ", "GUN BENCH", "SUBWAY" };
        for (int i = 0; i < STATIONS; i++) {
          float p[3] = { STATION_AT[i][0], 2.0f, STATION_AT[i][1] }, x, y;
          if (sees(G.x, G.z, p[0], p[2]) && on_screen(&VP, p, lensOn, &x, &y)) centred(x, y, i == 0 || i >= 3 ? 24 : 18, i == 0 || i == 5 ? green : i == 1 || i == 3 ? amber : white, name[i]);
        }
        text(22, 58, 22, green, "SAFE ROOM"); snprintf(s, sizeof s, "STASH $%d", G.stash); text(22, 88, 18, amber, s);
        if (G.station >= 0) centred(480, 400, 24, amber, G.station == 0 ? "PRESS X TO START ZOMBIES" : G.station == 1 ? "PRESS X TO TURN HARDCORE ON OR OFF" : G.station == 2 ? "PRESS X TO SWITCH DAY AND NIGHT" : G.station == 3 ? "PRESS X TO GO INTO THE DMZ" : G.station == 4 ? "PRESS X FOR THE GUN SHOP" : "PRESS X TO GO DOWN TO THE SUBWAY");
        text(SCR_W-500, SCR_H-24, 13, dim, "START MENU  R FIRE  TRIANGLE SWAP");
      }
      if (G.msgT > 0 && G.station < 0) centred(480, 130, strlen(G.msg) > 26 ? 22 : 30, white, G.msg);
      if (G.aimK < .3f && G.scene != SC_DYING && G.scene != SC_OUT && G.scene != SC_OVER) { float at[3] = {480, 272, 0}, r[3] = {1,0,0}, u[3] = {0,1,0}, c[4] = {1,1,1,.55f}; sprite(at, 3, c, r, u); flush(&fx, &ortho, 0); }
    }
    }
    flush(&fx, &ortho, 0); glBindTexture(GL_TEXTURE_2D, tFont); flush_list(&txt, &ortho, 0, txv, ntx); ntx = 0;
    if (G.mode == MODE_DMZ && G.scene == SC_PLAY && menu == M_NONE) minimap(SCR_W - 22 - 32*MAP_PX, 72);
    TRACE("drew overlay");
    vglSwapBuffers(GL_FALSE);
    TRACE("frame shown");
    if (frame < 2) frame++;
  }
  return 0;
}
