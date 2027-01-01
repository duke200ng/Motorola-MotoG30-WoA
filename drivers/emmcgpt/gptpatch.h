#ifndef GPTPATCH_H
#define GPTPATCH_H

#define SECTOR          512ULL
#define GPT_SECTORS     33ULL
#define GPT_BYTES       (GPT_SECTORS * SECTOR)

static const UCHAR TypeUserdata[16] = {0xe6,0xe7,0x81,0x1b,0x0d,0xf5,0x9b,0x41,0xa7,0x39,0x2a,0xee,0xf8,0xda,0x33,0x35};
static const UCHAR TypeBasicData[16] = {0xa2,0xa0,0xd0,0xeb,0xe5,0xb9,0x33,0x44,0x87,0xc0,0x68,0xb6,0xb7,0x26,0x99,0xc7};
static const UCHAR NameUserdata[18] = {'u',0,'s',0,'e',0,'r',0,'d',0,'a',0,'t',0,'a',0,0,0};

static ULONG Crc32(const UCHAR *p, SIZE_T n)
{
    ULONG c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++)
            c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

static ULONG  Rd32(const UCHAR *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((ULONG)p[3] << 24); }
static ULONGLONG Rd64(const UCHAR *p) { return Rd32(p) | ((ULONGLONG)Rd32(p + 4) << 32); }
static void   Wr32(UCHAR *p, ULONG v) { p[0] = (UCHAR)v; p[1] = (UCHAR)(v >> 8); p[2] = (UCHAR)(v >> 16); p[3] = (UCHAR)(v >> 24); }

static BOOLEAN HeaderValid(UCHAR *h, const UCHAR *e, ULONG count, ULONG size, ULONGLONG myLba)
{
    ULONG hsize = Rd32(h + 12), saved;
    BOOLEAN ok;
    if (memcmp(h, "EFI PART", 8) != 0 || hsize < 92 || hsize > 512) return FALSE;
    if (Rd64(h + 24) != myLba || Rd32(h + 80) != count || Rd32(h + 84) != size) return FALSE;
    saved = Rd32(h + 16);
    Wr32(h + 16, 0);
    ok = (Crc32(h, hsize) == saved);
    Wr32(h + 16, saved);
    return ok && Crc32(e, (SIZE_T)count * size) == Rd32(h + 88);
}

static void FixHeader(UCHAR *h, const UCHAR *e, ULONG count, ULONG size)
{
    Wr32(h + 88, Crc32(e, (SIZE_T)count * size));
    Wr32(h + 16, 0);
    Wr32(h + 16, Crc32(h, Rd32(h + 12)));
}

static void Wr64(UCHAR *p, ULONGLONG v) { Wr32(p, (ULONG)v); Wr32(p + 4, (ULONG)(v >> 32)); }

static BOOLEAN BuildImages(UCHAR *p, UCHAR *b, ULONGLONG last, ULONG hide, ULONGLONG *start, ULONGLONG *end)
{
    ULONG count = Rd32(p + 80), size = Rd32(p + 84), i, ud = 0xFFFFFFFFu;
    UCHAR *ent = p + SECTOR, *bh = b + GPT_BYTES - SECTOR;
    SIZE_T bytes;
    if (size != 128 || count == 0 || (ULONGLONG)count * size > (GPT_SECTORS - 1) * SECTOR || Rd64(p + 72) != 2) return FALSE;
    bytes = (SIZE_T)count * size;
    if (!HeaderValid(p, ent, count, size, 1) || Rd64(p + 32) != last) return FALSE;
    for (i = 0; i < count; i++) {
        UCHAR *e = ent + (SIZE_T)i * size;
        if (memcmp(e, TypeUserdata, 16) == 0 && memcmp(e + 56, NameUserdata, 18) == 0) { ud = i; break; }
    }
    if (ud == 0xFFFFFFFFu) return FALSE;
    *start = Rd64(ent + (SIZE_T)ud * size + 32);
    *end   = Rd64(ent + (SIZE_T)ud * size + 40);
    if (*start < 34 || *end < *start || *end >= last - (GPT_SECTORS - 1)) return FALSE;

    if (!HeaderValid(bh, b, count, size, last) || memcmp(b, ent, bytes) != 0) {
        memset(b, 0, (SIZE_T)GPT_BYTES);
        memcpy(b, ent, bytes);
        memcpy(bh, p, (SIZE_T)SECTOR);
        Wr64(bh + 24, last);
        Wr64(bh + 32, 1);
        Wr64(bh + 72, last - (GPT_SECTORS - 1));
    }
    if (hide) {
        UCHAR keep[128];
        memcpy(keep, ent + (SIZE_T)ud * size, 128);
        memset(ent, 0, bytes);
        memcpy(ent + (SIZE_T)ud * size, keep, 128);
    }
    memcpy(ent + (SIZE_T)ud * size, TypeBasicData, 16);
    memcpy(b, ent, bytes);
    FixHeader(p, ent, count, size);
    FixHeader(bh, b, count, size);
    return TRUE;
}
#endif
