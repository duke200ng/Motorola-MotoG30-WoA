#include <stdio.h>
#include <stdlib.h>
#include "g30gpu_t.h"
static unsigned R[0x2000/4]; static int us, lockat = -1, nolock, stuck, bad, act;
#define CK(x) do { if (!(x)) { printf ("FAIL line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static unsigned rd (unsigned o) { if (o == 0 && lockat >= 0 && us >= lockat && !nolock) R[0] |= 0x80000000u; return R[o/4]; }
static void die (const char *m) { printf ("GLITCH: %s\n", m); exit (1); }
static void wr (unsigned o, unsigned v) {
  if (o >= 0x100 && o < 0x200) die ("PLL1 written");
  if (o < 0x20 && act == 2) die ("PLL0 written while the GPU runs on it");
  if (o == 0) { unsigned lk = R[0] & 0x80000000u; if ((v & 6) == 6) { if (lockat < 0) lockat = us + 60; } else { lockat = -1; lk = 0; } R[0] = (v & 0x7FFFFFFFu) | lk; if ((v & 1) && !lk) die ("output on without lock"); return; }
  R[o/4] = v;
  if (o == 0x101C && (v & 1)) { unsigned s = (R[0x1020/4] >> 8) & 7; if (stuck) return; if (s == 2 && (R[0] & 0x80000001u) != 0x80000001u) die ("switch to a dead PLL0"); act = s; R[o/4] &= ~1u; } }
#define CRD(o) rd (o)
#define CWR(o, v) wr (o, v)
#define CDELAY(n) (us += (n))
#include "g30clk.h"
int main (void) {
  unsigned a, b; act = 3; R[0x100/4] = 0xC0000007u; R[0x104/4] = 0x21; R[0x108/4] = 0x55555555; R[0x10C/4] = 0x55; R[0x101C/4] = 2; R[0x1020/4] = 0x303; R[0x10/4] = 0xF00;
  CK (ClkNow () == 320);
  for (a = 0; a < 6; a++) for (b = 0; b < 6; b++) { CK (ClkSet (a) == 0); CK (ClkNow () == ClkLevels[a].Mhz); CK (ClkSet (b) == 0); CK (ClkNow () == ClkLevels[b].Mhz); CK (act == (b ? 2 : 3)); CK (b || R[0] == 0); }
  CK (ClkSet (2) == 0 && R[1] == 0x3E && R[2] == 0 && R[3] == 0x80);
  nolock = 1; CK (ClkSet (3) == CLK_NO_LOCK); CK (act == 3 && ClkNow () == 320); nolock = 0;
  CK (ClkSet (5) == 0); stuck = 1; CK (ClkSet (1) == CLK_RCG_TIMEOUT); CK (act == 2 && ClkNow () == 900); stuck = 0; R[0x101C/4] = 2;
  CK (ClkSet (0) == 0); stuck = 1; CK (ClkSet (2) == CLK_RCG_TIMEOUT); CK (act == 3 && ClkNow () == 320); stuck = 0; R[0x101C/4] = 2; CK (ClkSet (2) == 0);
  R[0x101C/4] |= 0x80000000u; CK (ClkSet (0) == CLK_ROOT_OFF); R[0x101C/4] = 2; R[0x100/4] = 0; CK (ClkSet (0) == CLK_PARK_PLL_OFF); R[0x100/4] = 0xC0000007u; CK (ClkSet (6) == CLK_BAD_LEVEL);
  CK (ClkAllowed (0) == 0x3F && ClkAllowed (206) == 0x3F && ClkAllowed (200) == 0x3F && ClkAllowed (157) == 0xF && ClkAllowed (127) == 7 && ClkAllowed (99) == 7);
  { CLK_GUARD g = { 5, 0, 0 }; int i; CK (ClkGuard (&g, 5, 1, 500) == 5); CK (ClkGuard (&g, 5, 1, 850) == 4); CK (ClkGuard (&g, 5, 1, 860) == 3); CK (ClkGuard (&g, 5, 1, 800) == 3);
    for (i = 0; i < 9; i++) CK (ClkGuard (&g, 5, 1, 700) == 3); CK (ClkGuard (&g, 5, 1, 700) == 4); CK (ClkGuard (&g, 2, 1, 855) == 1); CK (ClkGuard (&g, 5, 1, 950) == 0);
    g.Cap = 5; for (i = 0; i < 3; i++) CK (ClkGuard (&g, 5, 0, 0) == 5); CK (ClkGuard (&g, 5, 0, 0) == 0); }
  printf (bad ? "%d FAILED\n" : "all clock and guard checks right\n", bad); return bad; }
