#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32;
static u32 R[0x400], pc[128], pi[128], cc[0x400], vote, rxq[8]; static int rxn, busy, cmd, txn, us, step, writes, stuck, noamp, noclk, nosw, noise, hang, on, rstlow, badfw, noack; static u8 ptr; static u32 txw; static u32 areg[16];
#define DIE(...) do { printf ("WRONG: " __VA_ARGS__); puts (""); exit (1); } while (0)
static int clocked (void) { return !noclk && (vote & 0xBC0) == 0xBC0; }
static int muxed (void) { return pc[4] == 4 && pc[5] == 4; }
static int out_of_reset (void) { return (pc[97] & 0x200) && (pi[97] & 2); }
static void go (void) {
  u32 s = 1, op = (u32) cmd >> 27, ad = (cmd >> 9) & 0x7F; int here;
  if (!busy || hang) return; if (op == 1 && !txn) return; busy = 0;
  here = muxed () && ((ad == 0x34 && !noamp && out_of_reset ()) || (ad == 0x42 && !nosw));
  if (!here) { R[0x610/4] |= (1u<<10) | (1u<<3) | (noack ? 0 : 1); if (noack) busy = 2; return; }
  if (op == 1) { if (R[0x26C/4] != 1) DIE ("%d bytes sent to a chip", R[0x26C/4]); if (!(cmd & 4)) DIE ("stop after the register number"); ptr = (u8) txw; if (txw > 0xF) DIE ("register %x", txw); if (ad == 0x34 && ptr == 2) DIE ("interrupt register read"); }
  else if (op == 2) { u32 v = (ad == 0x42) ? 0x09 : areg[ptr]; if (noise && ad == 0x34 && !(rand () % 4)) v ^= 0x100; rxq[rxn++] = (R[0x270/4] == 2) ? ((v >> 8) | ((v & 0xFF) << 8)) : v; }
  else DIE ("command %d", op); R[0x610/4] |= s; }
static u32 grd (u32 o) { if (!clocked ()) DIE ("engine read without clock"); if (o == 0x610) { go (); return R[o/4]; } if (o == 0x804) return rxn; if (o == 0x780) { u32 v = rxq[0]; if (!rxn) DIE ("empty"); rxn--; memmove (rxq, rxq+1, 28); return v; } return R[o/4]; }
static void gwr (u32 o, u32 v) { if (!clocked ()) DIE ("engine write without clock"); if (o == 0x618) { R[0x610/4] &= ~v; return; }
  if (o == 0x600) { if (busy) DIE ("command while busy"); busy = 1; cmd = v; txn = 0; return; } if (o == 0x700) { txw = v; txn++; writes++; return; } if (o == 0x604) { busy = 0; R[0x610/4] |= (v == 4) ? 16 : 32; return; } R[o/4] = v; }
