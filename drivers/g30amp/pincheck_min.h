#define PC_OK       0
#define PC_NO_VOTE  1
#define PC_LOST     2
#define PC_BUSY     3
#define PC_STUCK    4
#define PC_PINS     19
#define PC_LOOPS    4000
typedef struct {
  u32 result, handle, users, after;
  u32 ctl[PC_PINS], io[PC_PINS];
  u32 ones[4], changes[4], loops, us;
  u32 on, back;
  u32 ctl2[4], io2[4], ones2[4], changes2[4], loops2, us2;
} PINCHECK;

PINLINE u32 PcVote (PINCHECK *a)
{
  u32 e;
  for (e = 0; e < 3; e++)
    if (TAB (e, 0) == 4 && TAB (e, 3) != 0 && TAB (e, 4) != 0 && TAB (e, 4) < 100) { a->handle = TAB (e, 3); a->users = TAB (e, 4); return 1; }
  return 0;
}

PINLINE u32 PcOn (u32 pin, u32 ctl) { return (pin == 9) ? (ctl & ~0x3FFu) | 0x009 : (ctl & ~0x3FFu) | 0x2C8; }
