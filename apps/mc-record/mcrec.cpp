#include <windows.h>
#include <GL/gl.h>
#include <stdio.h>
#include <stdint.h>
#include <string>
#include <map>
#include <set>
#include <vector>
#include <mutex>
typedef char GLchar; typedef ptrdiff_t SP;
static HMODULE sys; static FILE *lg; static std::string out; static DWORD tid; static std::mutex mx;
enum { IDLE, LOG, SNAP }; static int mode, group_, target, total; static uint64_t cur = ~0ull; static DWORD doneAt;
static GLuint prog, dfb, rfb; static const int MAXSTEP = 90;
static std::map<GLuint, std::string> src; static std::map<GLuint, std::vector<GLuint>> att; static std::map<GLuint, std::string> info; static std::set<GLuint> usedP, usedB, usedT;
static bool on() { return mode == LOG && GetCurrentThreadId() == tid; }
static void a1(int v) { fprintf(lg, " %d", v); } static void a1(unsigned v) { fprintf(lg, " %u", v); } static void a1(float v) { fprintf(lg, " %g", v); } static void a1(double v) { fprintf(lg, " %g", v); } static void a1(unsigned char v) { fprintf(lg, " %d", v); }
static void a1(long long v) { fprintf(lg, " %lld", v); } static void a1(unsigned long long v) { fprintf(lg, " %llu", v); } static void a1(const void *p) { fprintf(lg, " @%llu", (unsigned long long)p); }
template<class... A> static void L(const char *n, A... a) { if (!on()) return; fputs(n, lg); int d[] = { 0, (a1(a), 0)... }; (void)d; fputc('\n', lg); }
template<class F> static F R(const char *n) { typedef PROC(WINAPI *G)(LPCSTR); static G g = (G)GetProcAddress(sys, "wglGetProcAddress"); PROC p = g(n); if (!p || (INT_PTR)p < 4) p = GetProcAddress(sys, n); return (F)p; }
#define REAL(r, n, p) typedef r (APIENTRY *T_##n) p; static T_##n r_##n;
#define PLAIN(X) \
 X(void,Viewport,(int a,int b,int c,int d),(a,b,c,d)) X(void,Scissor,(int a,int b,int c,int d),(a,b,c,d)) X(void,Enable,(GLenum a),(a)) X(void,Disable,(GLenum a),(a)) X(void,Enablei,(GLenum a,GLuint b),(a,b)) X(void,Disablei,(GLenum a,GLuint b),(a,b)) \
 X(void,DepthFunc,(GLenum a),(a)) X(void,DepthMask,(GLboolean a),(a)) X(void,ColorMaski,(GLuint i,GLboolean a,GLboolean b,GLboolean c,GLboolean d),(i,a,b,c,d)) X(void,BlendFuncSeparate,(GLenum a,GLenum b,GLenum c,GLenum d),(a,b,c,d)) X(void,BlendEquationSeparate,(GLenum a,GLenum b),(a,b)) \
 X(void,PolygonOffset,(float a,float b),(a,b)) X(void,PolygonMode,(GLenum a,GLenum b),(a,b)) X(void,ClearColor,(float a,float b,float c,float d),(a,b,c,d)) X(void,ClearDepth,(double a),(a)) X(void,DrawBuffer,(GLenum a),(a)) X(void,StencilMask,(GLuint a),(a)) \
 X(void,ActiveTexture,(GLenum a),(a)) X(void,BindSampler,(GLuint a,GLuint b),(a,b)) X(void,TexParameteri,(GLenum a,GLenum b,int c),(a,b,c)) X(void,BindVertexArray,(GLuint a),(a)) X(void,Finish,(void),()) X(void,Flush,(void),()) \
 X(void,BufferSubData,(GLenum a,SP b,SP c,const void*d),(a,b,c,d)) X(void,NamedBufferSubData,(GLuint a,SP b,SP c,const void*d),(a,b,c,d)) X(void,BufferData,(GLenum a,SP b,const void*c,GLenum d),(a,b,c,d)) X(void,NamedBufferData,(GLuint a,SP b,const void*c,GLenum d),(a,b,c,d)) \
 X(void*,MapBufferRange,(GLenum a,SP b,SP c,GLbitfield d),(a,b,c,d)) X(void*,MapNamedBufferRange,(GLuint a,SP b,SP c,GLbitfield d),(a,b,c,d)) X(GLboolean,UnmapBuffer,(GLenum a),(a)) X(GLboolean,UnmapNamedBuffer,(GLuint a),(a)) X(void,FlushMappedBufferRange,(GLenum a,SP b,SP c),(a,b,c)) X(void,FlushMappedNamedBufferRange,(GLuint a,SP b,SP c),(a,b,c)) \
 X(void,CopyBufferSubData,(GLenum a,GLenum b,SP c,SP d,SP e),(a,b,c,d,e)) X(void,CopyNamedBufferSubData,(GLuint a,GLuint b,SP c,SP d,SP e),(a,b,c,d,e)) X(void,TexSubImage2D,(GLenum a,int b,int c,int d,int e,int f,GLenum g,GLenum h,const void*p),(a,b,c,d,e,f,g,h,p)) \
 X(void,TexImage2D,(GLenum a,int b,int c,int d,int e,int f,GLenum g,GLenum h,const void*p),(a,b,c,d,e,f,g,h,p)) X(void*,FenceSync,(GLenum a,GLbitfield b),(a,b)) X(GLenum,ClientWaitSync,(void*a,GLbitfield b,unsigned long long c),(a,b,c)) X(void,DeleteBuffers,(int n,const GLuint*a),(n,a)) X(void,DeleteTextures,(int n,const GLuint*a),(n,a)) \
 X(void,VertexAttribBinding,(GLuint a,GLuint b),(a,b)) X(void,ProvokingVertex,(GLenum a),(a)) X(void,TextureBarrier,(void),())
