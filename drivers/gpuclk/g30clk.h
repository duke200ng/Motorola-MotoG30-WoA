#pragma once
#define PLL0_MODE  0x000u
#define PLL1_MODE  0x100u
#define RCG_CMD    0x101Cu
#define RCG_CFG    0x1020u
#define CFG_MASK   0x71Fu
#define CFG_PARK   0x303u
#define PLL_LOCKED 0x80000000u
#define ROOT_OFF   0x80000000u
enum { CLK_OK, CLK_PARK_PLL_OFF, CLK_ROOT_OFF, CLK_UNKNOWN_SOURCE, CLK_RCG_TIMEOUT, CLK_NO_LOCK, CLK_BAD_LEVEL };

typedef struct { unsigned int Mhz, PllKhz, Cfg, Bins; } CLK_LEVEL;
static const CLK_LEVEL ClkLevels[G30GPU_LEVELS] = {
  { 320,       0, CFG_PARK, 0x1F },
  { 465, 1395000, 0x205,    0x1F },
  { 600, 1200000, 0x203,    0x1F },
  { 745, 1490000, 0x203,    0x0F },
  { 820, 1640000, 0x203,    0x07 },
  { 900, 1800000, 0x203,    0x07 },
};

static unsigned int ClkAllowed (unsigned int Raw)
{
  unsigned int bin = (Raw == 0) ? 1 : (Raw == 206) ? 2 : (Raw == 200) ? 4 : (Raw == 157) ? 8 : 16, i, m = 0;
  for (i = 0; i < G30GPU_LEVELS; i++) if (ClkLevels[i].Bins & bin) m |= 1u << i;
  return m;
}

static int ClkWait (unsigned int Off, unsigned int Mask, unsigned int Want, unsigned int Us)
{
  unsigned int t;
  for (t = 0; t <= Us; t += 2) { if ((CRD (Off) & Mask) == Want) return 1; CDELAY (2); }
  return 0;
}

static unsigned int ClkRcg (unsigned int Cfg)
{
  unsigned int old = CRD (RCG_CFG);
  CWR (RCG_CFG, Cfg);
  CWR (RCG_CMD, CRD (RCG_CMD) | 1u);
  if (ClkWait (RCG_CMD, 1, 0, 1000)) return CLK_OK;
  CWR (RCG_CFG, old);
  return CLK_RCG_TIMEOUT;
}

static void ClkPll0Off (void)
{
  CWR (PLL0_MODE, CRD (PLL0_MODE) & ~1u);
  CWR (PLL0_MODE, 0);
}

static int ClkPll0On (unsigned int Khz)
{
  unsigned int l = Khz / 19200, u;
  unsigned long long a = ((unsigned long long)(Khz % 19200) << 40) / 19200;
  CWR (PLL0_MODE, 0);
  CWR (PLL0_MODE + 0x04, l);
  CWR (PLL0_MODE + 0x08, (unsigned int)a);
  CWR (PLL0_MODE + 0x0C, (unsigned int)(a >> 32));
  CWR (PLL0_MODE + 0x18, 0x4001055Bu);
  u = CRD (PLL0_MODE + 0x10) & ~((3u << 20) | (0xFu << 8) | 7u);
  CWR (PLL0_MODE + 0x10, u | (1u << 24) | 7u);
  CWR (PLL0_MODE, 2); CDELAY (5);
  CWR (PLL0_MODE, 6);
  if (!ClkWait (PLL0_MODE, PLL_LOCKED, PLL_LOCKED, 1000)) { CWR (PLL0_MODE, 0); return 0; }
  CDELAY (10);
  CWR (PLL0_MODE, 7); CDELAY (5);
  return 1;
}

static unsigned int ClkNow (void)
{
  unsigned int cfg = CRD (RCG_CFG) & CFG_MASK, src = cfg >> 8, div = cfg & 0x1F, p = (src == 3) ? PLL1_MODE : PLL0_MODE;
  unsigned long long khz;
  if ((src != 2 && src != 3) || div == 0) return 0;
  khz = (unsigned long long)CRD (p + 4) * 19200 + (((unsigned long long)(CRD (p + 0xC) & 0xFF) * 19200) >> 8);
  return (unsigned int)((khz * 2 / (div + 1) + 500) / 1000);
}

static unsigned int ClkSet (unsigned int Level)
{
  unsigned int e, src;
  if (Level >= G30GPU_LEVELS) return CLK_BAD_LEVEL;
  if ((CRD (PLL1_MODE) & (PLL_LOCKED | 7u)) != (PLL_LOCKED | 7u)) return CLK_PARK_PLL_OFF;
  if (CRD (RCG_CMD) & ROOT_OFF) return CLK_ROOT_OFF;
  src = (CRD (RCG_CFG) & CFG_MASK) >> 8;
  if (src != 2 && src != 3) return CLK_UNKNOWN_SOURCE;
  if (src == 2) {
    e = ClkRcg (CFG_PARK);
    if (e != CLK_OK) return e;
  }
  ClkPll0Off ();
  if (Level == 0) return CLK_OK;
  if (!ClkPll0On (ClkLevels[Level].PllKhz)) return CLK_NO_LOCK;
  e = ClkRcg (ClkLevels[Level].Cfg);
  return e;
}

#define GUARD_MS     500
#define GUARD_HOT    850
#define GUARD_DROP   950
#define GUARD_COOL   780
#define GUARD_UP     10
#define GUARD_BLIND  4
typedef struct { unsigned int Cap, Cool, Blind; } CLK_GUARD;
static unsigned int ClkGuard (CLK_GUARD *g, unsigned int Want, int Valid, int Temp10)
{
  if (!Valid) {
    g->Cool = 0;
    if (++g->Blind >= GUARD_BLIND) { g->Blind = GUARD_BLIND; g->Cap = 0; }
  } else {
    g->Blind = 0;
    if (Temp10 >= GUARD_DROP) { g->Cap = 0; g->Cool = 0; }
    else if (Temp10 >= GUARD_HOT) { if (g->Cap > Want) g->Cap = Want; if (g->Cap) g->Cap--; g->Cool = 0; }
    else if (Temp10 >= GUARD_COOL) g->Cool = 0;
    else if (g->Cap < G30GPU_LEVELS - 1 && ++g->Cool >= GUARD_UP) { g->Cap++; g->Cool = 0; }
  }
  return (Want < g->Cap) ? Want : g->Cap;
}
