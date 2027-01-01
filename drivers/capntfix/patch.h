#define PAGE_RVA   0x11000u
#define PAGE_FNV   0xca4aad5971fa5c0ULL
#define PAGE_FNV_P 0x38608acc8ad32058ULL
#define N_FIX 18
static const unsigned short g_fix[N_FIX][2] = {
    {0x258,0x264},{0x2f0,0x2fc},{0x390,0x39c},{0x4d0,0x4dc},{0x520,0x52c},{0x5c8,0x5d4},{0x664,0x670},{0x7a4,0x7b0},{0x97c,0x988},
    {0x9c8,0x9d4},{0xa48,0xa54},{0xacc,0xad8},{0xb6c,0xb78},{0xcac,0xcb8},{0xd6c,0xd78},{0xe48,0xe54},{0xeac,0xeb8},{0xf18,0xf24} };
static unsigned long long page_fnv(const volatile unsigned char *p)
{
    unsigned long long h = 0xcbf29ce484222325ULL; unsigned i;
    for (i = 0; i < 4096; i++) { h ^= p[i]; h *= 0x100000001b3ULL; }
    return h;
}
static void patch_pads(volatile unsigned int *w)
{
    unsigned i;
    for (i = 0; i < N_FIX; i++) { w[g_fix[i][1] / 4] = 0xd5033bbfu; w[g_fix[i][1] / 4 + 1] = 0xd65f03c0u; }
}
static void patch_branches(volatile unsigned int *w)
{
    unsigned i;
    for (i = 0; i < N_FIX; i++) w[g_fix[i][0] / 4] = 0x14000000u | (unsigned)((g_fix[i][1] - g_fix[i][0]) / 4);
}