struct Q { const char *n; template<class... A> void operator()(A... z) { L(n, z...); } };
#define X(r,n,p,a) REAL(r,n,p) static r APIENTRY h_##n p { Q q{#n}; q a; return r_##n a; }
PLAIN(X)
#undef X
#define RD(X) X(void,GetIntegerv,(GLenum,GLint*)) X(void,GetBooleanv,(GLenum,GLboolean*)) X(void,GetFloatv,(GLenum,GLfloat*)) X(void,ReadPixels,(int,int,int,int,GLenum,GLenum,void*)) X(void,PixelStorei,(GLenum,int)) X(void,GetFramebufferAttachmentParameteriv,(GLenum,GLenum,GLenum,GLint*)) X(void,GetTexLevelParameteriv,(GLenum,int,GLenum,GLint*)) \
 X(void,GetTexImage,(GLenum,int,GLenum,GLenum,void*)) X(void,GetBufferSubData,(GLenum,SP,SP,void*)) X(void,GetBufferParameteriv,(GLenum,GLenum,GLint*)) X(GLboolean,IsEnabled,(GLenum)) X(GLenum,GetError,(void)) X(const GLubyte*,GetString,(GLenum)) X(void,ColorMask,(GLboolean,GLboolean,GLboolean,GLboolean))
#define X(r,n,p) REAL(r,n,p)
RD(X)
#undef X
REAL(void,BindFramebuffer,(GLenum,GLuint)) REAL(void,UseProgram,(GLuint)) REAL(void,BindTexture,(GLenum,GLuint)) REAL(void,BindBuffer,(GLenum,GLuint)) REAL(void,Clear,(GLbitfield)) REAL(void,BindBufferRange,(GLenum,GLuint,GLuint,SP,SP)) REAL(void,BindVertexBuffer,(GLuint,GLuint,SP,int)) REAL(void,TexBuffer,(GLenum,GLenum,GLuint))
REAL(void,NamedFramebufferTexture,(GLuint,GLenum,GLuint,int)) REAL(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,int)) REAL(void,DeleteFramebuffers,(int,const GLuint*)) REAL(void,DrawBuffers,(int,const GLenum*)) REAL(void,ClearBufferfv,(GLenum,int,const float*))
REAL(void,DrawElementsInstancedBaseVertex,(GLenum,int,GLenum,const void*,int,int)) REAL(void,DrawArraysInstanced,(GLenum,int,int,int)) REAL(void,DrawElementsInstancedBaseVertexBaseInstance,(GLenum,int,GLenum,const void*,int,int,GLuint)) REAL(void,DrawArraysInstancedBaseInstance,(GLenum,int,int,int,GLuint))
REAL(void,MultiDrawElementsBaseVertex,(GLenum,const int*,GLenum,const void*const*,int,const int*)) REAL(void,MultiDrawArrays,(GLenum,const int*,const int*,int)) REAL(void,DrawElementsIndirect,(GLenum,GLenum,const void*)) REAL(void,MultiDrawElementsIndirect,(GLenum,GLenum,const void*,int,int)) REAL(void,DrawArraysIndirect,(GLenum,const void*)) REAL(void,MultiDrawArraysIndirect,(GLenum,const void*,int,int))
REAL(void,BlitFramebuffer,(int,int,int,int,int,int,int,int,GLbitfield,GLenum)) REAL(void,BlitNamedFramebuffer,(GLuint,GLuint,int,int,int,int,int,int,int,int,GLbitfield,GLenum))
REAL(void,ShaderSource,(GLuint,int,const GLchar*const*,const int*)) REAL(void,AttachShader,(GLuint,GLuint)) REAL(GLuint,CreateProgram,(void)) REAL(GLint,GetUniformLocation,(GLuint,const GLchar*)) REAL(void,Uniform1i,(int,int)) REAL(GLuint,GetUniformBlockIndex,(GLuint,const GLchar*)) REAL(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) REAL(void,ObjectLabel,(GLenum,GLuint,int,const GLchar*)) REAL(void,PushDebugGroup,(GLenum,GLuint,int,const GLchar*)) REAL(void,PopDebugGroup,(void))

