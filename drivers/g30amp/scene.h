enum { EV_OPEN = 1, EV_CLKON, EV_CLKOFF, EV_CLOSE, EV_STOP };
static struct { u32 at, what; } ev[64]; static u32 nev, evn, lockheld, wantclose, stopnow, isopen, evclk; static unsigned long long scene0; static u32 forget, leftover;
static void scene (void)
{
  if (wantclose && !lockheld) { u32 i; wantclose = 0; isopen = 0; clockstop = 1; tab[0] = tab[3] = tab[4] = 0; if (forget) for (i = 0; i < 19; i++) lc[i] = 0x401, lo[i] = 0; }
  while (evn < nev && nowt - scene0 >= ev[evn].at) {
    switch (ev[evn].what) {
      case EV_OPEN:   wantclose = 0; isopen = 1; tab[0] = 4; tab[3] = 0x17; tab[4] = 1; break;
      case EV_CLKON:  clockstop = 0; break;
      case EV_CLKOFF: clockstop = 1; break;
      case EV_CLOSE:  clockstop = 1; wantclose = 1; evn++; scene (); return;
      case EV_STOP:   stopnow = 1; break; }
    evn++;
  }
}
static void add (u32 *t, u32 d, u32 w) { *t += d; ev[nev].at = *t; ev[nev++].what = w; }
static void standard (void)
{
  u32 t = 0; nev = 0; leftover = 0;
  add (&t, 100000, EV_OPEN); add (&t, 30000, EV_CLKON); add (&t, 900000, EV_CLKOFF); add (&t, 500000, EV_CLKON); add (&t, 800000, EV_CLKOFF); add (&t, 20000, EV_CLOSE);
  add (&t, 700000, EV_OPEN); add (&t, 200000, EV_CLKON); add (&t, 900000, EV_CLOSE); add (&t, 300000, EV_STOP);
}
static u32 rnd (void);
static u32 rnd (void);
static void anything (void)
{
  static const u32 d[] = { 5, 80, 700, 6000, 40000, 200000, 900000 }; u32 t = 0, n = 3 + rnd () % 14, w = EV_CLOSE, i; nev = 0; forget = rnd () & 1; leftover = !(rnd () & 3);
  for (i = 0; i < n; i++) { w = w == EV_CLOSE ? EV_OPEN : (rnd () % 4 ? (w == EV_CLKON ? EV_CLKOFF : EV_CLKON) : EV_CLOSE); add (&t, 1 + rnd () % d[rnd () % 7], w); }
  add (&t, 1 + rnd () % d[rnd () % 7], EV_STOP);
}
static void scene_start (void) { if (leftover) { lc[6] = lc[7] = lc[8] = 0x6C8; lc[9] = 0x409; lo[6] = lo[7] = lo[8] = 2; } evn = lockheld = wantclose = stopnow = isopen = 0; scene0 = nowt; clockstop = 1; tab[0] = tab[3] = tab[4] = 0; }
