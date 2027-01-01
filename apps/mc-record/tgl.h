#include <GL/gl.h>
typedef char GLchar; typedef ptrdiff_t GLsizeiptr, GLintptr;
#define GLF(X) \
 X(GLuint,CreateShader,(GLenum)) X(void,ShaderSource,(GLuint,GLsizei,const GLchar*const*,const GLint*)) X(void,CompileShader,(GLuint)) X(void,GetShaderiv,(GLuint,GLenum,GLint*)) X(void,GetShaderInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) \
 X(GLuint,CreateProgram,(void)) X(void,AttachShader,(GLuint,GLuint)) X(void,LinkProgram,(GLuint)) X(void,GetProgramiv,(GLuint,GLenum,GLint*)) X(void,GetProgramInfoLog,(GLuint,GLsizei,GLsizei*,GLchar*)) X(void,UseProgram,(GLuint)) X(void,DeleteProgram,(GLuint)) \
 X(GLint,GetUniformLocation,(GLuint,const GLchar*)) X(void,Uniform1i,(GLint,GLint)) X(GLuint,GetUniformBlockIndex,(GLuint,const GLchar*)) X(void,UniformBlockBinding,(GLuint,GLuint,GLuint)) \
 X(void,GenBuffers,(GLsizei,GLuint*)) X(void,BindBuffer,(GLenum,GLuint)) X(void,BufferData,(GLenum,GLsizeiptr,const void*,GLenum)) X(void,BindBufferRange,(GLenum,GLuint,GLuint,GLintptr,GLsizeiptr)) X(void,DeleteBuffers,(GLsizei,const GLuint*)) \
 X(void,GenVertexArrays,(GLsizei,GLuint*)) X(void,BindVertexArray,(GLuint)) X(void,ActiveTexture,(GLenum)) X(void,TexBuffer,(GLenum,GLenum,GLuint)) \
 X(void,GenFramebuffers,(GLsizei,GLuint*)) X(void,BindFramebuffer,(GLenum,GLuint)) X(void,FramebufferTexture2D,(GLenum,GLenum,GLenum,GLuint,GLint)) X(GLenum,CheckFramebufferStatus,(GLenum)) X(void,DeleteFramebuffers,(GLsizei,const GLuint*)) \
 X(void,DrawElementsInstancedBaseVertex,(GLenum,GLsizei,GLenum,const void*,GLsizei,GLint)) X(void,DrawArraysInstanced,(GLenum,GLint,GLsizei,GLsizei)) X(void,BlendFuncSeparate,(GLenum,GLenum,GLenum,GLenum)) X(void,ClipControl,(GLenum,GLenum))