static void need() { static bool d; if (d) return; d = true;
#define X(r,n,p) if (!r_##n) r_##n = R<T_##n>("gl" #n);
  RD(X)
#undef X
#define G(n) if (!r_##n) r_##n = R<T_##n>("gl" #n);
  G(BindFramebuffer) G(BindTexture) G(BindBuffer) G(Clear) G(ClearColor) G(Scissor) G(Enable) G(Disable)
}
static int gi(GLenum e) { GLint v = 0; r_GetIntegerv(e, &v); return v; }
static void save(const std::string &n, const void *p, size_t s) { FILE *f = fopen((out + n).c_str(), "wb"); if (f) { fwrite(p, 1, s, f); fclose(f); } }
static std::map<int, uint64_t> seen; static std::map<GLuint, GLuint> tbuf; static GLuint lastbt;
struct Pack { int v[5], pbo; Pack() { static const GLenum k[] = { GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS, GL_PACK_SWAP_BYTES }; for (int i = 0; i < 5; i++) { v[i] = gi(k[i]); r_PixelStorei(k[i], i ? 0 : 1); } pbo = gi(0x88ED); r_BindBuffer(0x88EB, 0); }
  ~Pack() { static const GLenum k[] = { GL_PACK_ALIGNMENT, GL_PACK_ROW_LENGTH, GL_PACK_SKIP_ROWS, GL_PACK_SKIP_PIXELS, GL_PACK_SWAP_BYTES }; for (int i = 0; i < 5; i++) r_PixelStorei(k[i], v[i]); r_BindBuffer(0x88EB, pbo); } };
