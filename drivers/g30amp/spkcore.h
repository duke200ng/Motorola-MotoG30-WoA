#define SPK_CEIL      48u
#define SPK_MUTE      180u
#define SPK_GUARD_MS  150
#define SPK_NSET      32
#define SPK_TICK_US   10000
#define SPK_COOL_US   3000000u
#define SPK_WINDOW_US 300000000u
#define SPK_STRIKES   3
#define ST_GOOD   0x0011u
#define ST_FAULT  0xCC0Au
#define ST_NOCLK  0x0020u
#ifdef G30QUIET
#define SPK_OUT   0
#define R4_ON     0x4042u
#define R5_ON     0x0038u
#else
#define SPK_OUT   gLimits
#define R4_ON     0x4040u
#define R5_ON     0x0028u
#endif
enum { SS_IDLE, SS_START, SS_WAIT, SS_PLAY, SS_COOL, SS_LOCKED, SS_GONE };
enum { SE_NONE, SE_PINS, SE_CHIP, SE_POWERON, SE_LIMIT, SE_FAULT, SE_CHANGED, SE_BUS, SE_GUARD, SE_ALIVE, SE_PINBACK, SE_START };

typedef struct {
  u32 version, state, sessions, plays, faults, strikes, why, status, changed, guards;
  u32 seen, ticks, playms, maxtick, nset, id, vol, vbat, temp, r61;
  u32 errs, alive, amp, init, lastirq, pinctl, forgot, waits, busy, lockfail;
  u32 lat, tempmax, vbatmin, notes, rounds, quiet, kept, r2, r3, r4;
} SPKLIVE;
typedef struct { PINCHECK p; AMPCHECK m; } SPKWORK;
static SPKLIVE   gL;
static SPKWORK  *gW;
static const u8  gSetReg[SPK_NSET] = { 0x04, 0x05, 0x06, 0x0C, 0x61, 0x03, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0D, 0x0E, 0x0F, 0x20, 0x59, 0x5A, 0x60, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67, 0x68, 0x69, 0x6A, 0x6B, 0x70, 0x71, 0x72, 0x73 };
static const u8  gTurn[8] = { 3, 0, 3, 4, 3, 1, 3, 2 };
static u32       gSet[SPK_NSET], gNext, gTickNo, gLimits, gGuard, gBad, gBegan;
static GENI_I2C  gBus;

GINLINE u32 Bad (u32 why) { if (gBad == SE_NONE) gBad = why; return 0; }

GINLINE u32 SpkRd (u32 reg)
{
  u8 b[4]; u32 v;
  if (GiRead (&gBus, AMP_ADDR, (u8) reg, b, 2) != GI_OK) { gL.errs++; gL.lastirq = gBus.last_irq; return 0xFFFFFFFFu; }
  v = ((u32) b[0] << 8) | b[1];
  if (reg == 1) { gL.status = v; gL.seen |= v; }
  return v;
}

GINLINE u32 VolReg (u32 half) { return ((half / 12) << 12) | ((half % 12) << 8) | 0x64; }

GINLINE u32 SpkOk (u32 reg, u32 val)
{
  switch (reg) {
    case 0x04: return val == 0x4042 || val == 0x4043 || (val == 0x4040 && SPK_OUT);
    case 0x05: return val == 0x0038 || (val == 0x0028 && SPK_OUT);
    case 0x06: return val == 0x1408;
    case 0x0C: return val <= 0xFFFF && ((val >> 12) * 12 + ((val >> 8) & 15)) >= SPK_CEIL && ((val >> 8) & 15) < 12 && (val & 0xFF) == 0x64;
    case 0x61: return val == (gL.r61 & 0x8FFFu);
  }
  return 0;
}

GINLINE u32 SpkWr (u32 reg, u32 val)
{
  u32 i;
  if (!SpkOk (reg, val)) return Bad (SE_LIMIT);
  for (i = 0; i < 5; i++) if (gSetReg[i] == reg) gSet[i] = val;
  if (GiWrite16 (&gBus, AMP_ADDR, (u8) reg, (u16) val) != GI_OK) { gL.errs++; return Bad (SE_BUS); }
  i = SpkRd (reg);
  if (i == val) return 1;
  gL.changed = (reg << 16) | (i & 0xFFFF);
  return Bad (i > 0xFFFF ? SE_BUS : SE_LIMIT);
}

GINLINE void SpkLearn (void)
{
  u32 i;
  gL.nset = 0;
  for (i = 5; i < SPK_NSET; i++) { gSet[i] = SpkRd (gSetReg[i]); if (SpkRd (gSetReg[i]) != gSet[i]) gSet[i] = 0xFFFFFFFFu; if (gSet[i] != 0xFFFFFFFFu) gL.nset++; }
  gSet[1] = 0x0038;
  gNext = 5; gTickNo = 0;
}

GINLINE u32 SpkSame (u32 i)
{
  u32 v;
  if (gSet[i] == 0xFFFFFFFFu) return 1;
  v = SpkRd (gSetReg[i]);
  if (v == gSet[i]) return 1;
  gL.changed = ((u32) gSetReg[i] << 16) | (v & 0xFFFF);
  return Bad (v > 0xFFFF ? SE_BUS : SE_CHANGED);
}