#define X(r,n,a) typedef r (APIENTRY *PF_##n) a; static PF_##n g##n;
GLF(X)
#undef X
static const char *GLG = "#version 330\nlayout(std140) uniform Globals { vec4 FogColor; vec4 Size; float FogS, FogE, RdS, RdE; vec2 AtlasSize; };\nlayout(std140) uniform Section { vec2 Origin; float Z; float Visibility; int Start; int Cell; float Dist; float Shade; };\n";
static const char *GLV = "uniform usamplerBuffer Verts; out float dist; out vec4 col; out vec2 uv; out float vis;\nvoid main() { int face = gl_VertexID >> 2, c = gl_VertexID & 3; uvec4 p = texelFetch(Verts, Start + face); vec2 k = vec2((c == 1 || c == 2) ? 1.0 : 0.0, c >= 2 ? 1.0 : 0.0); vec2 px = vec2(p.xy) + k * float(p.z); vec2 n = (Origin + px) * Size.zw * 2.0 - 1.0; gl_Position = vec4(n, Z, 1.0) * 5.0; dist = Dist; col = vec4(Shade, Shade, Shade, 1.0); uv = (vec2(float(Cell * 16), 0.0) + px / 4.0) / AtlasSize; vis = Visibility; }\n";
static const char *GLP = "uniform sampler2D Atlas; uniform sampler2D Sky; uniform sampler2D Mask; in float dist; in vec4 col; in vec2 uv; in float vis; out vec4 o;\nfloat lin(float d, float s, float e) { if (d <= s) { return 0.0; } else if (d >= e) { return 1.0; } return (d - s) / (e - s); }\nvoid main() {\n#ifdef FULL\n vec4 color = textureGrad(Atlas, uv, dFdx(uv), dFdy(uv)) * col;\n#else\n vec4 color = texture(Atlas, uv) * col;\n#endif\n#ifdef CUTOUT\n if (color.a < CUTOUT) { discard; }\n#endif\n#ifdef WATERMASK\n if (gl_FragCoord.z <= texelFetch(Mask, ivec2(gl_FragCoord.xy), 0).r) { discard; }\n#endif\n#ifdef FULL\n float env = lin(dist, FogS, FogE), rd = lin(dist, RdS, RdE), eb = smoothstep(0.9, 1.0, env), fog = max(env, rd), bf = max(eb, rd);\n if (bf > 0.0 || vis < 1.0) { vec3 bg = texelFetch(Sky, ivec2(gl_FragCoord.xy), 0).rgb; vec3 t = mix(FogColor.rgb, bg, bf); color.rgb = mix(bg, mix(color.rgb, t, fog), vis); } else { color.rgb = mix(color.rgb, FogColor.rgb, fog); }\n#endif\n o = color; }\n";
static const char *GLT = "out vec2 uv; void main() { vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0; gl_Position = vec4(p, 0.0, 1.0); uv = p * 0.5 + 0.5; }\n";
static const char *GLC = "uniform sampler2D Sky; in vec2 uv; out vec4 o; void main() { o = texture(Sky, uv); }\n", *GLM = "in vec2 uv; out vec4 o; void main() { o = vec4(0.4 + 0.3 * uv.y, 0.6 + 0.2 * uv.x, 1.0, 1.0); }\n";
static GLuint glprog(const char *v, const char *f, const char *defs) {
  GLuint p = gCreateProgram(); char lo[2000]; GLint ok; for (int i = 0; i < 2; i++) { GLuint s = gCreateShader(i ? 0x8B30 : 0x8B31); std::string t = GLG; if (i) t.insert(t.find('\n') + 1, defs); const char *src[] = { t.c_str(), i ? f : v }; gShaderSource(s, 2, src, 0); gCompileShader(s); gGetShaderiv(s, 0x8B81, &ok); if (!ok) { gGetShaderInfoLog(s, 2000, 0, lo); P("%s\n", lo); die("OpenGL shader", E_FAIL); } gAttachShader(p, s); }
  gLinkProgram(p); gGetProgramiv(p, 0x8B82, &ok); if (!ok) { gGetProgramInfoLog(p, 2000, 0, lo); P("%s\n", lo); die("OpenGL program", E_FAIL); }
  GLuint b = gGetUniformBlockIndex(p, "Globals"); if (b != ~0u) gUniformBlockBinding(p, b, 0); b = gGetUniformBlockIndex(p, "Section"); if (b != ~0u) gUniformBlockBinding(p, b, 1);
  gUseProgram(p); static const char *u[] = { "Verts", "Atlas", "Sky", "Mask" }; for (int i = 0; i < 4; i++) { GLint l = gGetUniformLocation(p, u[i]); if (l >= 0) gUniform1i(l, i); } return p;
}
typedef void (APIENTRY *PBL)(int,int,int,int,int,int,int,int,GLbitfield,GLenum); static PBL gBlit;
static bool glinit() {
  _putenv("SDL_OPENGL_LIBRARY="); SetEnvironmentVariableA("SDL_OPENGL_LIBRARY", getenv("REC")); HMODULE s = LoadLibraryA("SDL3.dll"); if (!s) { P("no SDL3\n"); return false; }
#define S(r,n,p) typedef r (*S_##n) p; S_##n n = (S_##n)GetProcAddress(s, #n);
  S(bool,SDL_Init,(unsigned)) S(void*,SDL_CreateWindow,(const char*,int,int,unsigned long long)) S(void*,SDL_GL_CreateContext,(void*)) S(bool,SDL_GL_LoadLibrary,(const char*)) S(const char*,SDL_GetError,(void)) S(bool,SDL_GL_SetAttribute,(int,int))
  swap_ = (bool(*)(void*))GetProcAddress(s, "SDL_GL_SwapWindow"); sdlproc = (void*(*)(const char*))GetProcAddress(s, "SDL_GL_GetProcAddress");
  if (!SDL_Init(0x20) || !SDL_GL_LoadLibrary(0)) { P("SDL: %s\n", SDL_GetError()); return false; } P("recorder loaded: %s\n", GetModuleHandleA("mcrec.dll") ? "yes" : "no");
  SDL_GL_SetAttribute(17, 3); SDL_GL_SetAttribute(18, 3); SDL_GL_SetAttribute(20, 1); win = SDL_CreateWindow("rec test", 640, 360, 2); if (!win || !SDL_GL_CreateContext(win)) { P("SDL: %s\n", SDL_GetError()); return false; }
#define X(r,n,a) g##n = (PF_##n)sdlproc("gl" #n); if (!g##n) { P("gl" #n " missing\n"); return false; }
  GLF(X)
#undef X
#define Z(n) t_##n = (decltype(t_##n))sdlproc(#n); if (!t_##n) { P(#n " missing\n"); return false; }
  OLD(Z)
  gBlit = (PBL)sdlproc("glBlitFramebuffer"); P("OpenGL: %s\n", glGetString(GL_RENDERER)); glEnable(0x884F); glEnable(0x8642); gClipControl(0x8CA1, 0x935F); return true;
}
static void present(GLuint f, int w, int h) { gBindFramebuffer(0x8CA8, f); gBindFramebuffer(0x8CA9, 0); glDisable(GL_SCISSOR_TEST); gBlit(0,0,w,h,0,0,w,h,GL_COLOR_BUFFER_BIT,GL_NEAREST); swap_(win); }
static GLuint gltex(int w, int h, GLenum in, GLenum f, GLenum t, const void *d) { GLuint x; glGenTextures(1, &x); glBindTexture(GL_TEXTURE_2D, x); for (GLenum k : { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER }) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, 0x813D, 0); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F); glTexImage2D(GL_TEXTURE_2D, 0, in, w, h, 0, f, t, d); return x; }
static int glrun(int vi, int steps) {
  const Var &v = vars[vi]; int w = v.w, h = v.h; std::string F = v.full ? "#define FULL\n" : ""; static GLuint vb, eb, atl, vt, vao; static bool once;
  gActiveTexture(0x84C0);
  if (!once) { once = true; gGenVertexArrays(1, &vao); gBindVertexArray(vao); vector<u32> d(4096*4); for (int s = 0; s < 64; s++) for (int f = 0; f < 16; f++) { u32 *o = &d[(s*16+f)*4]; o[0] = (f&3)*16; o[1] = (f>>2)*16; o[2] = 16; } gGenBuffers(1, &vb); gBindBuffer(0x8C2A, vb); gBufferData(0x8C2A, d.size()*4, d.data(), 0x88E4); glGenTextures(1, &vt);
    unsigned short ix[96]; static const int k[] = {0,1,2,2,3,0}; for (int i = 0; i < 96; i++) ix[i] = (unsigned short)(i/6*4 + k[i%6]); gGenBuffers(1, &eb); gBindBuffer(0x8893, eb); gBufferData(0x8893, 192, ix, 0x88E4);
    vector<u8> a(64*16*4); for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) { u8 *o = &a[(y*64+x)*4]; if (x/16 != 1 || !((x+y)&1)) memcpy(o, cellc[x/16], 4); } atl = gltex(64, 16, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, a.data()); }
  GLuint pS = glprog(GLV, GLP, F.c_str()), pC = glprog(GLV, GLP, (F + "#define CUTOUT 0.5\n").c_str()), pW = glprog(GLV, GLP, (F + "#define CUTOUT 0.1\n" + (v.mask ? "#define WATERMASK\n" : "")).c_str()), pY = glprog(GLT, GLC, ""), pM = glprog(GLT, GLM, "");
  GLuint sky = gltex(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 0), col = gltex(w, h, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, 0), msk = gltex(w, h, 0x822E, GL_RED, GL_FLOAT, 0), dep = gltex(w, h, 0x8CAC, GL_DEPTH_COMPONENT, GL_FLOAT, 0), fb[3]; gGenFramebuffers(3, fb);
  GLuint at[] = { sky, msk, col }; for (int i = 0; i < 3; i++) { gBindFramebuffer(0x8D40, fb[i]); gFramebufferTexture2D(0x8D40, 0x8CE0, GL_TEXTURE_2D, at[i], 0); if (i == 2) gFramebufferTexture2D(0x8D40, 0x8D00, GL_TEXTURE_2D, dep, 0); if (gCheckFramebufferStatus(0x8D40) != 0x8CD5) die("OpenGL framebuffer", E_FAIL); }
  vector<u8> cb(256*600); Glob g = { {fogc[0],fogc[1],fogc[2],1}, {(float)w,(float)h,1.f/w,1.f/h}, 1000, 2000, 60, 100, {64,16} }; memcpy(&cb[0], &g, sizeof g); int nc = 1, di = 0, start[4]; for (int r = 0; r < 4; r++) { start[r] = nc; for (int y = rects[r].y0; y < rects[r].y1; y++) for (int x = rects[r].x0; x < rects[r].x1; x++) { Sec s = mk(v, rects[r], x, y); s.start = ((x + y*16) % 64)*16; memcpy(&cb[256*nc++], &s, sizeof s); } }
  GLuint ub; gGenBuffers(1, &ub); gBindBuffer(0x8A11, ub); gBufferData(0x8A11, 256*nc, cb.data(), 0x88E8); gBindBufferRange(0x8A11, 0, ub, 0, 256);
  auto bind = [&]() { gActiveTexture(0x84C0); glBindTexture(0x8C2A, vt); gTexBuffer(0x8C2A, 0x8D70, vb); gActiveTexture(0x84C1); glBindTexture(GL_TEXTURE_2D, atl); gActiveTexture(0x84C2); glBindTexture(GL_TEXTURE_2D, sky); gActiveTexture(0x84C3); glBindTexture(GL_TEXTURE_2D, msk); };
  auto rect = [&](int r, GLuint p) { gUseProgram(p); int n = (r == 3 ? nc : start[r+1]) - start[r]; for (int i = 0; i < n; i++) { if (v.split == 2 && ++di % 25 == 0) glFlush(); gBindBufferRange(0x8A11, 1, ub, 256*(start[r]+i), 256); gDrawElementsInstancedBaseVertex(GL_TRIANGLES, 96, GL_UNSIGNED_SHORT, 0, 1, 0); } if (v.split == 1) glFlush(); };
  glViewport(0, 0, w, h); glEnable(GL_SCISSOR_TEST); glScissor(0, 0, w, h); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glDisable(GL_DEPTH_TEST); glDepthMask(0); gBindBufferRange(0x8A11, 1, ub, 256, 256);
  gBindFramebuffer(0x8D40, fb[1]); glClearColor(0,0,0,0); glClear(GL_COLOR_BUFFER_BIT); gBindFramebuffer(0x8D40, fb[0]); glClear(GL_COLOR_BUFFER_BIT); gUseProgram(pM); gDrawArraysInstanced(GL_TRIANGLES, 0, 3, 1); if (v.split) glFlush();
  gBindFramebuffer(0x8D40, fb[2]); glDepthMask(1); glClearColor(fogc[0], fogc[1], fogc[2], 1); glClear(GL_COLOR_BUFFER_BIT); glClearDepth(0); glClear(GL_DEPTH_BUFFER_BIT); bind(); glEnable(GL_DEPTH_TEST); glDepthFunc(GL_GEQUAL);
  if (v.leavesFirst && steps >= 2) rect(2, pC); rect(0, pS); rect(1, pS); if (!v.leavesFirst && steps >= 2) rect(2, pC);
  if (steps >= 3) { gUseProgram(pY); gDrawArraysInstanced(GL_TRIANGLES, 0, 3, 1); if (v.split == 1) glFlush(); }
  if (steps >= 4) { glEnable(GL_BLEND); gBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA); rect(3, pW); }
  vector<u8> c(w*h*4), z(w*h*4); glPixelStorei(GL_PACK_ALIGNMENT, 4); glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, c.data()); glReadPixels(0, 0, w, h, GL_DEPTH_COMPONENT, GL_FLOAT, z.data()); GLenum e = glGetError(); if (e) P("  OpenGL error 0x%X\n", e);
  present(fb[2], w, h); gBindFramebuffer(0x8D40, 0); gDeleteFramebuffers(3, fb); GLuint tx[] = { sky, col, msk, dep }; glDeleteTextures(4, tx); gDeleteBuffers(1, &ub); for (GLuint p : { pS, pC, pW, pY, pM }) gDeleteProgram(p);
  return check(vi, steps, c.data(), w*4, z.data(), w*4, "gl", true);
}
