#include <windows.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdarg.h>
#include <math.h>
#include <string.h>
#include <vector>
#include <string>
#include <utility>
#include "sh.h"
typedef unsigned char u8; typedef unsigned int u32; using std::vector;
static FILE *lg; static std::string dir;
static void P(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); va_start(a, f); if (lg) { vfprintf(lg, f, a); fflush(lg); } va_end(a); }
static bool fault; static ID3D12Device *dev; static ID3D12CommandQueue *q; static ID3D12Fence *fence; static HANDLE ev; static UINT64 fv;
static void die(const char *w, HRESULT h) { P("STOP: %s failed, 0x%08X", w, (unsigned)h); if (dev) P(", device state 0x%08X", (unsigned)dev->GetDeviceRemovedReason()); P("\n"); if (lg) fclose(lg); ExitProcess(3); }
#define CK(x) do { HRESULT h_ = (x); if (FAILED(h_)) die(#x, h_); } while (0)
struct Bin { const void *p; size_t n; };
struct Glob { float fog[4], size[4], fs, fe, rs, re, atlas[2], pad[2]; };
struct Sec { float ox, oy, z, vis; int start, cell; float dist, shade; };
enum { LAND, BED, LEAF, SEA };
struct Rect { int kind, x0, y0, x1, y1; float z; int cell; };
static const Rect rects[] = { {LAND,0,3,8,8,.3f,0}, {BED,8,4,16,8,.1f,3}, {LEAF,4,2,12,7,.6f,1}, {SEA,0,3,16,8,.2f,2} };
static const u8 cellc[4][4] = { {150,100,60,255}, {40,160,40,255}, {50,80,220,178}, {200,190,120,255} };
struct Var { const char *name; int w, h; bool full, vis, mask, leavesFirst, dxbc, stencil; int split; bool linearNoTypeless; };
static const Var vars[] = {
  {"simple shaders", 1024,512,0,0,0,0,0,0,0,0}, {"game-like shaders", 1024,512,1,0,0,0,0,0,0,0},
  {"game-like, chunk fade", 1024,512,1,1,0,0,0,0,0,0}, {"game-like, water mask", 1024,512,1,0,1,0,0,0,0,0},
  {"game-like, leaves before land", 1024,512,1,0,0,1,0,0,0,0}, {"game-like, submit after each step", 1024,512,1,0,0,0,0,0,1,0},
  {"game-like, submit every 25 draws", 1024,512,1,0,0,0,0,0,2,0}, {"game-like, depth with stencil", 1024,512,1,0,0,0,0,1,0,0},
  {"game-like, window 854x480", 854,480,1,1,0,0,0,0,0,0}, {"game-like, typed images", 1024,512,1,1,0,0,0,0,0,1},
  {"game-like, old shader format", 1024,512,1,1,0,0,1,0,0,0} };