GINLINE void SpkWait (u32 len) { u32 i; for (i = 0; i < len; i += 50) GDELAY (50); }

#define TK_BAD   0
#define TK_OK    1
#define TK_NOCLK 2
GINLINE u32 SpkTick (u32 full)
{
  u32 i, s = SpkRd (1);
  if (s > 0xFFFF) return Bad (SE_BUS);
  if ((s & ST_FAULT) != 0) return Bad (SE_FAULT);
  if (GUARD_FIRED ()) return Bad (SE_GUARD);
  if (full) { for (i = 0; i < 5; i++) if (!SpkSame (i)) return TK_BAD; }
  else if (!SpkSame (gTurn[gTickNo & 7])) return TK_BAD;
  if ((++gTickNo & 7) == 0) { if (!SpkSame (gNext)) return TK_BAD; if (++gNext == SPK_NSET) gNext = 5; }
  gL.ticks++;
  GUARD_KICK (SPK_GUARD_MS);
  return ((s & ST_NOCLK) != 0 || (s & ST_GOOD) != ST_GOOD) ? TK_NOCLK : TK_OK;
}

GINLINE void SpkReset (void)
{
  u8 b[4];
  PWR (PIN_RST, 4, 0); AcPin (PIN_RST, 0x200);
  SpkWait (50);
  if (GiRead (&gBus, AMP_ADDR, 0, b, 2) == GI_OK) {
    gL.alive++;
    (void) GiWrite16 (&gBus, AMP_ADDR, 0x04, 0x4043);
    (void) GiWrite16 (&gBus, AMP_ADDR, 0x05, 0x0038);
    (void) Bad (SE_ALIVE);
  }
}

GINLINE u32 SpkGoOn (void) { return !STOPPING () && FRESH (0) && PcVote (&gW->p); }

GINLINE u32 SpkQuiet (void)
{
  return SpkWr (5, 0x0038) && SpkWr (4, 0x4042) && SpkWr (0x0C, VolReg (SPK_MUTE));
}

GINLINE u32 SpkFade (u32 from, u32 to)
{
  u32 v = from, t = TK_OK;
  while (v != to) {
    v = to < from ? (v - to > 6 ? v - 6 : to) : (to - v > 6 ? v + 6 : to);
    if (!SpkWr (0x0C, VolReg (v))) return TK_BAD;
    if ((t = SpkTick (0)) != TK_OK) return t;
  }
  return t;
}

GINLINE u32 SpkPlay (void)
{
  u32 t, t0 = NOWUS (), last, now, back = 0;
  (void) SpkRd (2); gL.notes = SpkRd (2);
  if ((t = SpkTick (1)) == TK_BAD) return 0;
  if (t == TK_NOCLK) return 1;
  if (!SpkWr (4, R4_ON)) return 0;
  SpkWait (2000);
  if ((t = SpkTick (1)) == TK_BAD) return 0;
  if (t == TK_OK && !SpkWr (5, R5_ON)) return 0;
  if (t == TK_OK) t = SpkFade (SPK_MUTE, SPK_CEIL);
  if (t == TK_BAD) return 0;
  gL.lat = NOWUS () - gBegan;
  if (t == TK_OK) {
    gL.plays++; gL.state = SS_PLAY; gL.vol = SpkRd (0x0C); LIVE ();
    for (last = NOWUS (); (t = SpkTick (0)) == TK_OK && SpkGoOn (); ) {
      SLEEP (SPK_TICK_US);
      now = NOWUS (); if (now - last > gL.maxtick) gL.maxtick = now - last; last = now;
      if (now - back > 5000000) {
        back = now;
        gL.vbat = SpkRd (0x12); gL.temp = SpkRd (0x13); gL.playms += (now - t0) / 1000; t0 = now;
        if (gL.temp <= 0xFFFF && gL.temp > gL.tempmax) gL.tempmax = gL.temp;
        if (gL.vbat < gL.vbatmin || gL.vbatmin == 0) gL.vbatmin = gL.vbat;
        LIVE ();
      }
    }
    if (t == TK_OK) t = SpkFade (SPK_CEIL, SPK_MUTE);
    gL.playms += (NOWUS () - t0) / 1000;
  }
  if (t == TK_BAD) return 0;
  return SpkQuiet ();
}

static void SpkWhileOn (void)
{
  u32 t, n = 0;
  if (!GUARD_ON (SPK_GUARD_MS)) { (void) Bad (SE_START); return; }
  gGuard = 1;
  while (SpkGoOn () && (t = SpkTick (0)) != TK_BAD) {
    if (t == TK_OK) { if (!SpkPlay ()) break; n = 0; continue; }
    if (gL.state != SS_WAIT) { gL.state = SS_WAIT; gL.waits++; LIVE (); }
    SLEEP (n++ < 100 ? SPK_TICK_US : 3 * SPK_TICK_US);
  }
  SpkReset ();
  if (GUARD_FIRED ()) { gL.guards++; (void) Bad (SE_GUARD); }
  GUARD_OFF ();
  gGuard = 0;
}