static void snap(const char *name, GLuint fb) {
  need(); Pack pk; int old = gi(0x8CAA), ot = gi(GL_TEXTURE_BINDING_2D); r_BindFramebuffer(0x8CA8, fb); char n[128];
  for (int k = 0; k < 2; k++) { GLenum a = k ? 0x8D00 : 0x8CE0; GLint t = 0, id = 0, w = 0, h = 0, f = 0; if (!fb) break; r_GetFramebufferAttachmentParameteriv(0x8CA8, a, 0x8CD0, &t); if (t != GL_TEXTURE) continue; r_GetFramebufferAttachmentParameteriv(0x8CA8, a, 0x8CD1, &id);
    r_BindTexture(GL_TEXTURE_2D, id); r_GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w); r_GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h); r_GetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &f); if (w <= 0 || h <= 0 || w > 4096 || h > 4096) continue;
    std::vector<uint32_t> d((size_t)w*h); r_ReadPixels(0, 0, w, h, k ? GL_DEPTH_COMPONENT : GL_RGBA, k ? GL_FLOAT : GL_UNSIGNED_BYTE, d.data()); uint64_t hs = 14695981039346656037ull; for (uint32_t q : d) hs = (hs ^ q) * 1099511628211ull; if (name[0] == 'f') seen.clear(); else { auto it = seen.find(id); if (it != seen.end() && it->second == hs) { if (lg) fprintf(lg, "%s: %s of image %d unchanged\n", name, k ? "depth" : "colour", id); continue; } seen[id] = hs; } sprintf(n, "%s-fb%u-tex%d-%dx%d-%X.%s", name, fb, id, w, h, f, k ? "depth" : "rgba"); save(n, d.data(), d.size()*4); }
  r_BindTexture(GL_TEXTURE_2D, ot); r_BindFramebuffer(0x8CA8, old);
}
static void endgroup() { if (cur == ~0ull) return; GLuint f = (GLuint)cur; cur = ~0ull; group_++; if (mode == SNAP && group_ == target) { char n[32]; sprintf(n, "step%03d", group_); snap(n, f); } }
static void op(uint32_t p, GLuint f) { if (!mode || GetCurrentThreadId() != tid) return; uint64_t k = (uint64_t)p << 32 | f; if (k == cur) return; endgroup(); cur = k; if (mode == LOG) { fprintf(lg, "== step %d program %d fb %u\n", group_ + 1, (int)p, f); if ((int)p > 0) usedP.insert(p); } }
static void stopgroup() { if (mode && GetCurrentThreadId() == tid) endgroup(); }
static void data() {
  need(); Pack pk; size_t tot = 0; char n[96]; int ob = gi(0x8F36), ot = gi(GL_TEXTURE_BINDING_2D);
  for (GLuint b : usedB) { r_BindBuffer(0x8F36, b); GLint s = 0, m = 0; r_GetBufferParameteriv(0x8F36, 0x8764, &s); r_GetBufferParameteriv(0x8F36, 0x88BC, &m); fprintf(lg, "buffer %u size %d mapped %d\n", b, s, m); if (s <= 0 || m || s > (160 << 20) || tot + s > (400u << 20)) continue; tot += s;
    sprintf(n, "buf%u.bin", b); FILE *f = fopen((out + n).c_str(), "wb"); if (!f) continue; std::vector<char> c(4 << 20); for (int o = 0; o < s; o += 4 << 20) { int z = min(4 << 20, s - o); r_GetBufferSubData(0x8F36, o, z, c.data()); fwrite(c.data(), 1, z, f); } fclose(f); }
  r_BindBuffer(0x8F36, ob);
  for (GLuint t : usedT) { r_BindTexture(GL_TEXTURE_2D, t); for (int l = 0; l < 12; l++) { GLint w = 0, h = 0, f = 0, z = 0, mb = 0; r_GetTexLevelParameteriv(GL_TEXTURE_2D, l, GL_TEXTURE_WIDTH, &w); r_GetTexLevelParameteriv(GL_TEXTURE_2D, l, GL_TEXTURE_HEIGHT, &h); if (w <= 0 || h <= 0) break; r_GetTexLevelParameteriv(GL_TEXTURE_2D, l, GL_TEXTURE_INTERNAL_FORMAT, &f); r_GetTexLevelParameteriv(GL_TEXTURE_2D, l, 0x884A, &z); (void)mb;
      if ((size_t)w*h > (16u << 20) || tot + (size_t)w*h*4 > (500u << 20)) break; tot += (size_t)w*h*4; std::vector<uint32_t> d((size_t)w*h); r_GetTexImage(GL_TEXTURE_2D, l, z ? GL_DEPTH_COMPONENT : GL_RGBA, z ? GL_FLOAT : GL_UNSIGNED_BYTE, d.data()); sprintf(n, "tex%u-l%d-%dx%d-%X.%s", t, l, w, h, f, z ? "depth" : "rgba"); save(n, d.data(), d.size()*4); } }
  r_BindTexture(GL_TEXTURE_2D, ot); GLenum e = r_GetError(); fprintf(lg, "data done, %zu bytes, error 0x%X\n", tot, e);
  std::lock_guard<std::mutex> g(mx); for (GLuint p : usedP) { std::string s = info[p]; for (GLuint sh : att[p]) { s += "\n//////// shader " + std::to_string(sh) + "\n" + src[sh]; } sprintf(n, "prog%u.txt", p); save(n, s.data(), s.size()); }
}
static void start() {
  REAL(void,GetIntegeri_v,(GLenum,GLuint,GLint*)) if (!r_GetIntegeri_v) r_GetIntegeri_v = R<T_GetIntegeri_v>("glGetIntegeri_v"); T_ActiveTexture at = r_ActiveTexture ? r_ActiveTexture : R<T_ActiveTexture>("glActiveTexture"); int old = gi(0x84E0); fprintf(lg, "active unit %d\n", old - 0x84C0);
  for (int i = 0; i < 16; i++) { at(0x84C0 + i); int a = gi(GL_TEXTURE_BINDING_2D), b = gi(0x8C2C), s = gi(0x8919), d = b ? (int)tbuf[b] : 0; if (a || b || s) fprintf(lg, "unit %d: 2D %d, buffer texture %d (buffer %d), sampler %d\n", i, a, b, d, s); if (a) usedT.insert(a); if (d) usedB.insert(d); } at(old);
  for (int i = 0; i < 16; i++) { GLint b = 0; r_GetIntegeri_v(0x8A28, i, &b); if (b) { fprintf(lg, "uniform slot %d: buffer %d\n", i, b); usedB.insert(b); } }
  int e = gi(0x8895), v = gi(0x8894); if (e) usedB.insert(e); if (v) usedB.insert(v);
  GLint vp[4], sb[4], cm[4]; r_GetIntegerv(GL_VIEWPORT, vp); r_GetIntegerv(GL_SCISSOR_BOX, sb); r_GetIntegerv(GL_COLOR_WRITEMASK, cm); float cd[2] = {}; r_GetFloatv(GL_DEPTH_CLEAR_VALUE, cd);
  fprintf(lg, "vao %d, index buffer %d, array buffer %d\nviewport %d %d %d %d, scissor %d: %d %d %d %d, colour mask %d%d%d%d\n", gi(0x85B5), e, v, vp[0], vp[1], vp[2], vp[3], r_IsEnabled(GL_SCISSOR_TEST), sb[0], sb[1], sb[2], sb[3], cm[0], cm[1], cm[2], cm[3]);
  fprintf(lg, "depth test %d func %X write %d clear %g, blend %d: %X %X %X %X, cull %d, polygon offset %d, stencil %d, clip origin %X depth %X, error %X\n", r_IsEnabled(GL_DEPTH_TEST), gi(GL_DEPTH_FUNC), gi(GL_DEPTH_WRITEMASK), cd[0], r_IsEnabled(GL_BLEND), gi(0x80C9), gi(0x80C8), gi(0x80CB), gi(0x80CA), r_IsEnabled(GL_CULL_FACE), r_IsEnabled(0x8037), r_IsEnabled(GL_STENCIL_TEST), gi(0x935C), gi(0x935D), r_GetError());
}
static void light(float r, float g, float bl = 0) {
  need(); int od = gi(0x8CA6); GLint bx[4]; GLboolean cm[4]; float cc[4]; r_GetIntegerv(GL_SCISSOR_BOX, bx); r_GetBooleanv(GL_COLOR_WRITEMASK, cm); r_GetFloatv(GL_COLOR_CLEAR_VALUE, cc); bool sc = r_IsEnabled(GL_SCISSOR_TEST) != 0;
  r_BindFramebuffer(0x8CA9, 0); r_ColorMask(1,1,1,1); r_Enable(GL_SCISSOR_TEST); r_Scissor(8, 8, 40, 40); r_ClearColor(r, g, bl, 1); r_Clear(GL_COLOR_BUFFER_BIT);
  r_BindFramebuffer(0x8CA9, od); r_ColorMask(cm[0], cm[1], cm[2], cm[3]); r_ClearColor(cc[0], cc[1], cc[2], cc[3]); r_Scissor(bx[0], bx[1], bx[2], bx[3]); if (!sc) r_Disable(GL_SCISSOR_TEST);
}
static std::string root() { char b[MAX_PATH]; if (!GetEnvironmentVariableA("MCREC_OUT", b, MAX_PATH)) GetEnvironmentVariableA("LOCALAPPDATA", b, MAX_PATH); std::string r = b; if (r.size() && r.back() == '\\') r.pop_back(); r += "\\mcrec"; CreateDirectoryA(r.c_str(), 0); return r; }
static void status(const char *t, unsigned v) { FILE *f = fopen((root() + "\\status.txt").c_str(), "a"); if (!f) return; SYSTEMTIME c; GetLocalTime(&c); char e[MAX_PATH]; GetModuleFileNameA(0, e, MAX_PATH); fprintf(f, "%02d:%02d:%02d %s (%lu): %s %u\n", c.wHour, c.wMinute, c.wSecond, strrchr(e, '\\') + 1, GetCurrentProcessId(), t, v); fclose(f); }
static void frame(GLuint srcfb) {
  DWORD me = GetCurrentThreadId(); if (mode && tid != me) return; if (tid != me) { status("frames now come from thread", me); tid = me; }
  static DWORD t0 = GetTickCount(); static unsigned nf; if (++nf == 1 || nf == 300) status("frames shown", nf);
  if (mode == LOG) { endgroup(); total = min(group_, MAXSTEP); fprintf(lg, "== frame end, %d steps\n", group_); data(); snap("final-undisturbed", srcfb); mode = SNAP; target = 1; group_ = 0; light(1, 0); return; }
  if (mode == SNAP) { endgroup(); bool missed = group_ < target; if (missed) fprintf(lg, "step %d not reached, frame had %d\n", target, group_); group_ = 0; if (++target > total) { fprintf(lg, "== finished\n"); fclose(lg); lg = 0; mode = IDLE; doneAt = GetTickCount(); status("recording finished, steps", total); } else { fflush(lg); light(1, 0); } return; }
  if (doneAt) { if (GetTickCount() - doneAt < 5000) light(0, 1); else doneAt = 0; }
  if (!doneAt && GetTickCount() - t0 < 300000) light(0, 0, 1);
  static bool was; static DWORD lastf; SHORT ks = GetAsyncKeyState(VK_F8); bool k = ks != 0; bool go = false; if (k && !was) { DWORD pid = 0; GetWindowThreadProcessId(GetForegroundWindow(), &pid); go = pid == GetCurrentProcessId(); status(go ? "F8 seen, state" : "F8 seen, but another window is in front, state", (unsigned short)ks); } was = (ks & 0x8000) != 0;
  if (GetTickCount() - lastf > 500) { lastf = GetTickCount(); if (DeleteFileA((root() + "\\go.txt").c_str())) { go = true; status("asked by the script", 0); } }
  static int fc, aut = getenv("MCREC_AUTO") ? atoi(getenv("MCREC_AUTO")) : 0; if (aut && ++fc == aut) go = true; if (!go) return;
  std::string rt = root(); ULARGE_INTEGER fr; if (GetDiskFreeSpaceExA(rt.c_str(), &fr, 0, 0) && fr.QuadPart < (2ull << 30)) { status("under 2 GB free, MB", (unsigned)(fr.QuadPart >> 20)); light(1, 1); return; }
  SYSTEMTIME t; GetLocalTime(&t); char d[64]; sprintf(d, "\\rec-%02d%02d%02d\\", t.wHour, t.wMinute, t.wSecond); out = rt + d; CreateDirectoryA(out.c_str(), 0);
  lg = fopen((out + "calls.txt").c_str(), "wb"); if (!lg) { status("cannot create the recording, error", GetLastError()); return; } status("recording started", 0); setvbuf(lg, 0, _IOFBF, 1 << 20); need(); fprintf(lg, "renderer %s | %s\nstart program %u draw fb %u\n", r_GetString(GL_RENDERER), r_GetString(GL_VERSION), prog, dfb);
  usedP.clear(); usedB.clear(); usedT.clear(); group_ = 0; cur = ~0ull; start(); mode = LOG;
}
static void APIENTRY h_BindFramebuffer(GLenum t, GLuint f) { L("BindFramebuffer", t, f); if (t != 0x8CA8) dfb = f; if (t != 0x8CA9) rfb = f; r_BindFramebuffer(t, f); }
static void APIENTRY h_UseProgram(GLuint p) { L("UseProgram", p); prog = p; r_UseProgram(p); }
static void APIENTRY h_BindTexture(GLenum t, GLuint x) { L("BindTexture", t, x); if (t == 0x8C2A && x) { lastbt = x; if (on() && tbuf[x]) usedB.insert(tbuf[x]); } if (on() && t == GL_TEXTURE_2D && x) usedT.insert(x); r_BindTexture(t, x); }
static void APIENTRY h_BindBuffer(GLenum t, GLuint b) { L("BindBuffer", t, b); if (on() && b && (t == 0x8893 || t == 0x8892 || t == 0x8F3F)) usedB.insert(b); r_BindBuffer(t, b); }
static void APIENTRY h_BindBufferRange(GLenum t, GLuint i, GLuint b, SP o, SP s) { L("BindBufferRange", t, i, b, o, s); if (on() && b) usedB.insert(b); r_BindBufferRange(t, i, b, o, s); }
static void APIENTRY h_BindVertexBuffer(GLuint i, GLuint b, SP o, int s) { L("BindVertexBuffer", i, b, o, s); if (on() && b) usedB.insert(b); r_BindVertexBuffer(i, b, o, s); }
static void APIENTRY h_TexBuffer(GLenum t, GLenum f, GLuint b) { L("TexBuffer", t, f, b); tbuf[lastbt] = b; if (on() && b) usedB.insert(b); r_TexBuffer(t, f, b); }
static void APIENTRY h_NamedFramebufferTexture(GLuint f, GLenum a, GLuint t, int l) { stopgroup(); L("NamedFramebufferTexture", f, a, t, l); r_NamedFramebufferTexture(f, a, t, l); }
static void APIENTRY h_FramebufferTexture2D(GLenum f, GLenum a, GLenum tt, GLuint t, int l) { stopgroup(); L("FramebufferTexture2D", f, a, tt, t, l); r_FramebufferTexture2D(f, a, tt, t, l); }
static void APIENTRY h_DeleteFramebuffers(int n, const GLuint *f) { stopgroup(); L("DeleteFramebuffers", n); r_DeleteFramebuffers(n, f); }
static void APIENTRY h_DrawBuffers(int n, const GLenum *b) { if (on()) { fprintf(lg, "DrawBuffers"); for (int i = 0; i < n; i++) fprintf(lg, " %X", b[i]); fputc('\n', lg); } r_DrawBuffers(n, b); }
static void APIENTRY h_Clear(GLbitfield m) { op(0, dfb); L("Clear", m); r_Clear(m); }
static void APIENTRY h_ClearBufferfv(GLenum b, int i, const float *v) { op(0, dfb); L("ClearBufferfv", b, i, v[0]); r_ClearBufferfv(b, i, v); }
static void APIENTRY h_DrawElementsInstancedBaseVertex(GLenum m, int c, GLenum t, const void *o, int n, int b) { op(prog, dfb); L("DrawElementsInstancedBaseVertex", m, c, t, o, n, b); r_DrawElementsInstancedBaseVertex(m, c, t, o, n, b); }
static void APIENTRY h_DrawArraysInstanced(GLenum m, int f, int c, int n) { op(prog, dfb); L("DrawArraysInstanced", m, f, c, n); r_DrawArraysInstanced(m, f, c, n); }
static void APIENTRY h_DrawElementsInstancedBaseVertexBaseInstance(GLenum m, int c, GLenum t, const void *o, int n, int b, GLuint i) { op(prog, dfb); L("DrawElementsInstancedBaseVertexBaseInstance", m, c, t, o, n, b, i); r_DrawElementsInstancedBaseVertexBaseInstance(m, c, t, o, n, b, i); }
static void APIENTRY h_DrawArraysInstancedBaseInstance(GLenum m, int f, int c, int n, GLuint i) { op(prog, dfb); L("DrawArraysInstancedBaseInstance", m, f, c, n, i); r_DrawArraysInstancedBaseInstance(m, f, c, n, i); }
static void APIENTRY h_MultiDrawElementsBaseVertex(GLenum m, const int *c, GLenum t, const void *const *o, int n, const int *b) { op(prog, dfb); if (on()) { fprintf(lg, "MultiDrawElementsBaseVertex %u %u %d :", m, t, n); for (int i = 0; i < n; i++) fprintf(lg, " %d,%llu,%d", c[i], (unsigned long long)o[i], b[i]); fputc('\n', lg); } r_MultiDrawElementsBaseVertex(m, c, t, o, n, b); }
static void APIENTRY h_MultiDrawArrays(GLenum m, const int *f, const int *c, int n) { op(prog, dfb); if (on()) { fprintf(lg, "MultiDrawArrays %u %d :", m, n); for (int i = 0; i < n; i++) fprintf(lg, " %d,%d", f[i], c[i]); fputc('\n', lg); } r_MultiDrawArrays(m, f, c, n); }
static void APIENTRY h_DrawElementsIndirect(GLenum m, GLenum t, const void *o) { op(prog, dfb); L("DrawElementsIndirect", m, t, o); r_DrawElementsIndirect(m, t, o); }
static void APIENTRY h_MultiDrawElementsIndirect(GLenum m, GLenum t, const void *o, int n, int s) { op(prog, dfb); L("MultiDrawElementsIndirect", m, t, o, n, s); r_MultiDrawElementsIndirect(m, t, o, n, s); }
static void APIENTRY h_DrawArraysIndirect(GLenum m, const void *o) { op(prog, dfb); L("DrawArraysIndirect", m, o); r_DrawArraysIndirect(m, o); }
static void APIENTRY h_MultiDrawArraysIndirect(GLenum m, const void *o, int n, int s) { op(prog, dfb); L("MultiDrawArraysIndirect", m, o, n, s); r_MultiDrawArraysIndirect(m, o, n, s); }
static void APIENTRY h_BlitFramebuffer(int a, int b, int c, int d, int e, int f, int g, int h, GLbitfield m, GLenum i) { if (dfb) op(~0u, dfb); else stopgroup(); L("BlitFramebuffer", rfb, dfb, a, b, c, d, e, f, g, h, m); r_BlitFramebuffer(a, b, c, d, e, f, g, h, m, i); if (!dfb) frame(rfb); }
static void APIENTRY h_BlitNamedFramebuffer(GLuint r, GLuint w, int a, int b, int c, int d, int e, int f, int g, int h, GLbitfield m, GLenum i) { if (w) op(~0u, w); else stopgroup(); L("BlitNamedFramebuffer", r, w, a, b, c, d, e, f, g, h, m); r_BlitNamedFramebuffer(r, w, a, b, c, d, e, f, g, h, m, i); if (!w) frame(r); }
static void note(GLuint p, const std::string &s) { std::lock_guard<std::mutex> g(mx); info[p] += "// " + s + "\n"; }
static void APIENTRY h_ShaderSource(GLuint s, int n, const GLchar *const *t, const int *l) { std::string x; for (int i = 0; i < n; i++) if (l && l[i] >= 0) x.append(t[i], l[i]); else x += t[i]; { std::lock_guard<std::mutex> g(mx); src[s] = x; } r_ShaderSource(s, n, t, l); }
static void APIENTRY h_AttachShader(GLuint p, GLuint s) { { std::lock_guard<std::mutex> g(mx); info[p]; att[p].push_back(s); static std::map<GLuint, int> k; (void)k; } r_AttachShader(p, s); }
static GLuint APIENTRY h_CreateProgram() { GLuint p = r_CreateProgram(); std::lock_guard<std::mutex> g(mx); att[p].clear(); info[p].clear(); return p; }
static GLint APIENTRY h_GetUniformLocation(GLuint p, const GLchar *n) { GLint l = r_GetUniformLocation(p, n); note(p, "uniform " + std::string(n) + " at " + std::to_string(l)); return l; }
static void APIENTRY h_Uniform1i(int l, int v) { L("Uniform1i", l, v); note(prog, "set " + std::to_string(l) + " = " + std::to_string(v)); r_Uniform1i(l, v); }
static GLuint APIENTRY h_GetUniformBlockIndex(GLuint p, const GLchar *n) { GLuint l = r_GetUniformBlockIndex(p, n); note(p, "block " + std::string(n) + " index " + std::to_string((int)l)); return l; }
static void APIENTRY h_UniformBlockBinding(GLuint p, GLuint i, GLuint b) { note(p, "block index " + std::to_string(i) + " binding " + std::to_string(b)); r_UniformBlockBinding(p, i, b); }
static void APIENTRY h_ObjectLabel(GLenum t, GLuint o, int n, const GLchar *s) { if (t == 0x82E2 && s) note(o, "label " + (n >= 0 ? std::string(s, n) : std::string(s))); r_ObjectLabel(t, o, n, s); }
static void APIENTRY h_PushDebugGroup(GLenum a, GLuint b, int n, const GLchar *s) { if (on() && s) fprintf(lg, "[ %s\n", (n >= 0 ? std::string(s, n) : std::string(s)).c_str()); r_PushDebugGroup(a, b, n, s); }
static void APIENTRY h_PopDebugGroup() { L("]"); r_PopDebugGroup(); }
struct Hk { const char *n; void *h; void **r; };
#define X(r,n,p,a) { "gl" #n, (void*)h_##n, (void**)&r_##n },
#define Y(n) { "gl" #n, (void*)h_##n, (void**)&r_##n },
static const Hk hk[] = { PLAIN(X) Y(BindFramebuffer) Y(UseProgram) Y(BindTexture) Y(BindBuffer) Y(BindBufferRange) Y(BindVertexBuffer) Y(TexBuffer) Y(NamedFramebufferTexture) Y(FramebufferTexture2D) Y(DeleteFramebuffers) Y(DrawBuffers) Y(Clear) Y(ClearBufferfv) Y(DrawElementsInstancedBaseVertex) Y(DrawArraysInstanced) Y(DrawElementsInstancedBaseVertexBaseInstance) Y(DrawArraysInstancedBaseInstance)
 Y(MultiDrawElementsBaseVertex) Y(MultiDrawArrays) Y(DrawElementsIndirect) Y(MultiDrawElementsIndirect) Y(DrawArraysIndirect) Y(MultiDrawArraysIndirect) Y(BlitFramebuffer) Y(BlitNamedFramebuffer) Y(ShaderSource) Y(AttachShader) Y(CreateProgram) Y(GetUniformLocation) Y(Uniform1i) Y(GetUniformBlockIndex) Y(UniformBlockBinding) Y(ObjectLabel) Y(PushDebugGroup) Y(PopDebugGroup) };
