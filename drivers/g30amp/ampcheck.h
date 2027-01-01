#include "geni_i2c.h"
#define AC_OK        0
#define AC_NO_PIN    1
#define AC_NO_CLOCK  2
#define AC_ENGINE    3
#define AC_SILENT    4
#define AC_UNSTABLE  5
#define AC_NOT_OFF   6

#define AMP_ADDR   0x34
#define PIN_SDA    4
#define PIN_SCL    5
#define PIN_RST    97
#define VOTE_NEED  ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 11))
#define VOTE_SE1   (1u << 11)
#define RCG_CMD    0x278
#define RCG_CFG    0x27C

typedef struct {
  u32 result, step, init, off, fw, hw0, hw1, last_irq, vote, rcg, tries, good;
  u32 ctl[3], io[3];
  u32 idle;
  u32 err[16], reg[16];
  u32 other, other_id;
  u32 back;
} AMPCHECK;

GINLINE u32 AcClocks (AMPCHECK *a)
{
  static const u32 cb[] = { 0x004, 0x008, 0x00C, 0x014, 0x274 };
  u32 i, t, off = 0;
  a->vote = VRD ();
  if ((a->vote & VOTE_NEED) != VOTE_NEED) VWR (a->vote | VOTE_NEED);
  a->rcg = CRD (RCG_CFG);
  if ((a->rcg & 0x71F) != 0) {
    CWR (RCG_CFG, 0);
    CWR (RCG_CMD, CRD (RCG_CMD) | 1);
    for (t = 0; t < 500 && (CRD (RCG_CMD) & 1) != 0; t++) GDELAY (1);
    if ((CRD (RCG_CMD) & 1) != 0) off |= 1u << 8;
  }
  for (i = 0; i < 5; i++) {
    for (t = 0; t < 2000 && (CRD (cb[i]) & 0x80000000u) != 0; t++) GDELAY (1);
    if ((CRD (cb[i]) & 0x80000000u) != 0) off |= 1u << i;
  }
  return off;
}

GINLINE void AcPin (u32 pin, u32 ctl) { PWR (pin, 0, ctl); (void) PRD (pin, 0); }

GINLINE u32 AcBus (AMPCHECK *a)
{
  GENI_I2C g;
  u8  b[4];
  u32 i, e, id = 0;

  STEP (3);
  a->init = GiInit (&g);
  a->fw = g.fw; a->hw0 = g.hw0; a->hw1 = g.hw1;
  if (a->init != GI_OK) return AC_ENGINE;
  STEP (4);
  a->other = GiRead (&g, 0x42, 0, b, 1);
  a->other_id = (a->other == GI_OK) ? b[0] : 0;
  STEP (5);
  for (a->tries = 0; a->tries < 20; a->tries++) {
    e = GiRead (&g, AMP_ADDR, 0, b, 2);
    if (e != GI_OK) { a->err[0] = e; a->last_irq = g.last_irq; if (a->good == 0 && a->tries >= 2) break; continue; }
    i = ((u32) b[0] << 8) | b[1];
    if (a->good != 0 && i != id) { a->reg[0] = i; GiQuiet (); return AC_UNSTABLE; }
    id = i; a->good++;
  }
  a->reg[0] = id;
  if (a->good == 0) { GiQuiet (); return AC_SILENT; }
  for (i = 1; i < 16; i++) {
    if (i == 2) { a->err[i] = 0xFF; continue; }
    a->err[i] = GiRead (&g, AMP_ADDR, (u8) i, b, 2);
    if (a->err[i] == GI_OK) a->reg[i] = ((u32) b[0] << 8) | b[1]; else a->last_irq = g.last_irq;
  }
  GiQuiet ();
  if (a->good < 18 || id == 0 || id == 0xFFFF) return AC_UNSTABLE;
  return (a->err[4] == GI_OK && (a->reg[4] & 1) != 0) ? AC_OK : AC_NOT_OFF;
}

#ifndef AC_WORK
#define AC_WORK(a) AcBus (a)
#else
GINLINE u32 AC_WORK (AMPCHECK *a);
#endif

GINLINE void AmpCheck (AMPCHECK *a)
{
  static const u32 pin[3] = { PIN_SDA, PIN_SCL, PIN_RST };
  u32 i;

  STEP (1);
  for (i = 0; i < 3; i++) if ((PRD (pin[i], 0x10) & 1) == 0) { a->result = AC_NO_PIN; return; }
  for (i = 0; i < 3; i++) { a->ctl[i] = PRD (pin[i], 0); a->io[i] = PRD (pin[i], 4); }

  AcPin (PIN_SDA, 0); AcPin (PIN_SCL, 0);
  GDELAY (50);
  a->idle = (PRD (PIN_SDA, 4) & 1) | ((PRD (PIN_SCL, 4) & 1) << 1);

  STEP (2);
  a->off = AcClocks (a);
  if (a->off != 0) a->result = AC_NO_CLOCK;
  else {
    PWR (PIN_RST, 4, 0);
    AcPin (PIN_RST, 0x200);
    for (i = 0; i < 40; i++) GDELAY (50);
    PWR (PIN_RST, 4, 2);
    for (i = 0; i < 100; i++) GDELAY (50);
    AcPin (PIN_SDA, 1u << 2); AcPin (PIN_SCL, 1u << 2);
    a->result = AC_WORK (a);
  }
  STEP (6);
  PWR (PIN_RST, 4, a->io[2] & 2);
  AcPin (PIN_RST, a->ctl[2]); AcPin (PIN_SDA, a->ctl[0]); AcPin (PIN_SCL, a->ctl[1]);
  VWR ((VRD () & ~VOTE_SE1) | (a->vote & VOTE_SE1));
  a->back = PRD (PIN_RST, 0) == a->ctl[2] && PRD (PIN_SDA, 0) == a->ctl[0] && PRD (PIN_SCL, 0) == a->ctl[1] && ((PRD (PIN_RST, 4) ^ a->io[2]) & 2) == 0;
  STEP (7);
}