GINLINE void SpkPins (void)
{
  PINCHECK *a = &gW->p;
  u32 k, p, ok = 0;
  if (!LPI_LOCK ()) { gL.lockfail++; return; }
  if (FRESH (0) && PcVote (a)) {
    for (k = 0; k < 4; k++) { a->ctl[6 + k] = LRD (6 + k, 0); a->io[6 + k] = LRD (6 + k, 4); }
    gL.pinctl = a->ctl[6];
    for (ok = 1, k = 0; k < 4; k++) {
      p = 6 + k;
      if (((a->ctl[p] ^ PcOn (p, a->ctl[p])) & 0x3FF) == 0) { gL.kept++; a->ctl[p] = (a->ctl[p] & ~0x3FFu) | 1; a->io[p] = 0; }
      else if ((a->ctl[p] & 0x23C) != 0) { ok = 0; gL.pinctl = a->ctl[p] | (p << 16); }
    }
    if (!ok) { gL.busy++; (void) Bad (SE_PINS); }
    else {
      for (k = 0; k < 4; k++) { p = 6 + k; if (p != 9) LWR (p, 4, 2); LWR (p, 0, PcOn (p, a->ctl[p])); }
      for (k = 0; k < 4; k++) if (LRD (6 + k, 0) != PcOn (6 + k, a->ctl[6 + k])) ok = 0;
      a->on = 1;
      if (!ok) (void) Bad (SE_PINS);
    }
  }
  LPI_UNLOCK ();
  if (ok) SpkWhileOn ();
  if (!a->on) return;
  if (!LPI_LOCK ()) { gL.lockfail++; (void) Bad (SE_PINBACK); return; }
  if (FRESH (0) && PcVote (a)) {
    for (k = 0; k < 4; k++) { p = 6 + k; LWR (p, 0, a->ctl[p]); if (p != 9) LWR (p, 4, a->io[p] & 2); }
    for (k = 0; k < 4; k++) if (LRD (6 + k, 0) != a->ctl[6 + k]) (void) Bad (SE_PINBACK);
  } else gL.forgot++;
  LPI_UNLOCK ();
}

GINLINE u32 SpkWorkAc (AMPCHECK *m)
{
  u32 r = AcBus (m);
  gL.id = m->reg[0];
  if (r != AC_OK || m->reg[0] != 0x1852) { (void) Bad (SE_CHIP); return r; }
  if (m->reg[4] != 0x4003 || m->reg[5] != 0x0038 || m->reg[6] != 0x14E8 || m->reg[12] != 0x0064) { (void) Bad (SE_POWERON); return r; }
  if (GiInit (&gBus) != GI_OK) { (void) Bad (SE_BUS); return r; }
  gL.r61 = SpkRd (0x61);
  if (gL.r61 <= 0xFFFF && SpkWr (0x61, gL.r61 & 0x8FFFu) && SpkWr (0x0C, VolReg (SPK_MUTE)) && SpkWr (6, 0x1408) && SpkWr (4, 0x4042)) {
    SpkLearn ();
    gLimits = 1;
    SpkPins ();
    gLimits = 0;
  } else (void) Bad (SE_LIMIT);
  SpkReset ();
  GiQuiet ();
  return r;
}

static void SpkSession (void)
{
  static const SPKWORK none = { { 0 } };
  *gW = none;
  gLimits = gGuard = 0; gBad = SE_NONE; gBegan = NOWUS ();
  if (!PcVote (&gW->p)) return;
  gL.sessions++; gL.state = SS_START; LIVE ();
  AmpCheck (&gW->m);
  gL.amp = gW->m.result; gL.init = gW->m.init;
  if (gW->m.result != AC_OK) (void) Bad (SE_CHIP);
  else if (gW->m.back != 1) (void) Bad (SE_PINBACK);
}

static void SpkLoop (void)
{
  u32 first = 0;
  gL.version = 1;
#ifdef G30QUIET
  gL.quiet = 1;
#endif
  LIVE ();
  while (!STOPPING ()) {
    if (!FRESH (1)) { SLEEP (1000000); continue; }
    if (gL.state != SS_LOCKED && PcVote (&gW->p)) {
      SpkSession ();
      gL.state = SS_IDLE;
      if (gBad != SE_NONE) {
        gL.why = gBad; gL.faults++;
        if (gL.strikes == 0 || NOWUS () - first > SPK_WINDOW_US) { first = NOWUS (); gL.strikes = 0; }
        gL.state = ++gL.strikes >= SPK_STRIKES ? SS_LOCKED : SS_COOL;
        LIVE ();
        if (gL.state == SS_COOL) { u32 t = NOWUS (); while (!STOPPING () && NOWUS () - t < SPK_COOL_US) SLEEP (100000); gL.state = SS_IDLE; }
      }
      LIVE ();
    }
    SLEEP (gL.state == SS_LOCKED ? 500000 : 30000);
  }
  gL.state = SS_GONE;
  LIVE ();
}
