#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string>
#include <vector>
#include <map>
using std::string; using std::vector; typedef unsigned char u8; typedef char GLchar; typedef ptrdiff_t SP;
#define GLF(X) \
 X(GLuint,CreateShader,(GLenum)) X(void,ShaderSource,(GLuint,GLsizei,const GLchar*const*,const GLint*)) X(void,CompileShader,(GLuint)) X(void,GetShaderiv,(GLuint,GLenum,GLint*)) X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) \
 X(GLuint,CreateProgram,(void)) X(void,AttachShader,(GLuint,GLuint)) X(void,LinkProgram,(GLuint)) X(void,GetProgramiv,(GLuint,GLenum,GLint*)) X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) X(void,UseProgram,(GLuint)) X(void,DeleteProgram,(GLuint)) \
 X(GLint,GetUniformLocation,(GLuint,const GLchar*)) X(void,Uniform1i,(GLint,GLint)) X(GLuint,GetUniformBlockIndex,(GLuint,const GLchar*)) X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) \
 X(void,GenBuffers,(GLsizei,GLuint*)) X(void,BindBuffer,(GLenum,GLuint)) X(void,BufferData,(GLenum,SP,const void*,GLenum)) X(void,BufferSubData,(GLenum,SP,SP,const void*)) X(void,BindBufferRange,(GLenum,GLuint,GLuint,SP,SP)) \
 X(void,GenVertexArrays,(GLsizei,GLuint*)) X(void,BindVertexArray,(GLuint)) X(void,ActiveTexture,(GLenum)) X(void,TexBuffer,(GLenum,GLenum,GLuint)) X(void,GenSamplers,(GLsizei,GLuint*)) X(void,BindSampler,(GLuint,GLuint)) X(void,SamplerParameteri,(GLuint,GLenum,GLint)) \
 X(void,GenFramebuffers,(GLsizei,GLuint*)) X(void,BindFramebuffer,(GLenum,GLuint)) X(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint)) X(GLenum,CheckFramebufferStatus,(GLenum)) X(void,DeleteFramebuffers,(GLsizei,const GLuint*)) \
 X(void,DrawElementsInstancedBaseVertex,(GLenum,GLsizei,GLenum,const void*,GLsizei,GLint)) X(void,BlendFuncSeparate,(GLenum,GLenum,GLenum,GLenum)) X(void,ClipControl,(GLenum,GLenum)) \
 X(void*,MapBufferRange,(GLenum,SP,SP,GLbitfield)) X(GLboolean,UnmapBuffer,(GLenum)) X(void,CopyBufferSubData,(GLenum,GLenum,SP,SP,SP)) X(void,DrawArraysInstanced,(GLenum,GLint,GLsizei,GLsizei)) X(void,DrawBuffers,(GLsizei,const GLenum*)) X(void,Enablei,(GLenum,GLuint)) X(void,Disablei,(GLenum,GLuint)) \
 X(void,BindVertexBuffer,(GLuint,GLuint,SP,GLsizei)) X(void,VertexAttribFormat,(GLuint,GLint,GLenum,GLboolean,GLuint)) X(void,VertexAttribIFormat,(GLuint,GLint,GLenum,GLuint)) X(void,VertexAttribBinding,(GLuint,GLuint)) X(void,EnableVertexAttribArray,(GLuint)) X(void*,FenceSync,(GLenum,GLbitfield)) X(GLenum,ClientWaitSync,(void*,GLbitfield,unsigned long long)) X(void,DeleteSync,(void*)) \
 X(void,BlitFramebuffer,(GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLint,GLbitfield,GLenum))
#define X(r,n,a) typedef r (APIENTRY *PF_##n) a; static PF_##n g##n;
GLF(X)
#undef X
static FILE *lg; static void P(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (lg) { va_start(a, f); vfprintf(lg, f, a); va_end(a); fflush(lg); } }
static void die(const char *w) { P("STOPPED: %s (GL error 0x%X)\n", w, glGetError()); exit(3); }
#include <set>
#include <sstream>
static std::map<string, vector<u8>> D; static const int W = 854, H = 480; static string dir = ".";
static void bmp(const string &n, const vector<u8> &a, const vector<u8> &b) { int w = b.size() ? W*2 + 4 : W, rs = (w*3 + 3) & ~3; vector<u8> o(54 + rs*H); BITMAPFILEHEADER f = { 0x4D42, (DWORD)o.size(), 0, 0, 54 }; BITMAPINFOHEADER i = { 40, w, H, 1, 24 }; memcpy(&o[0], &f, 14); memcpy(&o[14], &i, 40);
  for (int y = 0; y < H; y++) for (int s = 0; s < (b.size() ? 2 : 1); s++) for (int x = 0; x < W; x++) { const u8 *p = &(s ? b : a)[(y*W + x)*4]; u8 *q = &o[54 + y*rs + (x + s*(W + 4))*3]; for (int c = 0; c < 3; c++) q[c] = (u8)(sqrtf(p[2 - c]/255.f)*255); } FILE *h = fopen((dir + "/" + n).c_str(), "wb"); if (h) { fwrite(o.data(), 1, o.size(), h); fclose(h); } }