#define W(r, n, p, a) extern "C" r WINAPI my_##n p { typedef r (WINAPI *T) p; static T f = (T)GetProcAddress(sys, #n); return f a; }
W(HGLRC, wglCreateContext, (HDC d), (d)) W(BOOL, wglDeleteContext, (HGLRC c), (c)) W(BOOL, wglMakeCurrent, (HDC d, HGLRC c), (d, c)) W(BOOL, wglShareLists, (HGLRC a, HGLRC b), (a, b)) W(HGLRC, wglGetCurrentContext, (void), ()) W(HDC, wglGetCurrentDC, (void), ())
extern "C" PROC WINAPI my_wglGetProcAddress(LPCSTR n) { static bool said; if (!said) { said = true; status("recorder loaded", 0); } PROC p = R<PROC>(n); if (!p) return 0; for (const Hk &h : hk) if (!strcmp(n, h.n)) { *h.r = (void*)p; return (PROC)h.h; } return p; }
BOOL WINAPI DllMain(HINSTANCE h, DWORD r, LPVOID) { if (r == DLL_PROCESS_ATTACH) { DisableThreadLibraryCalls(h); char p[MAX_PATH]; GetSystemDirectoryA(p, MAX_PATH); strcat(p, "\\opengl32.dll"); sys = LoadLibraryA(p); return sys != 0; } return TRUE; }
