#include <wdm.h>
#include <patch.h>

#ifndef SEC_IMAGE
#define SEC_IMAGE 0x01000000
#endif
NTSYSAPI NTSTATUS NTAPI ZwUnmapViewOfSection(HANDLE, PVOID);
typedef ULONG_PTR (NTAPI *IPI_FN)(ULONG_PTR);
NTKERNELAPI ULONG_PTR KeIpiGenericCall(IPI_FN, ULONG_PTR);
NTKERNELAPI ULONG KeQueryActiveProcessorCountEx(USHORT);
extern __declspec(dllimport) PEPROCESS PsInitialSystemProcess;
#define CURPROC ((HANDLE)(LONG_PTR)-1)

typedef struct { volatile unsigned int *W; ULONG Cpus; volatile LONG Arrived; volatile LONG Done; } CTX;
static CTX g_ctx;
static CTX * volatile g_reloc = &g_ctx;
static WCHAR g_path[260];

static void SyncCode(volatile unsigned int *w)
{
    ULONG_PTR a = (ULONG_PTR)w, e = a + 4096;
    for (; a < e; a += 16) __asm__ volatile("dc cvau, %0" :: "r"(a) : "memory");
    __asm__ volatile("dsb ish\n ic ialluis\n dsb ish\n isb" ::: "memory");
}

static ULONG_PTR NTAPI Ipi(ULONG_PTR p)
{
    CTX *c = (CTX *)p;
    if (_InterlockedIncrement(&c->Arrived) == 1) {
        while ((ULONG)c->Arrived < c->Cpus) __asm__ volatile("yield");
        __asm__ volatile("dmb ish" ::: "memory");
        patch_pads(c->W); SyncCode(c->W);
        patch_branches(c->W); SyncCode(c->W);
        c->Done = 1; __asm__ volatile("dsb ish" ::: "memory");
    } else {
        while (!c->Done) __asm__ volatile("yield");
        __asm__ volatile("dmb ish\n isb" ::: "memory");
    }
    return 0;
}

static void Note(PCWSTR name, ULONG v) { RtlWriteRegistryValue(RTL_REGISTRY_ABSOLUTE, g_path, name, REG_DWORD, &v, sizeof v); }

DRIVER_INITIALIZE DriverEntry;
NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    UNICODE_STRING fn; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK iosb; HANDLE file = NULL, sec = NULL; PVOID view = NULL; SIZE_T vs = 0;
    PMDL mdl = NULL; volatile unsigned int *w; unsigned long long h; NTSTATUS st; ULONG step = 1; BOOLEAN keep = FALSE;
    UNREFERENCED_PARAMETER(drv);
    if (reg->Length >= sizeof g_path) return STATUS_NAME_TOO_LONG;
    RtlCopyMemory(g_path, reg->Buffer, reg->Length);
    st = STATUS_INVALID_DEVICE_STATE;
    if (PsGetCurrentProcess() != PsInitialSystemProcess) goto out;
    step = 2; RtlInitUnicodeString(&fn, L"\\SystemRoot\\System32\\ntdll.dll");
    InitializeObjectAttributes(&oa, &fn, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    st = ZwOpenFile(&file, FILE_READ_DATA | FILE_EXECUTE | SYNCHRONIZE, &oa, &iosb, FILE_SHARE_READ | FILE_SHARE_DELETE, FILE_SYNCHRONOUS_IO_NONALERT);
    if (!NT_SUCCESS(st)) goto out;
    step = 3; InitializeObjectAttributes(&oa, NULL, OBJ_KERNEL_HANDLE, NULL, NULL);
    st = ZwCreateSection(&sec, SECTION_MAP_READ | SECTION_MAP_EXECUTE | SECTION_QUERY, &oa, NULL, PAGE_EXECUTE, SEC_IMAGE, file);
    if (!NT_SUCCESS(st)) goto out;
    step = 4; st = ZwMapViewOfSection(sec, CURPROC, &view, 0, 0, NULL, &vs, ViewUnmap, 0, PAGE_EXECUTE_READ);
    if (!NT_SUCCESS(st)) { view = NULL; goto out; }
    step = 5; st = STATUS_REVISION_MISMATCH;
    if (vs < PAGE_RVA + 4096) goto out;
    mdl = IoAllocateMdl((PUCHAR)view + PAGE_RVA, 4096, FALSE, FALSE, NULL);
    if (!mdl) { st = STATUS_INSUFFICIENT_RESOURCES; goto out; }
    step = 6;
    __try { MmProbeAndLockPages(mdl, KernelMode, IoReadAccess); st = STATUS_SUCCESS; }
    __except (EXCEPTION_EXECUTE_HANDLER) { st = GetExceptionCode(); }
    if (!NT_SUCCESS(st)) { IoFreeMdl(mdl); mdl = NULL; goto out; }
    step = 7; st = STATUS_INSUFFICIENT_RESOURCES;
    w = MmMapLockedPagesSpecifyCache(mdl, KernelMode, MmCached, NULL, FALSE, NormalPagePriority);
    if (!w) goto unlock;
    step = 8; h = page_fnv((const volatile unsigned char *)w);
    if (h == PAGE_FNV_P) { st = STATUS_ALREADY_COMMITTED; goto unmap; }
    if (h != PAGE_FNV) { st = STATUS_REVISION_MISMATCH; goto unmap; }
    step = 9; st = MmProtectMdlSystemAddress(mdl, PAGE_READWRITE);
    if (!NT_SUCCESS(st)) goto unmap;
    g_ctx.W = w; g_ctx.Cpus = KeQueryActiveProcessorCountEx(0xffff);
    KeIpiGenericCall(Ipi, (ULONG_PTR)g_reloc);
    keep = TRUE;
    step = 10; st = page_fnv((const volatile unsigned char *)w) == PAGE_FNV_P ? STATUS_SUCCESS : STATUS_DATA_ERROR;
    if (NT_SUCCESS(st)) step = 0;
unmap:
    MmUnmapLockedPages((PVOID)w, mdl);
unlock:
    if (!keep) { MmUnlockPages(mdl); IoFreeMdl(mdl); }
out:
    if (view) ZwUnmapViewOfSection(CURPROC, view);
    if (sec) ZwClose(sec);
    if (file) ZwClose(file);
    Note(L"LastStep", step); Note(L"LastStatus", (ULONG)st); Note(L"Cpus", g_ctx.Cpus);
    return keep ? STATUS_SUCCESS : st;
}