struct Call { string op; int step; vector<long long> a; };
static vector<Call> C; static std::map<int, GLuint> buf, tex, prg, vao, fbo, smp; static std::map<int, vector<u8>> stage; static HDC dc;
static GLuint mktex(int w, int h, GLenum in, GLenum f, GLenum t, const void *p, int l, GLuint x) { if (!x) { glGenTextures(1, &x); } glBindTexture(GL_TEXTURE_2D, x); if (!l) for (GLenum k : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER }) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST); glTexImage2D(GL_TEXTURE_2D, l, in, w, h, 0, f, t, p); return x; }
static string S(const string &n) { auto &d = D[n]; return string(d.begin(), d.end()); }
static GLuint mkprog(int id) { string b = "prog" + std::to_string(id); GLuint p = gCreateProgram(); GLint ok; char lo[3000]; for (int i = 0; i < 2; i++) { GLuint s = gCreateShader(i ? 0x8B30 : 0x8B31); string t = S(b + (i ? ".f" : ".v")); const char *q = t.c_str(); gShaderSource(s, 1, &q, 0); gCompileShader(s); gGetShaderiv(s, 0x8B81, &ok); if (!ok) { gGetShaderInfoLog(s, 3000, 0, lo); P("prog %d: %s\n", id, lo); die("shader"); } gAttachShader(p, s); }
  gLinkProgram(p); gGetProgramiv(p, 0x8B82, &ok); if (!ok) { gGetProgramInfoLog(p, 3000, 0, lo); P("%s\n", lo); die("link"); } gUseProgram(p);
  std::istringstream f(S(b + ".i")); string l; std::map<int, string> un, bn; char n[200]; int x, y; while (std::getline(f, l)) { if (sscanf(l.c_str(), "// uniform %199s at %d", n, &x) == 2) un[x] = n; else if (sscanf(l.c_str(), "// block index %d binding %d", &x, &y) == 2) { GLuint q = gGetUniformBlockIndex(p, bn[x].c_str()); if (q != ~0u) gUniformBlockBinding(p, q, y); } else if (sscanf(l.c_str(), "// block %199s index %d", n, &x) == 2) bn[x] = n; else if (sscanf(l.c_str(), "// set %d = %d", &x, &y) == 2) { GLint q = gGetUniformLocation(p, un[x].c_str()); if (q >= 0) gUniform1i(q, y); } } return p; }
