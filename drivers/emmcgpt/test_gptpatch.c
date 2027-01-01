#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned char UCHAR; typedef unsigned int ULONG; typedef unsigned long long ULONGLONG;
typedef size_t SIZE_T; typedef unsigned char BOOLEAN;
#define TRUE 1
#define FALSE 0
#include "gptpatch.h"

static UCHAR *load(const char *f) {
    UCHAR *b = calloc(1, GPT_BYTES); FILE *h = fopen(f, "rb");
    if (!h || fread(b, 1, GPT_BYTES, h) != GPT_BYTES) { fprintf(stderr, "read %s failed\n", f); exit(2); }
    fclose(h); return b;
}
static int diff(const UCHAR *a, const UCHAR *b) { int n = 0; for (size_t i = 0; i < GPT_BYTES; i++) n += a[i] != b[i]; return n; }

int main(int argc, char **argv) {
    ULONGLONG last = strtoull(argv[3], 0, 10), s, e;
    UCHAR *p0 = load(argv[1]), *b0 = load(argv[2]);
    UCHAR *p = malloc(GPT_BYTES), *b = malloc(GPT_BYTES);
    int fails = 0;

    memcpy(p, p0, GPT_BYTES); memcpy(b, b0, GPT_BYTES);
    if (!BuildImages(p, b, last, 0, &s, &e)) { puts("FAIL: stock table not recognised"); return 1; }
    printf("userdata LBA %llu-%llu\n", s, e);
    printf("hide=0: primary bytes changed %d, backup bytes changed %d\n", diff(p, p0), diff(b, b0));
    if (!HeaderValid(p, p + SECTOR, Rd32(p + 80), 128, 1)) { puts("FAIL: patched primary invalid"); fails++; }
    if (!HeaderValid(b + GPT_BYTES - SECTOR, b, Rd32(p + 80), 128, last)) { puts("FAIL: patched backup invalid"); fails++; }
    if (argc > 5) {
        UCHAR *ep = load(argv[4]), *eb = load(argv[5]);
        printf("vs type-only table built by mktype.py: primary diff %d, backup diff %d\n", diff(p, ep), diff(b, eb));
        if (diff(p, ep) || diff(b, eb)) fails++;
    }

    memcpy(p, p0, GPT_BYTES); memcpy(b, b0, GPT_BYTES);
    if (!BuildImages(p, b, last, 1, &s, &e)) { puts("FAIL: hide=1"); fails++; }
    else {
        int used = 0; for (ULONG i = 0; i < Rd32(p + 80); i++) { UCHAR *x = p + SECTOR + i * 128; int z = 1; for (int k = 0; k < 16; k++) z &= !x[k]; used += !z; }
        printf("hide=1: non-empty entries %d, primary valid %d\n", used, HeaderValid(p, p + SECTOR, Rd32(p + 80), 128, 1));
        if (used != 1) fails++;
    }

    memcpy(p, p0, GPT_BYTES); memset(b, 0, GPT_BYTES);
    if (!BuildImages(p, b, last, 0, &s, &e) || !HeaderValid(b + GPT_BYTES - SECTOR, b, Rd32(p + 80), 128, last)) { puts("FAIL: backup rebuild"); fails++; }
    else puts("zeroed backup: rebuilt and valid");

    memcpy(p, p0, GPT_BYTES); memcpy(b, b0, GPT_BYTES); p[SECTOR + 100] ^= 1;
    printf("corrupted primary rejected: %s\n", BuildImages(p, b, last, 0, &s, &e) ? "NO" : "yes"); if (BuildImages(p, b, last, 0, &s, &e)) fails++;
    memcpy(p, p0, GPT_BYTES); memcpy(b, b0, GPT_BYTES);
    printf("wrong disk size rejected: %s\n", BuildImages(p, b, last - 1, 0, &s, &e) ? "NO" : "yes");
    memset(p, 0, GPT_BYTES);
    printf("blank disk rejected: %s\n", BuildImages(p, b, last, 0, &s, &e) ? "NO" : "yes");

    puts(fails ? "RESULT: FAIL" : "RESULT: PASS");
    return fails != 0;
}
