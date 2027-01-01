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
 X(void,DrawElementsInstancedBaseVertex,(GLenum,GLsizei,GLenum,const void*,GLsizei,GLint)) X(void,BlendFuncSeparate,(GLenum,GLenum,GLenum,GLenum)) X(void,ClipControl,(GLenum,GLenum))
#define X(r,n,a) typedef r (APIENTRY *PF_##n) a; static PF_##n g##n;
GLF(X)
#undef X
static FILE *lg; static void P(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); if (lg) { va_start(a, f); vfprintf(lg, f, a); va_end(a); fflush(lg); } }
static void die(const char *w) { P("STOPPED: %s (GL error 0x%X)\n", w, glGetError()); exit(3); }
static std::map<string, vector<u8>> D; static const int W = 854, H = 480; static string dir = ".";
static void bmp(const string &n, const vector<u8> &a, const vector<u8> &b) { int w = b.size() ? W*2 + 4 : W, rs = (w*3 + 3) & ~3; vector<u8> o(54 + rs*H); BITMAPFILEHEADER f = { 0x4D42, (DWORD)o.size(), 0, 0, 54 }; BITMAPINFOHEADER i = { 40, w, H, 1, 24 }; memcpy(&o[0], &f, 14); memcpy(&o[14], &i, 40);
  for (int y = 0; y < H; y++) for (int s = 0; s < (b.size() ? 2 : 1); s++) for (int x = 0; x < W; x++) { const u8 *p = &(s ? b : a)[(y*W + x)*4]; u8 *q = &o[54 + y*rs + (x + s*(W + 4))*3]; for (int c = 0; c < 3; c++) q[c] = (u8)(sqrtf(p[2 - c]/255.f)*255); } FILE *h = fopen((dir + "/" + n).c_str(), "wb"); if (h) { fwrite(o.data(), 1, o.size(), h); fclose(h); } }
static string rep(string s, const string &a, const string &b, bool must = true) { size_t p = s.find(a); if (p == string::npos) { if (must) { P("text not found: %s\n", a.c_str()); exit(3); } return s; } return s.replace(p, a.size(), b); }
struct Opt { const char *name; int shader = 0, flush = 0, limit = 0, one = -1; int wlimit = 0, wone = -1, blend = 0, wfunc = 0; bool noLeaves = false, flatW = false, opaqueA = false, wBigIb = false, noSolid = false, noDepthTest = false, noDepthWrite = false, noCull = false, oneFbo = false, noBlendW = false, bigBuf = false, solidIsCutout = false, d24 = false, fresh = false, waterFirst = false; };
enum { ASIS, FRAGDEPTH, SIMPLE, NOGRAD, ELSEOUT, LATEKILL, NORGSS, NOFOG, NODISCARD, KILLONLY };
static string edit(string s, int m, const char *thr) {
  string d = string("    if (color.w < ") + thr + ")\n    {\n        discard;\n    }\n"; bool has = s.find(d) != string::npos; size_t e = s.find("    _frag_output_00 = _4"); string last = s.substr(e, s.find('\n', e) - e + 1);
  if (m == FRAGDEPTH) return rep(s, last, last + "    gl_FragDepth = gl_FragCoord.z;\n");
  if (m == NODISCARD) return has ? rep(s, d, "") : s;
  if (m == NORGSS) return rep(s, "_uniform_instance_00_01.UseRgss == 1", "false");
  if (m == NOGRAD) return rep(s, "return textureGrad(source, uv, du, dv);", "return textureLod(source, uv, 0.0);");
  if (m == ELSEOUT && has) return rep(rep(s, d, ""), last, "    if (color.w < " + string(thr) + ") discard; else " + last.substr(4));
  if (m == LATEKILL && has) return rep(rep(s, d, ""), last, last + "    if (color.w < " + thr + ") discard;\n");
  if (m == SIMPLE || m == NOFOG || m == KILLONLY) { size_t k = s.find("void main()"); string b = m == NOFOG ? rep(s.substr(k), last, "    _frag_output_00 = color;\n") : string("void main()\n{\n    vec4 color = texture(_uniform_00_07, _interface_variable_03) * ") + (m == KILLONLY ? "vec4(1.0)" : "_interface_variable_02") + ";\n" + (has ? d : "") + "    _frag_output_00 = color;\n}\n"; return s.substr(0, k) + b; }
  return s;
}
static GLuint prog(const string &vs, const string &fs) { GLuint p = gCreateProgram(); GLint ok; char lo[3000]; for (int i = 0; i < 2; i++) { GLuint s = gCreateShader(i ? 0x8B30 : 0x8B31); const char *t = (i ? fs : vs).c_str(); gShaderSource(s, 1, &t, 0); gCompileShader(s); gGetShaderiv(s, 0x8B81, &ok); if (!ok) { gGetShaderInfoLog(s, 3000, 0, lo); P("%s\n", lo); die("shader"); } gAttachShader(p, s); }
  gLinkProgram(p); gGetProgramiv(p, 0x8B82, &ok); if (!ok) { gGetProgramInfoLog(p, 3000, 0, lo); P("%s\n", lo); die("link"); } for (int i = 0; i < 5; i++) { char n[32]; sprintf(n, "_uniform_00_%02d", i); GLuint b = gGetUniformBlockIndex(p, n); if (b != ~0u) gUniformBlockBinding(p, b, i); }
  gUseProgram(p); for (int i = 0; i < 3; i++) { char n[32]; sprintf(n, "_uniform_00_%02d", 5 + i); GLint l = gGetUniformLocation(p, n); if (l >= 0) gUniform1i(l, i); } return p; }
