#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
typedef struct { _Alignas(128) volatile LONG a; _Alignas(128) volatile LONG b; _Alignas(128) volatile LONG64 rounds, lost, slow; int cpu; } PAIR;
static PAIR g[4]; static volatile LONG g_stop; static int g_np;
static void side(PAIR *p, volatile LONG *mine, volatile LONG *other, int first, unsigned seed)
{
    LONG n = 0;
    for (;;) {
        if (!first) {
            while (*mine == n) {
                LONG old = n;
                if (!WaitOnAddress(mine, &old, sizeof old, 1000) && GetLastError() == ERROR_TIMEOUT) {
                    if (*mine != n) InterlockedIncrement64(&p->lost); else InterlockedIncrement64(&p->slow);
                    if (g_stop) return;
                }
            }
            n++;
            if (mine == &p->a) InterlockedIncrement64(&p->rounds);
        }
        first = 0;
        seed = seed * 1103515245u + 12345u;
        for (unsigned i = (seed >> 16) % 1200; i; i--) YieldProcessor();
        *other = *other + 1;
        WakeByAddressSingle((PVOID)other);
        if (g_stop) return;
    }
}
static DWORD WINAPI ta(PVOID v) { PAIR *p = v; SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1 << p->cpu); side(p, &p->a, &p->b, 1, 7u + p->cpu); return 0; }
static DWORD WINAPI tb(PVOID v) { PAIR *p = v; SetThreadAffinityMask(GetCurrentThread(), (DWORD_PTR)1 << (p->cpu + 1)); side(p, &p->b, &p->a, 0, 99u + p->cpu); return 0; }
int main(int c, char **v)
{
    int s = c > 1 ? atoi(v[1]) : 60, i; HANDLE h[8]; SYSTEM_INFO si; LONG64 r = 0, l = 0, w = 0;
    GetSystemInfo(&si); g_np = si.dwNumberOfProcessors >= 8 ? 4 : si.dwNumberOfProcessors / 2; if (g_np < 1) return 2;
    for (i = 0; i < g_np; i++) { g[i].cpu = 2 * i; h[2*i] = CreateThread(0, 0, tb, &g[i], 0, 0); h[2*i+1] = CreateThread(0, 0, ta, &g[i], 0, 0); }
    Sleep(s * 1000); InterlockedExchange(&g_stop, 1); WaitForMultipleObjects(2 * g_np, h, TRUE, 5000);
    for (i = 0; i < g_np; i++) { printf("cpu %d+%d: %lld hand-overs, %lld lost wake-ups, %lld slow\n", 2*i, 2*i+1, g[i].rounds, g[i].lost, g[i].slow); r += g[i].rounds; l += g[i].lost; w += g[i].slow; }
    printf("TOTAL %lld hand-overs, %lld LOST wake-ups, %lld slow, %d s\n", r, l, w, s); return 0;
}