static u32 prd (int p, u32 o) { if (o == 0x10) return stuck != 9; if (o == 4) { if (p == 97) return pi[p] & 3; return (pc[p] == 0 && on) ? 1 : 0; } return pc[p]; }
static void pwr (int p, u32 o, u32 v) { if (o == 0) pc[p] = v; else if (o == 4) { pi[p] = v; if (p != 97) DIE ("bus pin driven"); if (!(v & 2) && (pc[97] & 0x200)) rstlow++; } else DIE ("pin offset"); }
static u32 crd (u32 o) { if (o == 0x278) return cc[o/4] &= ~1u; if (o == 4 || o == 8 || o == 0xC || o == 0x14 || o == 0x274) return clocked () ? 1 : 0x80000000u; return cc[o/4]; }
static void cwr (u32 o, u32 v) { if (o != 0x278 && o != 0x27C) DIE ("clock register %x", o); cc[o/4] = v; }
static u32 vrd (void) { return vote; } static void vwr (u32 v) { if ((vote & ~v) & ~(1u << 11)) DIE ("somebody else's clock vote removed"); vote = v; }
#define GINLINE static
#define GRD(o) grd (o)
#define GWR(o, v) gwr (o, v)
#define GDELAY(n) (us += (n))
#define PRD(p, o) prd (p, o)
#define PWR(p, o, v) pwr (p, o, v)
#define CRD(o) crd (o)
#define CWR(o, v) cwr (o, v)
#define VRD() vrd ()
#define VWR(v) vwr (v)
#define STEP(n) (step = (n))
#include "ampcheck.h"
static AMPCHECK a; static int bad;
#define CK(x) do { if (!(x)) { printf ("FAIL line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static void reset (u32 c97, u32 i97) { memset (R, 0, sizeof R); memset (cc, 0, sizeof cc); memset (&a, 0, sizeof a); rxn = busy = us = writes = rstlow = stuck = noamp = noclk = nosw = noise = hang = badfw = noack = 0; on = 1; vote = 0xDEAD0000 | 0x13C0; pc[4] = pc[5] = 1; pc[97] = c97; pi[97] = i97; R[0x68/4] = 0x302; R[0xE24/4] = R[0xE28/4] = 0x20100000; for (int i = 0; i < 16; i++) areg[i] = 0x1000 + i; areg[0] = 0x2032; areg[4] = 0x5043; }
static void same (u32 c97, u32 i97) { CK (a.back == 1); CK (pc[97] == c97 && (pi[97] & 2) == (i97 & 2)); CK (pc[4] == 1 && pc[5] == 1); CK (vote == (0xDEAD0000 | 0x13C0)); CK (step == 7); }
int main (void) {
  reset (1, 0); AmpCheck (&a); CK (a.result == AC_OK); CK (a.reg[0] == 0x2032 && a.reg[4] == 0x5043 && a.reg[15] == 0x100F && a.err[2] == 0xFF); CK (a.good == 20 && a.idle == 3 && a.other_id == 9); CK (rstlow == 1); same (1, 0); printf ("good chip: ID %04X, %d one-byte transfers, %d us\n", a.reg[0], writes, us);
  reset (0x203, 2); cc[0x27C/4] = 0x501; AmpCheck (&a); CK (a.result == AC_OK && a.rcg == 0x501 && cc[0x27C/4] == 0); same (0x203, 2);
  reset (1, 0); areg[4] = 0x4440; AmpCheck (&a); CK (a.result == AC_NOT_OFF); same (1, 0);
  reset (1, 0); noamp = 1; AmpCheck (&a); CK (a.result == AC_SILENT && a.err[0] == GI_NACK && a.other == GI_OK); same (1, 0);
  reset (1, 0); noamp = nosw = noack = 1; on = 0; AmpCheck (&a); CK (a.result == AC_SILENT && a.err[0] == GI_NACK && a.idle == 0); same (1, 0); printf ("nobody answers: ends after %d us\n", us);
  reset (1, 0); hang = 1; AmpCheck (&a); CK (a.result == AC_SILENT && a.err[0] == GI_TIMEOUT); same (1, 0); printf ("dead engine: ends after %d us\n", us);
  reset (1, 0); noclk = 1; AmpCheck (&a); CK (a.result == AC_NO_CLOCK && a.off == 0x1F && rstlow == 0); same (1, 0);
  reset (1, 0); R[0x68/4] = 0x102; AmpCheck (&a); CK (a.result == AC_ENGINE && a.init == GI_NO_FW); same (1, 0);
  reset (1, 0); noise = 1; AmpCheck (&a); CK (a.result == AC_UNSTABLE); same (1, 0);
  reset (1, 0); stuck = 9; AmpCheck (&a); CK (a.result == AC_NO_PIN && writes == 0 && pc[97] == 1);
  printf (bad ? "%d checks FAILED\n" : "all checks right, report %d bytes\n", bad ? bad : (int) sizeof a); return bad; }