static GLuint buf[100], bigb[100], tb[100], tbig[100], lm, atlas, sLin, sNear, vao[3], cur[3]; static GLenum depfmt;
static GLuint mkbuf(const char *n, SP size) { auto &d = D[n]; GLuint b; gGenBuffers(1, &b); gBindBuffer(0x8F37, b); gBufferData(0x8F37, size ? size : d.size(), size ? 0 : d.data(), 0x88E8); if (size) gBufferSubData(0x8F37, 0, d.size(), d.data()); return b; }
static GLuint tex(int w, int h, GLenum in, GLenum f, GLenum t) { GLuint x; glGenTextures(1, &x); glBindTexture(GL_TEXTURE_2D, x); glTexParameteri(GL_TEXTURE_2D, 0x813D, 0); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexImage2D(GL_TEXTURE_2D, 0, in, w, h, 0, f, t, 0); return x; }
static void render(const Opt &o, int stages, vector<u8> &c, vector<float> &z, const GLuint *pr) {
  GLuint col = tex(W, H, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE), dep = tex(W, H, o.d24 ? 0x81A6 : 0x8CAC, GL_DEPTH_COMPONENT, GL_FLOAT), fb[3]; gGenFramebuffers(3, fb);
  for (int i = 0; i < 3; i++) { gBindFramebuffer(0x8D40, fb[i]); if (i != 1) gFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, col, 0); if (i != 0) gFramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, dep, 0); if (i == 2 && gCheckFramebufferStatus(0x8D40) != 0x8CD5) die("framebuffer"); }
  glViewport(0, 0, W, H); glEnable(GL_SCISSOR_TEST); glScissor(0, 0, W, H); glDepthMask(1); glDisable(GL_BLEND); const float *fog = (const float*)D["buf11"].data(); glClearColor(fog[0], fog[1], fog[2], 1); glClearDepth(0);
  if (o.oneFbo) { gBindFramebuffer(0x8D40, fb[2]); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); } else { gBindFramebuffer(0x8D40, fb[0]); glClear(GL_COLOR_BUFFER_BIT); gBindFramebuffer(0x8D40, fb[1]); glClear(GL_DEPTH_BUFFER_BIT); gBindFramebuffer(0x8D40, fb[2]); }
  if (o.noDepthTest) glDisable(GL_DEPTH_TEST); else glEnable(GL_DEPTH_TEST); glDepthFunc(GL_GEQUAL); if (o.noCull) glDisable(GL_CULL_FACE); else glEnable(GL_CULL_FACE); if (o.flush) glFlush();
  static const char *sn[] = { "solid", "cutout", "water" }; static const int vb[] = { 3, 65, 72 }; int order[3] = { 0, 1, 2 }; if (o.waterFirst) { order[1] = 2; order[2] = 1; }
  for (int q = 0; q < stages; q++) { int s = order[q]; if ((s == 0 && o.noSolid) || (s == 1 && o.noLeaves)) continue; gBindVertexArray(vao[s]); gBindBuffer(0x8893, s == 2 ? (o.wBigIb ? bigb[73] : buf[73]) : buf[32]); gUseProgram(pr[s]); glDepthMask(s != 0 && o.noDepthWrite ? 0 : 1); glDepthFunc(s == 2 && o.wfunc ? o.wfunc : GL_GEQUAL);
    if (s == 2 && !o.noBlendW) { glEnable(GL_BLEND); static const GLenum bf[][4] = { {770,771,1,771}, {770,771,770,771}, {1,0,1,0}, {770,771,0,1}, {1,1,1,1} }; const GLenum *b = bf[o.blend]; gBlendFuncSeparate(b[0], b[1], b[2], b[3]); } else glDisable(GL_BLEND);
    static const int ub[] = { 53, 16, 17, 4, 11 }, us[] = { 256, 48, 64, 256, 40 }; for (int i = 1; i < 5; i++) gBindBufferRange(0x8A11, i, buf[ub[i]], 0, us[i]);
    gActiveTexture(0x84C0); glBindTexture(0x8C2A, o.bigBuf ? tbig[vb[s]] : tb[vb[s]]); gActiveTexture(0x84C1); glBindTexture(GL_TEXTURE_2D, lm); gBindSampler(1, sLin); gActiveTexture(0x84C2); glBindTexture(GL_TEXTURE_2D, atlas); gBindSampler(2, sNear);
    const int *d = (const int*)D[string(sn[s]) + ".draws"].data(); int n = (int)D[string(sn[s]) + ".draws"].size()/12; if (s == 1 && o.limit) n = min(n, o.limit); if (s == 2 && o.wlimit) n = min(n, o.wlimit);
    for (int i = 0; i < n; i++) { if (s == 2 && o.wone >= 0 && i != o.wone) continue; gBindBufferRange(0x8A11, 0, buf[53], d[i*3 + 2], 256); gDrawElementsInstancedBaseVertex(GL_TRIANGLES, d[i*3], GL_UNSIGNED_SHORT, (void*)(size_t)d[i*3 + 1], 1, 0); if (o.flush == 2) glFinish(); }
    if (o.flush) glFinish(); }
  c.resize(W*H*4); z.resize(W*H); glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, c.data()); glReadPixels(0, 0, W, H, GL_DEPTH_COMPONENT, GL_FLOAT, z.data()); GLenum e = glGetError(); if (e) P("  GL error 0x%X\n", e);
  gBindFramebuffer(0x8D40, 0); gDeleteFramebuffers(3, fb); glDeleteTextures(1, &col); glDeleteTextures(1, &dep);
}
int main(int ac, char **av) {
  bool ref = false; string dat = "replay.dat"; for (int i = 1; i < ac; i++) { string a = av[i]; if (a == "ref") ref = true; else if (!a.compare(0, 4, "out=")) dir = a.substr(4); else if (!a.compare(0, 5, "data=")) dat = a.substr(5); }
  lg = fopen((dir + "/mc-replay.txt").c_str(), "w"); FILE *f = fopen(dat.c_str(), "rb"); if (!f) die("no replay.dat"); char n[33] = ""; unsigned sz; while (fread(n, 1, 32, f) == 32 && fread(&sz, 4, 1, f) == 1) { auto &v = D[n]; v.resize(sz); if (fread(v.data(), 1, sz, f) != sz) die("short data"); } fclose(f);
  SYSTEMTIME t; GetLocalTime(&t); P("== mc-replay %02d:%02d:%02d\n", t.wHour, t.wMinute, t.wSecond);
  WNDCLASSA wc = {}; wc.style = CS_OWNDC; wc.lpfnWndProc = DefWindowProcA; wc.hInstance = GetModuleHandleA(0); wc.lpszClassName = "mcreplay"; RegisterClassA(&wc); HWND w = CreateWindowA("mcreplay", "mc-replay", WS_OVERLAPPEDWINDOW, 0, 0, 640, 360, 0, 0, wc.hInstance, 0); HDC dc = GetDC(w); PIXELFORMATDESCRIPTOR pf = { sizeof pf, 1, PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER, PFD_TYPE_RGBA, 32 }; int k = ChoosePixelFormat(dc, &pf); SetPixelFormat(dc, k, &pf);
  HGLRC a = wglCreateContext(dc); if (!a || !wglMakeCurrent(dc, a)) die("no OpenGL"); typedef HGLRC (WINAPI *CCA)(HDC, HGLRC, const int*); CCA cca = (CCA)wglGetProcAddress("wglCreateContextAttribsARB"); if (cca) { int at[] = { 0x2091, 3, 0x2092, 3, 0x9126, 1, 0 }; HGLRC b = cca(dc, 0, at); if (b) wglMakeCurrent(dc, b); }
  P("OpenGL: %s, %s\n", glGetString(GL_RENDERER), glGetString(GL_VERSION));
  if (HMODULE q = GetModuleHandleA("qcdx12arm64um7180.dll")) { char p[MAX_PATH]; GetModuleFileNameA(q, p, MAX_PATH); unsigned v = *(unsigned*)((u8*)q + 0x415dc); P("driver: %s\nleaf patch: %s (%08X)\n", p, v == 0x5280002d ? "yes" : v == 0x5280004d ? "no" : "unknown", v); }
#define X(r,n,a) g##n = (PF_##n)wglGetProcAddress("gl" #n); if (!g##n) die("gl" #n " missing");
  GLF(X)
#undef X
  glEnable(0x8642); gClipControl(0x8CA1, 0x935F); gGenVertexArrays(3, vao); gBindVertexArray(vao[0]);
  bigb[73] = mkbuf("buf73", 32 << 20); for (int i : { 32, 73, 53, 16, 17, 4, 11 }) buf[i] = mkbuf(("buf" + std::to_string(i)).c_str(), 0);
  for (int i : { 3, 65, 72 }) { string s = "buf" + std::to_string(i); buf[i] = mkbuf(s.c_str(), 0); bigb[i] = mkbuf(s.c_str(), 64 << 20); glGenTextures(1, &tb[i]); glBindTexture(0x8C2A, tb[i]); gTexBuffer(0x8C2A, 36208, buf[i]); glGenTextures(1, &tbig[i]); glBindTexture(0x8C2A, tbig[i]); gTexBuffer(0x8C2A, 36208, bigb[i]); }
  glGenTextures(1, &lm); glBindTexture(GL_TEXTURE_2D, lm); glTexParameteri(GL_TEXTURE_2D, 0x813D, 0); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 16, 16, 0, GL_RGBA, GL_UNSIGNED_BYTE, D["tex3_0"].data()); glGenTextures(1, &atlas); glBindTexture(GL_TEXTURE_2D, atlas); glTexParameteri(GL_TEXTURE_2D, 0x813D, 2); for (int l = 0; l < 3; l++) glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA8, 1024 >> l, 1024 >> l, 0, GL_RGBA, GL_UNSIGNED_BYTE, D["tex36_" + std::to_string(l)].data());
  gGenSamplers(1, &sLin); gGenSamplers(1, &sNear); for (GLuint s : { sLin, sNear }) { gSamplerParameteri(s, GL_TEXTURE_WRAP_S, 0x812F); gSamplerParameteri(s, GL_TEXTURE_WRAP_T, 0x812F); gSamplerParameteri(s, GL_TEXTURE_MAG_FILTER, s == sLin ? GL_LINEAR : GL_NEAREST); gSamplerParameteri(s, GL_TEXTURE_MIN_FILTER, s == sLin ? GL_LINEAR : GL_NEAREST_MIPMAP_LINEAR); }
  if (glGetError()) die("setup");
  vector<Opt> V; auto add = [&](const char *nm) -> Opt& { V.push_back(Opt()); V.back().name = nm; return V.back(); };
  add("as recorded"); add("as recorded, 64 MB buffers").bigBuf = true; add("wait after each group").flush = 1; add("wait after each draw").flush = 2; add("one clear for colour and depth").oneFbo = true;
  add("shader writes depth").shader = FRAGDEPTH; add("short shader").shader = SIMPLE; add("short shader, no light").shader = KILLONLY; add("no mipmap reads").shader = NOGRAD; add("output only when kept").shader = ELSEOUT; add("discard after output").shader = LATEKILL; add("no smoothing branch").shader = NORGSS; add("no fog").shader = NOFOG; add("no discard at all").shader = NODISCARD;
  add("no solid ground").noSolid = true; add("no depth test").noDepthTest = true; add("leaves and water write no depth").noDepthWrite = true; add("no back face removal").noCull = true; add("water without blending").noBlendW = true; add("24 bit depth").d24 = true; add("water before leaves").waterFirst = true; add("ground with the leaf shader").solidIsCutout = true;
  add("no leaves group").noLeaves = true; { Opt &o = add("water alone"); o.noLeaves = o.noSolid = true; } add("ground and leaves with alpha 1").opaqueA = true; add("water in one flat colour").flatW = true;
  add("water: depth always").wfunc = GL_ALWAYS; add("water: depth greater").wfunc = GL_GREATER; add("water: depth lequal").wfunc = GL_LEQUAL; add("water: same blend for alpha").blend = 1; add("water: blend one, zero").blend = 2; add("water: keep alpha").blend = 3; add("water: add colours").blend = 4;
  add("water: 32 MB index buffer").wBigIb = true; add("water: first draw only").wlimit = 1; add("water: first 2 draws").wlimit = 2; add("water: first 5 draws").wlimit = 5; add("water: last draw only").wone = 14;
  static const char *thr[] = { "0.5", "0.5", "0.100000001490116119384765625" }, *sn[] = { "solid", "cutout", "water" }; vector<u8> c[4]; vector<float> z[4]; int bad = 0;
  for (size_t v = 0; v < (ref ? 1 : V.size()); v++) { const Opt &o = V[v]; GLuint pr[3]; for (int s = 0; s < 3; s++) { auto xt = [&](string q) { size_t e = q.find("    _frag_output_00 = _4"); string l = e == string::npos ? "    _frag_output_00 = color;\n" : q.substr(e, q.find('\n', e) - e + 1); if (s == 2 && o.flatW) q = rep(q, l, l + "    _frag_output_00 = vec4(0.1, 0.2, 0.9, 0.7);\n"); if (s < 2 && o.opaqueA) q = rep(q, l, l + "    _frag_output_00.a = 1.0;\n"); return q; }; int src = s == 0 && o.solidIsCutout ? 1 : s; pr[s] = prog(D[string(sn[src]) + ".vs"].size() ? string(D[string(sn[src]) + ".vs"].begin(), D[string(sn[src]) + ".vs"].end()) : "", xt(edit(string(D[string(sn[src]) + ".fs"].begin(), D[string(sn[src]) + ".fs"].end()), o.shader, thr[src]))); }
    P("%2d. %s\n", (int)v + 1, o.name);
    for (int s = 1; s <= 3; s++) { render(o, s, c[s], z[s], pr); string rn = "ref" + std::to_string(s); if (ref) { FILE *h = fopen(("ref/" + rn + "c.raw").c_str(), "wb"); fwrite(c[s].data(), 1, c[s].size(), h); fclose(h); h = fopen(("ref/" + rn + "z.raw").c_str(), "wb"); fwrite(z[s].data(), 4, z[s].size(), h); fclose(h); bmp("ref" + std::to_string(s) + ".bmp", c[s], {}); }
      int ch_hi = 0, ch_lo = 0, up = 0, dn = 0; if (s == 3) for (int i = 0; i < W*H; i++) { if (memcmp(&c[3][i*4], &c[2][i*4], 3)) (c[2][i*4 + 3] > 250 ? ch_hi : ch_lo)++; up += z[3][i] > z[2][i]; dn += z[3][i] < z[2][i]; } int low = 0, cd = 0, zd = 0, cov = 0; auto &rc = D[rn + "c"]; auto &rz = D[rn + "z"]; for (int i = 0; i < W*H; i++) { low += c[s][i*4 + 3] < 120; cov += z[s][i] != 0; if (rc.size()) { int m = 0; for (int j = 0; j < 3; j++) m = max(m, abs(c[s][i*4 + j] - rc[i*4 + j])); cd += m > 10; float r = ((float*)rz.data())[i]; zd += fabsf(z[s][i] - r) > 0.03f*max(r, 1e-4f); } }
      static const char *gn[] = { "", "ground", "+ leaves", "+ water" }; P("    %-9s see-through pixels %6d, colour differs %6d, depth differs %6d, covered %6d", gn[s], low, cd, zd, cov); if (s > 1) { int ch = 0; for (int i = 0; i < W*H; i++) ch += memcmp(&c[s][i*4], &c[s-1][i*4], 3) != 0; P(", changed by this group %6d", ch); if (s == 3 && rc.size()) { int e = 0; auto &r2 = D["ref2c"]; for (int i = 0; i < W*H; i++) e += memcmp(&rc[i*4], &r2[i*4], 3) != 0; P(" (PC %d)", e); } } P("\n"); if (v == 0 && cd > 3000) bad = 1; if (s == 3) { P("              water changed %d opaque and %d see-through pixels; depth moved closer in %d, farther in %d\n", ch_hi, ch_lo, up, dn); char bn[64]; sprintf(bn, "v%02d.bmp", (int)v + 1); if (!ref) bmp(bn, c[3], rc); if (v == 23 && getenv("WATERZ")) { FILE *h = fopen(getenv("WATERZ"), "wb"); fwrite(z[3].data(), 4, z[3].size(), h); fclose(h); } } if (v == 0 && !ref) bmp("replay-step" + std::to_string(s) + ".bmp", c[s], rc); }
    for (GLuint p : pr) gDeleteProgram(p); }
  P(bad ? "\nRESULT: the fault shows up in the replay\n" : "\nRESULT: the replay matches the PC\n"); return bad;
}