static Sec mk(const Var &v, const Rect &r, int x, int y) {
  Sec s = { x*64.f, y*64.f, r.z, 1, 0, r.cell, 0, 1 };
  if (v.vis && ((x + y) & 1)) s.vis = .5f;
  if (r.kind == SEA && x >= 13) s.dist = 80;
  s.shade = r.kind == LEAF ? 1.f : .8f; return s;
}
static void skyc(const Var &v, int x, int y, float *c) { c[0] = .4f + .3f*(y+.5f)/v.h; c[1] = .6f + .2f*(x+.5f)/v.w; c[2] = c[3] = 1; }
static const float fogc[4] = { .9f, .2f, .9f, 1 };
static bool frag(const Var &v, const Rect &r, int x, int y, float *o) {
  int tx = (x % 64)/4, ty = (y % 64)/4; const u8 *c = cellc[r.cell];
  if (r.cell == 1 && ((tx + ty) & 1)) return false;
  Sec s = mk(v, r, x/64, y/64); for (int i = 0; i < 3; i++) o[i] = c[i]/255.f*s.shade; o[3] = c[3]/255.f;
  if (v.full) { float rd = s.dist <= 60 ? 0 : (s.dist - 60)/40, sk[4]; skyc(v, x, y, sk);
    if (rd > 0 || s.vis < 1) for (int i = 0; i < 3; i++) { float t = fogc[i] + (sk[i]-fogc[i])*rd, f = o[i] + (t-o[i])*rd; o[i] = sk[i] + (f-sk[i])*s.vis; } }
  return true;
}
static const char *cls[] = { "open sky", "land", "sea floor or sea", "sea against sky", "leaf", "hole over sky", "hole over land", "hole over sea" };
static int expect(const Var &v, int steps, int x, int y, float *c, float *z) {
  memcpy(c, fogc, 16); *z = 0; int k = 0; bool land = false, bed = false, sea = false, leaf = false, inleaf = false; float f[4];
  auto in = [&](const Rect &r) { int a = x/64, b = y/64; return a >= r.x0 && a < r.x1 && b >= r.y0 && b < r.y1; };
  for (int s = 0; s < 4; s++) { const Rect &r = rects[s]; if (!in(r)) continue; if (s == 0) land = true; if (s == 1) bed = true; if (s == 2) inleaf = true; if (s == 3) sea = true; }
  for (int s = 0; s < 3; s++) { if (s == 2 && steps < 2) break; if (in(rects[s]) && rects[s].z >= *z && frag(v, rects[s], x, y, f)) { memcpy(c, f, 16); *z = rects[s].z; if (s == 2) leaf = true; } }
  if (steps >= 3 && *z <= 0) skyc(v, x, y, c);
  if (steps >= 4 && sea && rects[3].z >= *z && frag(v, rects[3], x, y, f)) { for (int i = 0; i < 3; i++) c[i] = f[i]*f[3] + c[i]*(1-f[3]); c[3] = f[3] + c[3]*(1-f[3]); *z = rects[3].z; }
  if (inleaf && steps >= 2) k = leaf ? 4 : land ? 6 : (bed || sea) ? 7 : 5; else k = land ? 1 : bed ? 2 : sea ? 3 : 0;
  return k;
}
static ID3D12Resource *buf(UINT64 n, D3D12_HEAP_TYPE t, D3D12_RESOURCE_STATES st) {
  D3D12_HEAP_PROPERTIES hp = { t }; D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; d.Width = n; d.Height = d.DepthOrArraySize = d.MipLevels = 1; d.SampleDesc.Count = 1; d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  ID3D12Resource *r; CK(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, 0, IID_PPV_ARGS(&r))); return r;
}
static ID3D12Resource *tex(int w, int h, DXGI_FORMAT f, D3D12_RESOURCE_FLAGS fl, D3D12_RESOURCE_STATES st) {
  D3D12_HEAP_PROPERTIES hp = { D3D12_HEAP_TYPE_DEFAULT }; D3D12_RESOURCE_DESC d = {}; d.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; d.Width = w; d.Height = h; d.DepthOrArraySize = d.MipLevels = 1; d.Format = f; d.SampleDesc.Count = 1; d.Flags = fl;
  ID3D12Resource *r; CK(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, st, 0, IID_PPV_ARGS(&r))); return r;
}
static void wait() { CK(q->Signal(fence, ++fv)); if (fence->GetCompletedValue() < fv) { CK(fence->SetEventOnCompletion(fv, ev)); if (WaitForSingleObject(ev, 90000)) die("waiting 90 s for the GPU", E_FAIL); } HRESULT h = dev->GetDeviceRemovedReason(); if (FAILED(h)) die("GPU work", h); }
static void bmp(const std::string &fn, int w, int h, const vector<u8> &a, const vector<u8> &b) {
  FILE *f = fopen(fn.c_str(), "wb"); if (!f) return; int W = w*2 + 8, row = W*3 + 3 & ~3; BITMAPFILEHEADER fh = {}; BITMAPINFOHEADER ih = {}; fh.bfType = 0x4D42; fh.bfOffBits = 54; fh.bfSize = 54 + row*h; ih.biSize = 40; ih.biWidth = W; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 24;
  fwrite(&fh, 14, 1, f); fwrite(&ih, 40, 1, f); vector<u8> l(row);
  for (int y = h-1; y >= 0; y--) { for (int s = 0; s < 2; s++) for (int x = 0; x < w; x++) { const u8 *p = &(s ? b : a)[(y*w+x)*4]; u8 *o = &l[(x + s*(w+8))*3]; o[0] = p[2]; o[1] = p[1]; o[2] = p[0]; } fwrite(l.data(), row, 1, f); }
  fclose(f);
}
static int check(int vi, int steps, const u8 *mc, size_t rc, const u8 *mz, size_t rz, const char *tag, bool up) {
  const Var &v = vars[vi]; int w = v.w, h = v.h;
  vector<u8> got(w*h*4), exp(w*h*4); int tot[8] = {}, bc[8] = {}, bz[8] = {}; double sg[8][4] = {}, se[8][4] = {}; float z1[8], ze[8];
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) { float c[4], z; int k = expect(v, steps, x, y, c, &z); u8 *o = &got[(y*w+x)*4], *e = &exp[(y*w+x)*4]; memcpy(o, mc + (size_t)y*rc + x*4, 4); bool bad = false; for (int i = 0; i < 4; i++) { e[i] = (u8)(c[i]*255 + .5f); if (abs((int)o[i] - e[i]) > 4) bad = true; }
    float gz; memcpy(&gz, mz + (size_t)y*rz + x*4, 4); tot[k]++; if (bad) { bc[k]++; for (int i = 0; i < 4; i++) { sg[k][i] += o[i]; se[k][i] += e[i]; } } if (!(fabsf(gz - z) < 1e-4f)) { if (!bz[k]++) { z1[k] = gz; ze[k] = z; } } }
  int bad = 0; for (int k = 0; k < 8; k++) bad += bc[k] + bz[k];
  static const char *sn[] = { "", "1 land", "2 + leaves", "3 + sky copy", "4 + water" };
  P("  %-13s %s\n", sn[steps], bad ? "WRONG" : "ok");
  if (bad) { for (int k = 0; k < 8; k++) if (bc[k] || bz[k]) { P("      %-17s %d pixels:", cls[k], tot[k]); if (bc[k]) P(" colour wrong %d, average %d,%d,%d,%d instead of %d,%d,%d,%d.", bc[k], (int)(sg[k][0]/bc[k]), (int)(sg[k][1]/bc[k]), (int)(sg[k][2]/bc[k]), (int)(sg[k][3]/bc[k]), (int)(se[k][0]/bc[k]), (int)(se[k][1]/bc[k]), (int)(se[k][2]/bc[k]), (int)(se[k][3]/bc[k])); if (bz[k]) P(" depth wrong %d, first %.4f instead of %.4f.", bz[k], z1[k], ze[k]); P("\n"); } }
  if (bad || (vi == 1 && steps == 4)) { char n[64]; sprintf(n, "pic-%sv%02d-step%d%s.bmp", tag, vi+1, steps, bad ? "-wrong" : ""); if (up) for (vector<u8> *t : { &got, &exp }) for (int y = 0; y < h/2; y++) for (int x = 0; x < w*4; x++) std::swap((*t)[y*w*4+x], (*t)[(h-1-y)*w*4+x]); bmp(dir + n, w, h, got, exp); }
  return bad;
}
#include "gl.h"
static ID3D12RootSignature *rs; static ID3D12DescriptorHeap *hs, *hsm, *hr, *hd; static UINT is_, ir_;
static ID3D12Resource *verts, *ib, *atlas;
static ID3D12PipelineState *pso(Bin vs, Bin ps, int mode, DXGI_FORMAT dsv) {
  D3D12_GRAPHICS_PIPELINE_STATE_DESC d = {}; d.pRootSignature = rs; d.VS = { vs.p, vs.n }; d.PS = { ps.p, ps.n }; d.SampleMask = ~0u;
  d.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID; d.RasterizerState.CullMode = mode == 2 ? D3D12_CULL_MODE_NONE : D3D12_CULL_MODE_NONE; d.RasterizerState.DepthClipEnable = TRUE;
  D3D12_RENDER_TARGET_BLEND_DESC &b = d.BlendState.RenderTarget[0]; b.RenderTargetWriteMask = 15; b.SrcBlend = D3D12_BLEND_ONE; b.SrcBlendAlpha = D3D12_BLEND_ONE; b.BlendOp = b.BlendOpAlpha = D3D12_BLEND_OP_ADD; b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_ZERO; b.LogicOp = D3D12_LOGIC_OP_NOOP;
  if (fault && mode == 0) d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
  if (mode == 1) { b.BlendEnable = TRUE; b.SrcBlend = D3D12_BLEND_SRC_ALPHA; b.DestBlend = b.DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA; }
  D3D12_DEPTH_STENCILOP_DESC so = { D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_COMPARISON_FUNC_ALWAYS }; d.DepthStencilState.FrontFace = d.DepthStencilState.BackFace = so;
  if (!d.DepthStencilState.DepthFunc) d.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_GREATER_EQUAL; if (mode != 2) { d.DepthStencilState.DepthEnable = TRUE; d.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL; d.DSVFormat = dsv; }
  d.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE; d.NumRenderTargets = 1; d.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; d.SampleDesc.Count = 1;
  ID3D12PipelineState *p; CK(dev->CreateGraphicsPipelineState(&d, IID_PPV_ARGS(&p))); return p;
}
#define B(n) Bin{ n, sizeof(n) }
#define PICK(n) (v.dxbc ? B(n##_c) : B(n##_l))
static D3D12_CPU_DESCRIPTOR_HANDLE ch(ID3D12DescriptorHeap *h, UINT i, UINT n) { D3D12_CPU_DESCRIPTOR_HANDLE x = h->GetCPUDescriptorHandleForHeapStart(); x.ptr += (SIZE_T)i*n; return x; }
static D3D12_GPU_DESCRIPTOR_HANDLE gh(UINT i) { D3D12_GPU_DESCRIPTOR_HANDLE x = hs->GetGPUDescriptorHandleForHeapStart(); x.ptr += (UINT64)i*is_; return x; }
static int run(int vi, int steps) {
  const Var &v = vars[vi]; int w = v.w, h = v.h; vector<IUnknown*> gc; auto K = [&](auto *p) { gc.push_back(p); return p; };
  bool ty = !v.linearNoTypeless; DXGI_FORMAT cf = DXGI_FORMAT_R8G8B8A8_UNORM, dsv = v.stencil ? DXGI_FORMAT_D32_FLOAT_S8X24_UINT : DXGI_FORMAT_D32_FLOAT;
  DXGI_FORMAT dr = v.stencil ? (ty ? DXGI_FORMAT_R32G8X24_TYPELESS : dsv) : (ty ? DXGI_FORMAT_R32_TYPELESS : dsv);
  auto *sky = K(tex(w, h, ty ? DXGI_FORMAT_R8G8B8A8_TYPELESS : cf, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON));
  auto *col = K(tex(w, h, ty ? DXGI_FORMAT_R8G8B8A8_TYPELESS : cf, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON));
  auto *dep = K(tex(w, h, dr, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL, D3D12_RESOURCE_STATE_COMMON));
  auto *msk = K(tex(w, h, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET, D3D12_RESOURCE_STATE_COMMON));
  Bin T = PICK(vs_terrain), S = v.full ? PICK(ps_solid_f) : PICK(ps_solid_s), C = v.full ? PICK(ps_cut_f) : PICK(ps_cut_s), W = v.mask ? PICK(ps_sea_m) : v.full ? PICK(ps_sea_f) : PICK(ps_sea_s);
  auto *pS = K(pso(T, S, 0, dsv)), *pC = K(pso(T, C, 0, dsv)), *pW = K(pso(T, W, 1, dsv)), *pY = K(pso(PICK(vs_tri), PICK(ps_skycopy), 0, dsv)), *pM = K(pso(PICK(vs_tri), PICK(ps_skymake), 2, dsv));
  D3D12_RENDER_TARGET_VIEW_DESC rv = {}; rv.Format = cf; rv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D; dev->CreateRenderTargetView(sky, &rv, ch(hr, 0, ir_)); dev->CreateRenderTargetView(col, &rv, ch(hr, 1, ir_)); rv.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateRenderTargetView(msk, &rv, ch(hr, 2, ir_));
  D3D12_DEPTH_STENCIL_VIEW_DESC dv = {}; dv.Format = dsv; dv.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D; D3D12_CPU_DESCRIPTOR_HANDLE dh = hd->GetCPUDescriptorHandleForHeapStart(); dev->CreateDepthStencilView(dep, &dv, dh);
  auto *cb = K(buf(256*600, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ)); u8 *cp; CK(cb->Map(0, 0, (void**)&cp)); int nc = 1; UINT nd = 0;
  Glob g = { {fogc[0],fogc[1],fogc[2],1}, {(float)w,(float)h,1.f/w,1.f/h}, 1000, 2000, 60, 100, {64,16} }; memcpy(cp, &g, sizeof g);
  auto table = [&](int c) { UINT b = nd; nd += 6; D3D12_CONSTANT_BUFFER_VIEW_DESC cd = { cb->GetGPUVirtualAddress(), 256 }; dev->CreateConstantBufferView(&cd, ch(hs, b, is_)); cd.BufferLocation += 256*c; dev->CreateConstantBufferView(&cd, ch(hs, b+1, is_));
    D3D12_SHADER_RESOURCE_VIEW_DESC s = {}; s.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; s.Format = DXGI_FORMAT_R32G32B32A32_UINT; s.ViewDimension = D3D12_SRV_DIMENSION_BUFFER; s.Buffer.NumElements = 4096; dev->CreateShaderResourceView(verts, &s, ch(hs, b+2, is_));
    s = {}; s.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING; s.Format = cf; s.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D; s.Texture2D.MipLevels = 1; dev->CreateShaderResourceView(atlas, &s, ch(hs, b+3, is_)); dev->CreateShaderResourceView(sky, &s, ch(hs, b+4, is_)); s.Format = DXGI_FORMAT_R32_FLOAT; dev->CreateShaderResourceView(msk, &s, ch(hs, b+5, is_)); return b; };
  ID3D12CommandAllocator *al = 0; ID3D12GraphicsCommandList *cl = 0; int target = 0, draws = 0;
  auto bindT = [&]() { cl->SetGraphicsRootSignature(rs); ID3D12DescriptorHeap *hh[] = { hs, hsm }; cl->SetDescriptorHeaps(2, hh); cl->SetGraphicsRootDescriptorTable(1, hsm->GetGPUDescriptorHandleForHeapStart());
    D3D12_VIEWPORT vp = { 0, 0, (float)w, (float)h, 0, 1 }; D3D12_RECT sc = { 0, 0, w, h }; cl->RSSetViewports(1, &vp); cl->RSSetScissorRects(1, &sc); cl->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    D3D12_INDEX_BUFFER_VIEW iv = { ib->GetGPUVirtualAddress(), 96*2, DXGI_FORMAT_R16_UINT }; cl->IASetIndexBuffer(&iv); auto rt = ch(hr, target, ir_); cl->OMSetRenderTargets(1, &rt, FALSE, target == 1 ? &dh : 0); };
  auto open = [&]() { al = 0; cl = 0; CK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al))); K(al); CK(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, 0, IID_PPV_ARGS(&cl))); K(cl); bindT(); };
  auto submit = [&]() { CK(cl->Close()); ID3D12CommandList *x[] = { cl }; q->ExecuteCommandLists(1, x); };
  auto tr = [&](ID3D12Resource *r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) { D3D12_RESOURCE_BARRIER x = {}; x.Transition = { r, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, a, b }; cl->ResourceBarrier(1, &x); };
  auto cut = [&]() { submit(); open(); };
  auto tri = [&](ID3D12PipelineState *p) { cl->SetPipelineState(p); cl->SetGraphicsRootDescriptorTable(0, gh(table(1))); cl->DrawInstanced(3, 1, 0, 0); };
  auto rect = [&](const Rect &r, ID3D12PipelineState *p) { for (int y = r.y0; y < r.y1; y++) for (int x = r.x0; x < r.x1; x++) { if (v.split == 2 && ++draws % 25 == 0) cut(); cl->SetPipelineState(p); Sec s = mk(v, r, x, y); s.start = ((x + y*16) % 64) * 16; memcpy(cp + 256*nc, &s, sizeof s); cl->SetGraphicsRootDescriptorTable(0, gh(table(nc))); nc++; cl->DrawIndexedInstanced(96, 1, 0, 0, 0); } };
  open(); const auto CO = D3D12_RESOURCE_STATE_COMMON, RT = D3D12_RESOURCE_STATE_RENDER_TARGET, PS = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; float zero[4] = {};
  tr(sky, CO, RT); tr(msk, CO, RT); cl->ClearRenderTargetView(ch(hr, 0, ir_), zero, 0, 0); cl->ClearRenderTargetView(ch(hr, 2, ir_), zero, 0, 0); tri(pM); tr(sky, RT, PS); tr(msk, RT, PS); if (v.split) { target = 1; cut(); }
  tr(col, CO, RT); tr(dep, CO, D3D12_RESOURCE_STATE_DEPTH_WRITE); target = 1; cl->ClearRenderTargetView(ch(hr, 1, ir_), fogc, 0, 0); cl->ClearDepthStencilView(dh, v.stencil ? D3D12_CLEAR_FLAG_DEPTH | D3D12_CLEAR_FLAG_STENCIL : D3D12_CLEAR_FLAG_DEPTH, 0, 0, 0, 0); { auto rt = ch(hr, 1, ir_); cl->OMSetRenderTargets(1, &rt, FALSE, &dh); }
  if (v.leavesFirst && steps >= 2) rect(rects[2], pC);
  rect(rects[0], pS); rect(rects[1], pS); if (v.split == 1) cut();
  if (!v.leavesFirst && steps >= 2) { rect(rects[2], pC); if (v.split == 1) cut(); }
  if (steps >= 3) { tri(pY); if (v.split == 1) cut(); }
  if (steps >= 4) rect(rects[3], pW);
  tr(col, RT, D3D12_RESOURCE_STATE_COPY_SOURCE); tr(dep, D3D12_RESOURCE_STATE_DEPTH_WRITE, D3D12_RESOURCE_STATE_COPY_SOURCE);
  ID3D12Resource *rb[2]; D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp[2]; ID3D12Resource *src[2] = { col, dep };
  for (int i = 0; i < 2; i++) { D3D12_RESOURCE_DESC d = src[i]->GetDesc(); UINT64 tot; dev->GetCopyableFootprints(&d, 0, 1, 0, &fp[i], 0, 0, &tot); rb[i] = K(buf(tot, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST));
    D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = src[i]; b.pResource = rb[i]; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; b.PlacedFootprint = fp[i]; cl->CopyTextureRegion(&b, 0, 0, 0, &a, 0); }
  submit(); wait();
  u8 *m[2]; for (int i = 0; i < 2; i++) CK(rb[i]->Map(0, 0, (void**)&m[i]));
  int bad = check(vi, steps, m[0], fp[0].Footprint.RowPitch, m[1], fp[1].Footprint.RowPitch, "", false);
  for (auto it = gc.rbegin(); it != gc.rend(); ++it) (*it)->Release();
  return bad;
}
int main(int ac, char **av) {
  setvbuf(stdout, 0, _IONBF, 0); char p[MAX_PATH]; GetModuleFileNameA(0, p, MAX_PATH); dir = p; dir.resize(dir.rfind('\\') + 1);
  bool warp = false; int only = 0; for (int i = 1; i < ac; i++) { if (!strcmp(av[i], "warp")) warp = true; else if (!strcmp(av[i], "fault")) fault = true; else if (!strncmp(av[i], "out=", 4)) { dir = av[i] + 4; if (dir.back() != '\\') dir += '\\'; } else only = atoi(av[i]); }
  lg = fopen((dir + (warp ? "mc-draw-software.txt" : "mc-draw.txt")).c_str(), "w"); SYSTEMTIME t; GetLocalTime(&t); P("== mc-draw %04d-%02d-%02d %02d:%02d:%02d\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); if (!lg) P("(no log file could be written)\n");
  IDXGIFactory4 *fa; CK(CreateDXGIFactory1(IID_PPV_ARGS(&fa))); IDXGIAdapter1 *ad = 0; DXGI_ADAPTER_DESC1 de = {};
  if (warp) { CK(fa->EnumWarpAdapter(IID_PPV_ARGS(&ad))); ad->GetDesc1(&de); } else { for (UINT i = 0; fa->EnumAdapters1(i, &ad) == S_OK; i++) { ad->GetDesc1(&de); if (!(de.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)) break; ad->Release(); ad = 0; } if (!ad) die("finding a hardware GPU", E_FAIL); }
  P("GPU: %ls\n", de.Description); CK(D3D12CreateDevice(ad, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&dev)));
  HMODULE mods[] = { GetModuleHandleA("qcdx12arm64um7180.dll") }; if (mods[0]) { char f[MAX_PATH]; GetModuleFileNameA(mods[0], f, MAX_PATH); P("driver: %s\n", f); }
  D3D12_COMMAND_QUEUE_DESC qd = {}; CK(dev->CreateCommandQueue(&qd, IID_PPV_ARGS(&q))); CK(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence))); ev = CreateEventA(0, 0, 0, 0);
  D3D12_DESCRIPTOR_HEAP_DESC hd_ = { D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 6000, D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE }; CK(dev->CreateDescriptorHeap(&hd_, IID_PPV_ARGS(&hs))); hd_.Type = D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER; hd_.NumDescriptors = 1; CK(dev->CreateDescriptorHeap(&hd_, IID_PPV_ARGS(&hsm)));
  hd_ = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3 }; CK(dev->CreateDescriptorHeap(&hd_, IID_PPV_ARGS(&hr))); hd_ = { D3D12_DESCRIPTOR_HEAP_TYPE_DSV, 1 }; CK(dev->CreateDescriptorHeap(&hd_, IID_PPV_ARGS(&hd)));
  is_ = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV); ir_ = dev->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  D3D12_SAMPLER_DESC sd = {}; sd.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT; sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP; sd.MaxLOD = 1000; dev->CreateSampler(&sd, hsm->GetCPUDescriptorHandleForHeapStart());
  D3D12_DESCRIPTOR_RANGE r1[2] = { { D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 2, 0, 0, 0 }, { D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0, 0, 2 } }, r2 = { D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER, 1, 0, 0, 0 }; D3D12_ROOT_PARAMETER rp[2] = {}; rp[0].DescriptorTable = { 2, r1 }; rp[1].DescriptorTable = { 1, &r2 };
  D3D12_ROOT_SIGNATURE_DESC rd = { 2, rp }; ID3DBlob *bl = 0, *er = 0; CK(D3D12SerializeRootSignature(&rd, D3D_ROOT_SIGNATURE_VERSION_1, &bl, &er)); CK(dev->CreateRootSignature(0, bl->GetBufferPointer(), bl->GetBufferSize(), IID_PPV_ARGS(&rs)));
  verts = buf(4096*16, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ); u32 *vp; CK(verts->Map(0, 0, (void**)&vp)); memset(vp, 0, 4096*16); for (int s = 0; s < 64; s++) for (int f = 0; f < 16; f++) { u32 *o = vp + (s*16 + f)*4; o[0] = (f & 3)*16; o[1] = (f >> 2)*16; o[2] = 16; }
  ib = buf(256, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ); unsigned short *ip; CK(ib->Map(0, 0, (void**)&ip)); for (int f = 0; f < 16; f++) { static const int k[] = {0,1,2,2,3,0}; for (int i = 0; i < 6; i++) ip[f*6+i] = (unsigned short)(f*4 + k[i]); }
  atlas = tex(64, 16, DXGI_FORMAT_R8G8B8A8_UNORM, D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_COPY_DEST); ID3D12Resource *up = buf(256*16, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ); u8 *u; CK(up->Map(0, 0, (void**)&u));
  for (int y = 0; y < 16; y++) for (int x = 0; x < 64; x++) { u8 *o = u + y*256 + x*4; memcpy(o, cellc[x/16], 4); if (x/16 == 1 && ((x + y) & 1)) memset(o, 0, 4); }
  ID3D12CommandAllocator *al; ID3D12GraphicsCommandList *cl; CK(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&al))); CK(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, al, 0, IID_PPV_ARGS(&cl)));
  D3D12_TEXTURE_COPY_LOCATION a = {}, b = {}; a.pResource = atlas; b.pResource = up; b.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; b.PlacedFootprint.Footprint = { DXGI_FORMAT_R8G8B8A8_UNORM, 64, 16, 1, 256 }; cl->CopyTextureRegion(&a, 0, 0, 0, &b, 0);
  D3D12_RESOURCE_BARRIER x = {}; x.Transition = { atlas, 0, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE }; cl->ResourceBarrier(1, &x); CK(cl->Close()); ID3D12CommandList *l[] = { cl }; q->ExecuteCommandLists(1, l); wait();
  int nv = sizeof vars / sizeof *vars, wrong = 0; std::string sum;
  for (int i = 0; i < nv; i++) { if (only && only != i+1) continue; P("%d. %s\n", i+1, vars[i].name); int f = 0; for (int s = 1; s <= 4; s++) if (run(i, s) && !f) f = s; if (f) { wrong++; char n[128]; sprintf(n, "  %d. %s: first wrong at step %d\n", i+1, vars[i].name, f); sum += n; } }
  if (!warp && !fault) { P("\n--- the same scene through OpenGL, the way the game draws\n"); if (glinit()) for (int i = 0; i < nv; i++) { if ((only && only != i+1) || vars[i].stencil || vars[i].dxbc || vars[i].linearNoTypeless) continue; P("GL %d. %s\n", i+1, vars[i].name); int f = 0; for (int s = 1; s <= 4; s++) if (glrun(i, s) && !f) f = s; if (f) { wrong++; char n[128]; sprintf(n, "  GL %d. %s: first wrong at step %d\n", i+1, vars[i].name, f); sum += n; } } else { wrong++; sum += "  OpenGL part did not run\n"; } }
  P("\nRESULT: %s\n%s", wrong ? "some variants are wrong:" : "every pixel of every variant is right", sum.c_str()); if (lg) fclose(lg); return wrong ? 1 : 0;
}
