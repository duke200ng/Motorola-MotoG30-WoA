#define DIE(...) do { SAY ("WRONG: " __VA_ARGS__); SAY ("\n"); STOP (); } while (0)
enum { F_NONE, F_STRAY, F_OUT, F_IN, F_RSTPIN, F_ENGINE, F_NACK, F_HANG, F_CHIPRESET, F_STALL, F_VOTE, F_CLOCK, F_SNDPIN, F_BUSPIN, F_FAULTBIT, F_CRASH, F_KINDS };
static const char *fname[] = { "none", "stray chip write", "write garbled on the bus", "read garbled on the bus", "reset pin overwritten", "bus engine overwritten", "chip does not answer", "bus engine dead", "chip resets itself", "driver thread frozen 5 s", "clock vote lost", "sound clock stops", "sound pin overwritten", "bus pin overwritten", "chip reports a fault", "blue screen" };
enum { B_NONE, B_VOL, B_BOOST, B_FORMAT, B_RESET, B_TIMER, B_CRASHCB, B_CLOCK, B_MEMORY, B_STATUS, B_NOLOSS, B_CEIL, B_DRIFT, B_REG3, B_KICK, B_POWERON, B_KINDS };
static unsigned brk;
typedef struct { u32 kind, at, a, b; } FAULT;
static FAULT flt[32]; static u32 nflt;
static u32 ER[0x400], pc[128], pi[128], cc[0x400], vote, rxq[8], areg[0x80], rom[0x80], lc[19], lo[19], *tab;
static u32 rxn, busy, cmd, txn, txw, ptr, xfers, xout, xin, nackn, dead, clockstop, faultbits, votegone, wrote, crashed, guarded, inguard;
static unsigned long long nowt, deadline;
static double jover, joule, vmax, overus, onus;
static const u32 ro[] = { 0, 1, 2, 0x10, 0x11, 0x12, 0x13, 0x14, 0x21, 0x22, 0x39, 0x57, 0x58, 0x78, 0x79, 0x7A, 0x7B, 0x7C };
static void guard_call (void); static void crash_call (void);
static int out_of_reset (void) { return brk == B_RESET || (pc[97] & 0x200) && (pi[97] & 2); }
static int son (u32 p) { return ((lc[p] >> 2) & 15) == 2 && (lc[p] & 0x200); }
static int bclk (void) { return son (6) && son (7) && !clockstop && !votegone; }
static double vout (void)
{
  static const double g[8] = { 7, 8, 10, 14, 16, 20, 20, 20 }; double v; u32 a, i;
  if (!out_of_reset () || (areg[4] & 3) || (areg[5] & 0x10) || !bclk () || !(areg[4] & 0x40)) return 0;
  a = (areg[0xC] >> 12) * 12 + ((areg[0xC] >> 8) & 15);
  v = 11.0 * g[(areg[4] >> 12) & 7] / 16; for (i = 0; i < a; i++) v *= 0.944060876;
  return (areg[0x61] & 0x7000) ? (v > 11 ? 11 : v) : (v > 4.5 ? 4.5 : v);
}
static void pass (u32 us) { double v = vout (); nowt += us; if (v > 0) { onus += us; joule += v * v / 8 * us * 1e-6; if (v > vmax) vmax = v; if (v > 0.70) { overus += us; jover += v * v / 8 * us * 1e-6; } } }
#ifdef SPK
#include "scene.h"
static void advance1 (u32 us);
static void advance (u32 us) { scene (); while (us > 0) { u32 d = us; if (evn < nev && scene0 + ev[evn].at > nowt && scene0 + ev[evn].at - nowt < d) d = (u32) (scene0 + ev[evn].at - nowt); advance1 (d); us -= d; scene (); } }
#define advance advance1
#endif
static void advance (u32 us)
{
  if (deadline && !inguard && nowt + us >= deadline) { u32 a = nowt < deadline ? (u32) (deadline - nowt) : 0; pass (a); us -= a; deadline = 0; inguard = 1; guarded++; guard_call (); inguard = 0; }
  pass (us);
}
#undef advance
static void chipreset (void) { u32 i; if (brk == B_MEMORY && nowt > 60000) return; for (i = 0; i < 0x80; i++) areg[i] = rom[i]; }
static void chipwrite (u32 rg, u32 v) { u32 i; rg &= 0xFF; if (rg > 0x7F || !out_of_reset ()) return; for (i = 0; i < sizeof ro / sizeof ro[0]; i++) if (ro[i] == rg) return; if ((brk == B_VOL && rg == 0xC) || (brk == B_BOOST && rg == 0x61) || (brk == B_FORMAT && rg == 6) || (brk == B_REG3 && rg == 3)) return; if (brk == B_CEIL && rg == 0xC && v == 0x4064) v = 0x64; areg[rg] = v & 0xFFFF; }
static u32 status (void) { int ck = brk != B_CLOCK && (bclk () || brk == B_NOLOSS) && !(areg[4] & 1) && (areg[4] & 0x40); u32 s = ck ? 0x11 : 0x21; if (!(areg[4] & 3)) s |= 0x100 | ((areg[0x61] & 0x7000) ? 0x200 : 0) | faultbits; if (brk == B_STATUS && ck) s |= 0x4000; return s; }
static void hit (void)
{
  u32 i;
  for (i = 0; i < nflt; i++) if (flt[i].at == xfers) { u32 a = flt[i].a, b = flt[i].b; switch (flt[i].kind) {
    case F_STRAY: chipwrite (a, b); break;             case F_OUT: xout ^= a; break;          case F_IN: xin ^= a; break;
    case F_RSTPIN: pc[97] = a; pi[97] = b & 2; if (!out_of_reset ()) chipreset (); break;      case F_ENGINE: if ((a & 0xFFC) != 0x610) ER[(a & 0xFFC) / 4] = b; break;
    case F_NACK: nackn = 1 + a % 8; break;             case F_HANG: dead = 1; break;           case F_CHIPRESET: chipreset (); break;
    case F_STALL: advance (5000000); break;            case F_VOTE:
#ifdef SPK
      clockstop = wantclose = 1; scene (); break;
#else
      votegone = 1; tab[4] = tab[9] = tab[14] = 0; break;
#endif
    case F_CLOCK: clockstop = 1; break;                case F_SNDPIN: lc[a % 19] = b; break;   case F_BUSPIN: pc[4 + (a & 1)] = b; break;
    case F_FAULTBIT: faultbits |= a; break;            case F_CRASH: crashed = 1; crash_call (); break; } }
}
static int intended (u32 w)
{
  u32 rg = w & 0xFF, v = ((w >> 8) & 0xFF) << 8 | ((w >> 16) & 0xFF), a = (v >> 12) * 12 + ((v >> 8) & 15);
  if (w >> 24) return 0;
#ifdef REH
  if ((rg == 4 && v != 0x4042 && v != 0x4043) || (rg == 5 && v != 0x38)) DIE ("rehearsal sent an output value %x", w);
  if ((rg == 0x61 && v == 0x6379) || (rg == 3 && v == 0xEFBE)) return 1;
#endif
  return (rg == 4 && (v == 0x4042 || v == 0x4043 || v == 0x4040)) || (rg == 5 && (v == 0x38 || v == 0x28)) || (rg == 6 && v == 0x1408) || (rg == 0x61 && !(v & 0x7000)) || (rg == 0xC && a >= 48 && (v & 0xFF) == 0x64);
}
static void go (void)
{
  u32 op = cmd >> 27, ad = (cmd >> 9) & 0x7F, len;
  if (!busy || dead || (op == 1 && !txn)) return;
  xfers++; hit (); if (crashed) return;
  busy = 0;
  if (op != 1 && op != 2) { ER[0x610/4] |= 2; return; }
  len = op == 1 ? ER[0x26C/4] : ER[0x270/4]; if (len > 256) len = 256;
  advance ((1 + len) * 95);
  if (op == 1 && len == 3) { wrote++; if (ad == 0x34 && !intended (txw)) { if (!nflt) DIE ("the driver sent %x", txw); } }
  if (nackn || pc[4] != 4 || pc[5] != 4 || ad != 0x34 || !out_of_reset ()) { if (nackn) nackn--; ER[0x610/4] |= (1u << 10) | 1; return; }
  if (op == 1) { u32 w = txw ^ (xout & 0xFFFFFF), l = len; if (len == 3) xout = 0; ptr = w & 0xFF; if (l >= 3) chipwrite (ptr, ((w >> 8) & 0xFF) << 8 | ((w >> 16) & 0xFF)); }
  else { u32 v = ptr > 0x7F ? 0xFFFF : ptr == 1 ? status () : areg[ptr]; if (brk == B_DRIFT && ptr == 0xD && xfers > 400) v ^= (xfers >> 4) & 1; v ^= xin & 0xFFFF; xin = 0; if (rxn < 8) rxq[rxn++] = ER[0x270/4] == 2 ? ((v >> 8) | ((v & 0xFF) << 8)) : v; }
  ER[0x610/4] |= 1;
}
static u32 mrd (unsigned long long pa)
{
  u32 pg = (u32) (pa & ~0xFFFull), o = (u32) (pa & 0xFFF), p;
  if (pg == 0x04A84000) { if ((vote & 0xBC0) != 0xBC0) DIE ("engine without clock"); if (o == 0x610) { go (); return ER[o/4]; } if (o == 0x804) return rxn; if (o == 0x780) { u32 v = rxq[0], i; if (!rxn) return 0; rxn--; for (i = 0; i < 7; i++) rxq[i] = rxq[i + 1]; return v; } return ER[o/4]; }
  if (pg == 0x0141F000) { if (o == 0x278) return cc[o/4] &= ~1u; if (o == 4 || o == 8 || o == 0xC || o == 0x14 || o == 0x274) return (vote & 0xBC0) == 0xBC0 ? 1 : 0x80000000u; return cc[o/4]; }
  if (pa == 0x0147900C) return vote;
  if (pg == 0x00504000 || pg == 0x00505000 || pg == 0x00561000) { p = pg == 0x00561000 ? 97 : (pg >> 12) - 0x500; if (o == 0x10) return 1; if (o == 4) return p == 97 ? pi[p] & 3 : pc[p] == 0; if (o == 0) return pc[p]; DIE ("pin register %x", o); }
  if (pg >= 0x0A7C0000 && pg < 0x0A7D3000) { p = (pg >> 12) & 0x1F; if (o && o != 4) DIE ("sound pin register");
#ifdef SPK
    if (!isopen || !lockheld) DIE ("sound pin read without the clock vote or the lock");
#endif
    if (!(tab[4] | tab[9] | tab[14]) && !votegone) DIE ("sound pin without vote"); return votegone ? 0 : o ? lo[p] : lc[p]; }
  DIE ("read at %x", (u32) pa); return 0;
}
static void mwr (unsigned long long pa, u32 v)
{
  u32 pg = (u32) (pa & ~0xFFFull), o = (u32) (pa & 0xFFF), p;
  if (pg == 0x04A84000) { if (o == 0x618) { ER[0x610/4] &= ~v; return; } if (o == 0x600) { busy = 1; cmd = v; txn = 0; return; } if (o == 0x700) { txw = v; txn++; return; } if (o == 0x604) { busy = 0; ER[0x610/4] |= v == 4 ? 16 : 32; return; } ER[o/4] = v; return; }
  if (pg == 0x0141F000) { if (o != 0x278 && o != 0x27C) DIE ("clock register %x", o); cc[o/4] = v; return; }
  if (pa == 0x0147900C) { if ((vote & ~v) & ~(1u << 11)) DIE ("somebody else's clock vote removed"); vote = v; return; }
  if (pg == 0x00504000 || pg == 0x00505000 || pg == 0x00561000) { p = pg == 0x00561000 ? 97 : (pg >> 12) - 0x500; if (o == 0) pc[p] = v; else if (o == 4 && p == 97) pi[p] = v; else DIE ("pin %d register %x", p, o); if (p == 97 && !out_of_reset ()) chipreset (); return; }
  if (pg >= 0x0A7C6000 && pg < 0x0A7CA000) { p = (pg >> 12) & 0x1F;
#ifdef SPK
    if (!isopen || !lockheld) DIE ("sound pin write without the clock vote or the lock");
#endif
    if (votegone) return; if (o == 4) lo[p] = v; else if (o == 0) lc[p] = v; else DIE ("sound pin register"); return; }
  DIE ("write at %x", (u32) pa);
}
static void mreset (u32 *votes)
{
  u32 i; tab = votes;
  for (i = 0; i < 0x400; i++) ER[i] = cc[i] = 0; for (i = 0; i < 128; i++) pc[i] = 1, pi[i] = 0; for (i = 0; i < 19; i++) lc[i] = 0x401, lo[i] = 0; for (i = 0; i < 15; i++) tab[i] = 0;
  tab[0] = 4; tab[3] = 0x17; tab[4] = 1; vote = 0x53E0; ER[0x68/4] = 0x303; ER[0xE24/4] = 0x20102864; ER[0xE28/4] = 0x20104800;
  rxn = busy = cmd = txn = txw = ptr = xfers = xout = xin = nackn = dead = clockstop = faultbits = votegone = wrote = crashed = guarded = inguard = 0; nowt = 1000; deadline = 0; jover = joule = vmax = overus = onus = 0;
  for (i = 0; i < 0x80; i++) rom[i] = 0x1000 + i;
  { static const u32 k[][2] = { {0,0x1852},{1,0x4000},{2,0},{3,0xEFBF},{4,0x4003},{5,0x38},{6,0x14E8},{7,0x330},{8,0x2100},{9,0x3940},{10,0x30},{11,0x1E0},{12,0x64},{13,0xAA5B},{14,0x4816},{15,0x7A00},{0x12,0x2A8},{0x13,0x1F},{0x60,0xC0B},{0x61,0x6379},{0x66,0x1F07} }; for (i = 0; i < sizeof k / sizeof k[0]; i++) rom[k[i][0]] = k[i][1]; if (brk == B_POWERON) rom[5] = 0x28; }
  chipreset ();
}
static u32 rs = 1; static u32 rnd (void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static void mkfault (FAULT *f, u32 kind, u32 span)
{
  static const u32 hot[] = { 4, 5, 6, 0xC, 0x61, 0x60, 0x70, 0x71 };
  f->kind = kind; f->at = 1 + rnd () % span; f->a = rnd (); f->b = rnd ();
  if (kind == F_STRAY) { f->a = (rnd () & 1) ? hot[rnd () % 8] : rnd () & 0x7F; if (!(rnd () % 4)) f->b = areg[f->a & 0x7F] ^ (1u << (rnd () % 16)); f->b &= 0xFFFF; }
  if (kind == F_OUT) f->a = (rnd () & 1) ? 1u << (rnd () % 24) : rnd () & 0xFFFFFF;
  if (kind == F_IN) f->a = (rnd () & 1) ? 1u << (rnd () % 16) : 1 + rnd () % 0xFFFF;
  if (kind == F_FAULTBIT) { static const u32 b[] = { 0x8000, 0x4000, 0x800, 0x400, 8, 2 }; f->a = b[rnd () % 6]; }
}