static void attr(int loc, int n, GLenum t, bool norm, bool integer, int off) { gEnableVertexAttribArray(loc); if (integer) gVertexAttribIFormat(loc, n, t, off); else gVertexAttribFormat(loc, n, t, norm, off); gVertexAttribBinding(loc, 0); }
static void build() {
  for (auto &e : D) { int id, l; if (sscanf(e.first.c_str(), "buf%d", &id) == 1) { unsigned sz = *(unsigned*)e.second.data(); GLuint b; gGenBuffers(1, &b); buf[id] = b; gBindBuffer(0x8F37, b); gBufferData(0x8F37, sz, 0, 0x88E4); if (e.second.size() > 4) gBufferSubData(0x8F37, 0, e.second.size() - 4, e.second.data() + 4); e.second.resize(sz < (1 << 20) ? sz + 4 : e.second.size()); }
    else if (sscanf(e.first.c_str(), "tex%d.%d", &id, &l) == 2) { unsigned *q = (unsigned*)e.second.data(); tex[id] = mktex(q[0], q[1], GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, q + 2, l, tex.count(id) ? tex[id] : 0); glTexParameteri(GL_TEXTURE_2D, 0x813D, l); }
    else if (sscanf(e.first.c_str(), "prog%d.%c", &id, (char*)&l) == 2 && (char)l == 'i') prg[id] = mkprog(id); }
  tex[6] = mktex(W, H, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 0, 0, 0); tex[7] = mktex(W, H, 0x8CAC, GL_DEPTH_COMPONENT, GL_FLOAT, 0, 0, 0); tex[717] = mktex(W, H, 0x822E, GL_RED, GL_FLOAT, 0, 0, 0); for (int i : { 6, 7, 717 }) { glBindTexture(GL_TEXTURE_2D, tex[i]); glTexParameteri(GL_TEXTURE_2D, 0x813D, 0); }
  auto fb = [&](int id, int c, int cl, int d) { GLuint f; gGenFramebuffers(1, &f); fbo[id] = f; gBindFramebuffer(0x8D40, f); if (c) gFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, tex[c], cl); if (d) gFramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, tex[d], 0); if (!c) glDrawBuffer(GL_NONE); };
  fb(11, 36, 0, 0); fb(12, 36, 1, 0); fb(13, 36, 2, 0); fb(5, 23, 0, 0); fb(19, 5, 0, 0); fb(2, 0, 0, 0); fb(4, 6, 0, 0); fb(20, 0, 0, 7); fb(3, 6, 0, 7); gBindFramebuffer(0x8D40, fbo[2]); glDrawBuffer(0x8CE0);
  for (int i : { 2, 25, 26, 32, 33 }) { GLuint s; gGenSamplers(1, &s); smp[i] = s; gSamplerParameteri(s, GL_TEXTURE_WRAP_S, 0x812F); gSamplerParameteri(s, GL_TEXTURE_WRAP_T, 0x812F); gSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, i == 32 ? GL_LINEAR : GL_NEAREST); gSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, i == 32 ? GL_LINEAR : i == 33 ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST); }
  std::map<int, int> st; int cur = 0; std::set<int> ids; for (auto &c : C) { if (c.op == "BindVertexArray") ids.insert(cur = (int)c.a[0]); if (c.op == "BindVertexBuffer") st[cur] = (int)c.a[3]; }
  for (int i : ids) { GLuint v; gGenVertexArrays(1, &v); vao[i] = v; gBindVertexArray(v); int s = st[i]; if (s) attr(0, 3, GL_FLOAT, 0, 0, 0); if (s == 36) { attr(1, 4, GL_UNSIGNED_BYTE, 1, 0, 12); attr(2, 2, GL_FLOAT, 0, 0, 16); attr(3, 2, GL_SHORT, 0, 1, 24); attr(4, 2, GL_SHORT, 0, 1, 28); attr(5, 4, GL_BYTE, 1, 0, 32); } if (s == 28 || s == 24) { attr(1, 2, GL_FLOAT, 0, 0, 12); attr(2, 4, GL_UNSIGNED_BYTE, 1, 0, 20); } if (s == 28) attr(3, 2, GL_SHORT, 0, 1, 24); if (s == 20) attr(1, 2, GL_FLOAT, 0, 0, 12); }
  int rs = 0, wr = 0; for (auto &c : C) { if (c.op == "BindBuffer") { if (c.a[0] == 36662) rs = (int)c.a[1]; if (c.a[0] == 36663) wr = (int)c.a[1]; } if (c.op == "CopyBufferSubData" && !D.count("buf" + std::to_string(rs))) { auto &s = stage[rs]; s.resize(262144); auto &d = D["buf" + std::to_string(wr)]; for (long long i = 0; i < c.a[4]; i++) if ((size_t)(4 + c.a[3] + i) < d.size()) s[c.a[2] + i] = d[4 + c.a[3] + i]; } }
  for (auto &s : stage) { GLuint b; gGenBuffers(1, &b); buf[s.first] = b; gBindBuffer(0x8F37, b); gBufferData(0x8F37, 262144, 0, 0x88E8); }
  GLenum e = glGetError(); if (e) { P("setup error 0x%X\n", e); }
}
struct Opt { const char *name; std::set<int> skip; int frames = 6, sync = 0; bool noMap = false, noPresent = false, eyesWrite = false, noTexParam = false, evFlush = false; };
static void frame(const Opt &o) {
  static std::map<int, int> bb; void *sy = 0; int bd = 0; int done = 0;
  for (auto &c : C) { auto &a = c.a; const string &p = c.op; bool sk = o.skip.count(c.step) != 0;
    if (c.step == 60 && done == 0) { done = 1; if (o.sync == 1) glFinish(); if (o.sync == 2) glFlush(); } if (c.step == 61 && done == 1) { done = 2; if (o.sync == 3) glFinish(); }
#define Z(i) (int)a[i]
    if (p == "BindBufferRange") gBindBufferRange(Z(0), Z(1), buf[Z(2)], a[3], a[4]); else if (p == "TexParameteri") { if (!o.noTexParam) glTexParameteri(Z(0), Z(1), Z(2)); } else if (p == "BindSampler") gBindSampler(Z(0), Z(1) ? smp[Z(1)] : 0); else if (p == "ActiveTexture") gActiveTexture(Z(0));
    else if (p == "BindTexture") { if (Z(0) == 3553) glBindTexture(GL_TEXTURE_2D, Z(1) ? tex[Z(1)] : 0); else { GLuint &t = tex[100000 + Z(1)]; if (!t) glGenTextures(1, &t); glBindTexture(Z(0), t); } }
    else if (p == "TexBuffer") gTexBuffer(Z(0), Z(1), buf[Z(2)]); else if (p == "BindVertexArray") gBindVertexArray(Z(0) ? vao[Z(0)] : 0); else if (p == "BindBuffer") { bb[Z(0)] = Z(1); gBindBuffer(Z(0), Z(1) ? buf[Z(1)] : 0); }
    else if (p == "BindVertexBuffer") gBindVertexBuffer(Z(0), buf[Z(1)], a[2], Z(3)); else if (p == "UseProgram") gUseProgram(prg[Z(0)]);
    else if (p == "DrawArraysInstanced") { if (!sk) gDrawArraysInstanced(Z(0), Z(1), Z(2), Z(3)); } else if (p == "DrawElementsInstancedBaseVertex") { if (!sk) gDrawElementsInstancedBaseVertex(Z(0), Z(1), Z(2), (void*)a[3], Z(4), Z(5)); } else if (p == "Clear") { if (!sk) glClear(Z(0)); }
    else if (p == "MapBufferRange" || p == "BufferSubData") { if (o.noMap) continue; int b = bb[Z(0)]; long long off = a[1], n = a[2]; const u8 *s = 0; if (stage.count(b)) s = stage[b].data() + off; else { auto &d = D["buf" + std::to_string(b)]; if (d.size() >= (size_t)(4 + off + n)) s = d.data() + 4 + off; } if (p == "BufferSubData") { if (s) gBufferSubData(Z(0), off, n, s); } else { void *m = gMapBufferRange(Z(0), off, n, Z(3)); if (!m) die("map"); if (s) memcpy(m, s, (size_t)n); } }
    else if (p == "UnmapBuffer") { if (!o.noMap) gUnmapBuffer(Z(0)); } else if (p == "CopyBufferSubData") { if (!o.noMap) gCopyBufferSubData(Z(0), Z(1), a[2], a[3], a[4]); }
    else if (p == "BindFramebuffer") gBindFramebuffer(Z(0), Z(1) ? fbo[Z(1)] : 0); else if (p == "FramebufferTexture2D") gFramebufferTexture2D(Z(0), Z(1), Z(2), Z(3) ? tex[Z(3)] : 0, Z(4)); else if (p == "DrawBuffers") { GLenum q = 0x8CE0; gDrawBuffers(1, &q); } else if (p == "DrawBuffer") glDrawBuffer(Z(0));
    else if (p == "Enable") glEnable(Z(0)); else if (p == "Disable") glDisable(Z(0)); else if (p == "Enablei") gEnablei(Z(0), Z(1)); else if (p == "Disablei") gDisablei(Z(0), Z(1)); else if (p == "DepthMask") glDepthMask(o.eyesWrite && c.step == 58 ? 1 : Z(0)); else if (p == "PolygonMode") glPolygonMode(Z(0), Z(1)); else if (p == "BlendFuncSeparate") gBlendFuncSeparate(Z(0), Z(1), Z(2), Z(3));
    else if (p == "Scissor") glScissor(Z(0), Z(1), Z(2), Z(3)); else if (p == "Viewport") glViewport(Z(0), Z(1), Z(2), Z(3)); else if (p == "StencilMask") glStencilMask((GLuint)a[0]); else if (p == "ClearDepth") glClearDepth(0); else if (p == "ClearColor") { if (bd++ == 0) glClearColor(-1, -1, -1, -1); else glClearColor(0.0326931f, 0.0367797f, 0.0636834f, 1); }
    else if (p == "FenceSync") sy = gFenceSync(0x9117, 0); else if (p == "ClientWaitSync") { if (sy) { gClientWaitSync(sy, 1, 0); gDeleteSync(sy); sy = 0; } } else if (p == "BlitFramebuffer") { if (!o.noPresent) gBlitFramebuffer(0, 0, W, H, 0, 0, W, H, GL_COLOR_BUFFER_BIT, GL_NEAREST); }
    else { static std::set<string> seen; if (seen.insert(p).second) P("  not repeated: %s\n", p.c_str()); } }
  if (!o.noPresent) SwapBuffers(dc); MSG m; while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
}
static void grab(vector<u8> &c) { GLuint f; gGenFramebuffers(1, &f); gBindFramebuffer(0x8CA8, f); gFramebufferTexture2D(0x8CA8, 0x8CE0, GL_TEXTURE_2D, tex[6], 0); c.resize(W*H*4); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, c.data()); gBindFramebuffer(0x8CA8, 0); gDeleteFramebuffers(1, &f); }
int main(int ac, char **av) {
  bool ref = false; string dat = "frame.dat"; int only = 0; for (int i = 1; i < ac; i++) { string a = av[i]; if (a == "ref") ref = true; else if (!a.compare(0, 4, "out=")) dir = a.substr(4); else if (!a.compare(0, 5, "data=")) dat = a.substr(5); else only = atoi(av[i]); }
  lg = fopen((dir + "/mc-frame.txt").c_str(), "w"); FILE *f = fopen(dat.c_str(), "rb"); if (!f) die("no frame.dat"); char n[33] = ""; unsigned sz; while (fread(n, 1, 32, f) == 32 && fread(&sz, 4, 1, f) == 1) { auto &v = D[n]; v.resize(sz); if (sz && fread(v.data(), 1, sz, f) != sz) die("short data"); } fclose(f);
  SYSTEMTIME t; GetLocalTime(&t); P("== mc-frame %02d:%02d:%02d\n", t.wHour, t.wMinute, t.wSecond);
  WNDCLASSA wc = {}; wc.style = CS_OWNDC; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(0); wc.lpszClassName = "mcreplay"; RegisterClassA(&wc); HWND w = CreateWindowA("mcreplay", "mc-frame", WS_OVERLAPPEDWINDOW, 60, 60, 870, 520, 0, 0, wc.hInstance, 0); ShowWindow(w, SW_SHOWNOACTIVATE); dc = GetDC(w); PIXELFORMATDESCRIPTOR pf = { sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 }; int k = ChoosePixelFormat(dc, &pf); SetPixelFormat(dc, k, &pf);
  HGLRC a = wglCreateContext(dc); if (!a || !wglMakeCurrent(dc, a)) die("no OpenGL"); typedef HGLRC (WINAPI *CCA)(HDC, HGLRC, const int*); CCA cca = (CCA)wglGetProcAddress("wglCreateContextAttribsARB"); if (cca) { int at[] = { 0x2091, 3, 0x2092, 3, 0x9126, 1, 0 }; HGLRC b = cca(dc, 0, at); if (b) wglMakeCurrent(dc, b); }
  P("OpenGL: %s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
  if (HMODULE q = GetModuleHandleA("qcdx12arm64um7180.dll")) { char p[MAX_PATH]; GetModuleFileNameA(q, p, MAX_PATH); unsigned v = *(unsigned*)((u8*)q + 0x415dc); P("driver: %s\nleaf patch: %s (%08X)\n", p, v == 0x5280002d ? "yes" : v == 0x5280004d ? "no" : "unknown", v); }
#define X(r,n,a) g##n = (PF_##n)wglGetProcAddress("gl" #n); if (!g##n) die("gl" #n " missing");
  GLF(X)
#undef X
  { std::istringstream q(S("calls")); string l; int st = 0; while (std::getline(q, l)) { if (l.empty() || l[0] == '[' || l[0] == ']') continue; if (!l.compare(0, 8, "== step ")) { st = atoi(l.c_str() + 8); continue; } std::istringstream z(l); Call c; c.step = st; z >> c.op; string w2; while (z >> w2) c.a.push_back(c.op == "DrawBuffers" ? 0 : _strtoi64(w2.c_str() + (w2[0] == '@'), 0, 10)); C.push_back(c); } P("%d calls\n", (int)C.size()); }
  glEnable(0x884F); glEnable(0x8642); glEnable(GL_CULL_FACE); glDepthFunc(GL_GEQUAL); gClipControl(0x8CA1, 0x935F); build();
  auto rg = [](int a, int b) { std::set<int> s; for (int i = a; i <= b; i++) s.insert(i); return s; }; auto un = [](std::set<int> a, std::set<int> b) { a.insert(b.begin(), b.end()); return a; };
  vector<Opt> V; auto add = [&](const char *nm, std::set<int> s) -> Opt& { V.push_back(Opt()); V.back().name = nm; V.back().skip = s; return V.back(); };
  add("whole frame", {}); add("one frame only", {}).frames = 1; add("without the water (reference only)", { 60 });
  add("skip texture animation", rg(1, 46)); add("skip light map", { 47 }); add("skip water mask clear", { 48 }); add("skip sky", rg(51, 54)); add("skip animals", { 57 }); add("skip particles", { 58 }); add("skip glowing eyes", { 59 }); add("skip animals, particles, eyes", rg(57, 59)); add("skip clouds", { 61 }); add("skip hand", { 63 }); add("skip the depth clears after the world", { 62, 64 }); add("skip hand, menu, clears", rg(62, 66)); add("skip menu", { 65, 66 });
  std::set<int> base; for (int i = 1; i <= 66; i++) if (i != 49 && i != 50 && i != 55 && i != 56 && i != 60) base.insert(i); auto ex = [&](std::set<int> k) { auto s = base; for (int i : k) s.erase(i); return s; };
  add("world only", base); add("world only, no uploads", base).noMap = true; add("world + sky", ex(rg(51, 54))); add("world + animals", ex({ 57 })); add("world + particles", ex({ 58 })); add("world + eyes", ex({ 59 })); add("world + clouds", ex({ 61 })); add("world + clears", ex({ 62, 64 })); add("world + hand", ex({ 63 })); add("world + menu", ex({ 65, 66 })); add("world + animation", ex(rg(1, 46)));
  add("no uploads", {}).noMap = true; add("no window output", {}).noPresent = true; add("eyes write depth", {}).eyesWrite = true; add("no texture settings", {}).noTexParam = true; add("wait before water", {}).sync = 1; add("submit before water", {}).sync = 2; add("wait after water", {}).sync = 3; add("whole frame again", {});
  vector<u8> c, full = D["reffull"], dry = D["refdry"]; int bad = 0, sea = 0; vector<char> mask(W*H); if (full.size()) for (int i = 0; i < W*H; i++) { int m = 0; for (int k = 0; k < 3; k++) m = max(m, abs(full[i*4 + k] - dry[i*4 + k])); mask[i] = m > 12; sea += mask[i]; } P("sea pixels in the reference: %d\n", sea);
  for (int v = 0; v < (int)V.size(); v++) { if ((only && v + 1 != only) || (ref && v != 0 && v != 2)) continue; Opt &o = V[v]; DWORD t0 = GetTickCount(); for (int i = 0; i < o.frames; i++) frame(o); grab(c); GLenum e = glGetError(); int ok = 0, no = 0, other = 0, leak = 0; if (full.size()) for (int i = 0; i < W*H; i++) { int a = 0, b = 0; for (int k = 0; k < 3; k++) { a += abs(c[i*4 + k] - full[i*4 + k]); b += abs(c[i*4 + k] - dry[i*4 + k]); } if (mask[i]) (a < b ? ok : no)++; else { other += a > 30; leak += a > 30 && c[i*4 + 2] > c[i*4] + 25; } }
    P("%2d. %-38s sea right %6d, sea missing %6d, elsewhere different %6d (bluish %6d), %lu ms%s\n", v + 1, o.name, ok, no, other, leak, GetTickCount() - t0, e ? " GL ERROR" : ""); if (v == 0 && no > sea/4) bad = 1;
    if (ref) { FILE *h = fopen(v ? "ref/refdry.raw" : "ref/reffull.raw", "wb"); fwrite(c.data(), 1, c.size(), h); fclose(h); } char bn[64]; sprintf(bn, "f%02d.bmp", v + 1); bmp(bn, c, {}); }
  P(bad ? "\nRESULT: the fault shows up\n" : "\nRESULT: the sea is there\n"); return bad;
}
