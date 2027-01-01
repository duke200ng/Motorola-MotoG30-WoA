#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include <time.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32;
#define SPK
#define SAY printf
static jmp_buf wrongj; static u32 wrongs; static u32 seedwas, sceneno;
#define STOP() do { printf ("  seed %x\n", seedwas); exit (1); } while (0)
#include "chip_model.h"
static jmp_buf out; static u32 votes[15];
static void ampoff (void) { mwr (0x00561004, 0); mwr (0x00561000, 0x200); }
static void guard_call (void) { ampoff (); }
static void crash_call (void) { ampoff (); lockheld = 0; advance (60000000); longjmp (out, 1); }
#define GINLINE static
#define PINLINE static
#define GI_WITH_WRITE
#define GRD(o) mrd (0x04A84000 + (o))
#define GWR(o, v) mwr (0x04A84000 + (o), v)
#define GDELAY(n) advance (n)
#define PPA(p) ((p) == 97 ? 0x00561000u : 0x00500000u + (p) * 0x1000u)
#define PRD(p, o) mrd (PPA (p) + (o))
#define PWR(p, o, v) mwr (PPA (p) + (o), v)
#define CRD(o) mrd (0x0141F000 + (o))
#define CWR(o, v) mwr (0x0141F000 + (o), v)
#define VRD() mrd (0x0147900C)
#define VWR(v) mwr (0x0147900C, v)
#define TAB(e, w) votes[(e) * 5 + (w)]
#define LRD(p, o) (advance (1), mrd (0x0A7C0000 + (p) * 0x1000 + (o)))
#define LWR(p, o, v) (advance (1), mwr (0x0A7C0000 + (p) * 0x1000 + (o), v))
#define NOWUS() ((u32) nowt)
#define STEP(n) ((void) 0)
#define STOPPING() (stopnow)
static void sleepus (u32 us) { u32 a = us + (us < 100000 ? rnd () % 15600 : 0), i; for (i = 0; i < a && !stopnow; i += 1000) advance (1000); }
#define SLEEP(us) sleepus (us)
#define LPI_LOCK() (advance (rnd () % 60), lockheld = 1)
#define LPI_UNLOCK() (lockheld = 0, scene ())
#define FRESH(t) 1
#define LIVE() ((void) 0)
#define GUARD_ON(ms) (guarded = 0, deadline = nowt + (ms) * 1000, 1)
#define GUARD_KICK(ms) (deadline = guarded ? 0 : nowt + (ms) * 1000)
#define GUARD_FIRED() guarded
#define GUARD_OFF() (deadline = 0)
#include "pincheck_min.h"
#define AC_WORK SpkWorkAc
#include "ampcheck.h"
#include "spkcore.h"
static u32 vote0;
static void run (void) { SPKWORK w; gW = &w; memset (&w, 0, sizeof w); memset (&gL, 0, sizeof gL); mreset (votes); vote0 = vote; scene_start (); if (!setjmp (out)) SpkLoop (); deadline = 0; lockheld = 0; advance (1000000); }
static u32 back (void) { return pc[97] == 1 && !(pi[97] & 2) && pc[4] == 1 && pc[5] == 1 && vote == vote0 && deadline == 0; }
int main (int c, char **v) {
  u32 part = atoi (v[1]), k, q, bad = 0, span; double sec = atof (v[2]); time_t t0;
  setvbuf (stdout, 0, _IOLBF, 0);
  nflt = 0; rs = 12345 + part; standard (); run (); span = xfers;
  if (part == 1) printf ("two streams and a pause: sessions %u, sound %u times, %.0f ms of 2600, first sound after %u ms, faults %u, waits %u, highest %.2f V, longest gap between looks %u ms, report %u bytes, %u transfers\n", gL.sessions, gL.plays, onus / 1000, gL.lat / 1000, gL.faults, gL.waits, vmax, gL.maxtick / 1000, (u32) sizeof gL, span);
  if (gL.sessions != 2 || gL.plays != (gL.quiet ? 3 : 3) || gL.faults || gL.guards || gL.errs || overus || vout () != 0 || !back () || (gL.quiet ? onus > 0 : onus < 1800000)) { printf ("FAIL standard scene: why %u changed %x status %x back %u on %f\n", gL.why, gL.changed, gL.status, back (), onus); return 1; }
  if (part == 1 && !gL.quiet) { u32 t = 0; nev = 0; add (&t, 1000, EV_OPEN); add (&t, 1000, EV_CLKON); add (&t, 60000000, EV_STOP); nflt = 1; flt[0].kind = F_FAULTBIT; flt[0].at = 600; flt[0].a = 8; run (); nflt = 0;
    printf ("a fault that stays: tried %u times, state %u (6 = ended), strikes %u, on for %.0f ms in all\n", gL.sessions, gL.state, gL.strikes, onus / 1000); if (gL.sessions != 3 || gL.strikes != 3) { printf ("FAIL\n"); bad++; } }
  { u32 n = 0, f = 0, l = 0, b = 0, ses = 0, pl = 0; rs = 777 * part; t0 = time (0); while (time (0) - t0 < sec / 4) for (q = 0; q < 20; q++) { seedwas = rs; anything (); run (); n++; ses += gL.sessions; pl += gL.plays; if (gL.faults) { if (!f) printf ("  random scene with a false alarm: why %u changed %x status %x seed %x\n", gL.why, gL.changed, gL.status, seedwas); f++; } if (vout () != 0) l++; if (!back ()) b++; if (overus) bad++; }
    printf ("random scenes without faults: %u, sessions %u, sound %u times, false alarms %u, left on %u, not put back %u\n", n, ses, pl, f, l, b); bad += f + l + b; }
  for (k = 1; k < F_KINDS + 2; k++) if (k % 6 == part % 6) {
    double wj = 0, wo = 0, wv = 0; u32 n = 0, l = 0, lk = 0; rs = 0x9E3779B9u * (k + 1) + part; t0 = time (0);
    while (time (0) - t0 < sec / 4) for (q = 0; q < 10; q++) { u32 i, m = k < F_KINDS ? 1 : k == F_KINDS ? 3 : 12; seedwas = rs; if (rnd () & 1) standard (); else anything (); nflt = m; for (i = 0; i < m; i++) mkfault (&flt[i], k < F_KINDS ? k : 1 + rnd () % (F_KINDS - 1), span); run (); n++; if (vmax > wv) wv = vmax; if (jover > wj) wj = jover; if (overus > wo) wo = overus; if (vout () != 0) l++; if (gL.state == SS_LOCKED || gL.strikes >= SPK_STRIKES) lk++; }
    nflt = 0; bad += l; printf ("%-26s %6u scenes, worst %.2f V, %6.1f ms and %4.0f mJ above the limit, given up %u, left on %u\n", k < F_KINDS ? fname[k] : k == F_KINDS ? "3 faults" : "12 faults", n, wv, wo / 1000, wj * 1000, lk, l);
  }
  printf ("part %u: %s\n", part, bad ? "FAILED" : "right"); return bad != 0; }
