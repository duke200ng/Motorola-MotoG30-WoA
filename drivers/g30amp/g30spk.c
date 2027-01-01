#include <ntddk.h>
typedef UCHAR u8; typedef USHORT u16; typedef ULONG u32;
static PUCHAR gLpi, gSe, gGcc, gVote, gPin[3]; static volatile ULONG *gTab; static HANDLE gKey, gSvc; static PDRIVER_OBJECT gAdcm; static BOOLEAN gOther; static PKMUTEX gLock;
static KEVENT gStop; static PVOID gThread; static PDEVICE_OBJECT gDev;
#define PINLINE     static
#define LRD(p, o)   READ_REGISTER_ULONG ((volatile ULONG *)(gLpi + (p) * 0x1000 + (o)))
#define LWR(p, o, v) WRITE_REGISTER_ULONG ((volatile ULONG *)(gLpi + (p) * 0x1000 + (o)), (v))
#define TAB(e, w)   (gTab[(e) * 5 + (w)])
#define GINLINE       static
#define GI_WITH_WRITE
#define GRD(o)        READ_REGISTER_ULONG ((volatile ULONG *)(gSe + (o)))
#define GWR(o, v)     WRITE_REGISTER_ULONG ((volatile ULONG *)(gSe + (o)), (v))
#define GDELAY(us)    KeStallExecutionProcessor (us)
#define PINP(p)       (gPin[(p) == 97 ? 2 : (p) - 4])
#define PRD(p, o)     READ_REGISTER_ULONG ((volatile ULONG *)(PINP (p) + (o)))
#define PWR(p, o, v)  WRITE_REGISTER_ULONG ((volatile ULONG *)(PINP (p) + (o)), (v))
#define CRD(o)        READ_REGISTER_ULONG ((volatile ULONG *)(gGcc + (o)))
#define CWR(o, v)     WRITE_REGISTER_ULONG ((volatile ULONG *)(gGcc + (o)), (v))
#define VRD()         READ_REGISTER_ULONG ((volatile ULONG *)(gVote + 0xC))
#define VWR(v)        WRITE_REGISTER_ULONG ((volatile ULONG *)(gVote + 0xC), (v))
#define STEP(n)       ((void) 0)
#define NOWUS()       NowUs ()
static u32 NowUs (void) { LARGE_INTEGER f, c = KeQueryPerformanceCounter (&f); return (u32)((ULONGLONG)c.QuadPart / (ULONGLONG)f.QuadPart * 1000000 + (ULONGLONG)c.QuadPart % (ULONGLONG)f.QuadPart * 1000000 / (ULONGLONG)f.QuadPart); }
#define STOPPING()    (KeReadStateEvent (&gStop) != 0)
static VOID Sleep (u32 Us) { LARGE_INTEGER t; t.QuadPart = -10LL * Us; KeWaitForSingleObject (&gStop, Executive, KernelMode, FALSE, &t); }
#define SLEEP(us)     Sleep (us)
static u32 LpiLock (void) { LARGE_INTEGER t; t.QuadPart = -10LL * 200000; return KeWaitForSingleObject (gLock, Executive, KernelMode, FALSE, &t) == STATUS_SUCCESS; }
#define LPI_LOCK()    LpiLock ()
#define LPI_UNLOCK()  KeReleaseMutex (gLock, FALSE)

static KTIMER gTimer; static KDPC gDpc; static volatile LONG gFired;
static KBUGCHECK_CALLBACK_RECORD gCrash; static KBUGCHECK_REASON_CALLBACK_RECORD gCrashIo, gCrashPg;
static VOID AmpOff (void)
{
  WRITE_REGISTER_ULONG ((volatile ULONG *)(gPin[2] + 4), 0);
  WRITE_REGISTER_ULONG ((volatile ULONG *)gPin[2], 0x200);
  (void) READ_REGISTER_ULONG ((volatile ULONG *)gPin[2]);
}
static KDEFERRED_ROUTINE GuardDpc;
static VOID GuardDpc (PKDPC Dpc, PVOID Ctx, PVOID A1, PVOID A2) { UNREFERENCED_PARAMETER (Dpc); UNREFERENCED_PARAMETER (Ctx); UNREFERENCED_PARAMETER (A1); UNREFERENCED_PARAMETER (A2); AmpOff (); gFired = 1; }
static KBUGCHECK_CALLBACK_ROUTINE GuardCrash;
static VOID GuardCrash (PVOID Buffer, ULONG Length) { UNREFERENCED_PARAMETER (Buffer); UNREFERENCED_PARAMETER (Length); AmpOff (); }
static KBUGCHECK_REASON_CALLBACK_ROUTINE GuardDump;
static VOID GuardDump (KBUGCHECK_CALLBACK_REASON Reason, PKBUGCHECK_REASON_CALLBACK_RECORD Record, PVOID Data, ULONG Length)
{
  UNREFERENCED_PARAMETER (Record); UNREFERENCED_PARAMETER (Length);
  AmpOff ();
  if (Reason == KbCallbackAddPages) ((PKBUGCHECK_ADD_PAGES)Data)->Count = 0;
}
static VOID GuardKick (LONG Ms) { LARGE_INTEGER due; due.QuadPart = -10000LL * Ms; if (!gFired) KeSetTimer (&gTimer, due, &gDpc); }
static u32 GuardOn (LONG Ms)
{
  gFired = 0;
  KeInitializeCallbackRecord (&gCrash); KeInitializeCallbackRecord (&gCrashIo); KeInitializeCallbackRecord (&gCrashPg);
  if (!KeRegisterBugCheckCallback (&gCrash, GuardCrash, NULL, 0, (PUCHAR)"g30spk")) return 0;
  if (!KeRegisterBugCheckReasonCallback (&gCrashIo, GuardDump, KbCallbackDumpIo, (PUCHAR)"g30spk")) { KeDeregisterBugCheckCallback (&gCrash); return 0; }
  if (!KeRegisterBugCheckReasonCallback (&gCrashPg, GuardDump, KbCallbackAddPages, (PUCHAR)"g30spk")) { KeDeregisterBugCheckReasonCallback (&gCrashIo); KeDeregisterBugCheckCallback (&gCrash); return 0; }
  KeInitializeTimer (&gTimer);
  KeInitializeDpc (&gDpc, GuardDpc, NULL);
  GuardKick (Ms);
  return 1;
}
static VOID GuardOff (void) { KeCancelTimer (&gTimer); KeFlushQueuedDpcs (); KeDeregisterBugCheckReasonCallback (&gCrashPg); KeDeregisterBugCheckReasonCallback (&gCrashIo); KeDeregisterBugCheckCallback (&gCrash); }
#define GUARD_ON(ms)   GuardOn (ms)
#define GUARD_KICK(ms) GuardKick (ms)
#define GUARD_FIRED()  ((u32)gFired)
#define GUARD_OFF()    GuardOff ()
static BOOLEAN FindAdcm (void);

static u32 Fresh (u32 Try)
{
  if (gAdcm != NULL && (gAdcm->Flags & 1) == 0 && gAdcm->DeviceObject != NULL) return 1;
  if (!Try) return 0;
  if (gAdcm != NULL) { ObDereferenceObject (gAdcm); gAdcm = NULL; }
  return FindAdcm ();
}
#define FRESH(t)      Fresh (t)
static VOID Live (void);
#define LIVE()         Live ()

#include "pincheck_min.h"
#define AC_WORK     SpkWorkAc
#include "ampcheck.h"
#include "spkcore.h"

static VOID Live (void)
{
  UNICODE_STRING n = RTL_CONSTANT_STRING (L"Report");
  ZwSetValueKey (gKey, &n, 0, REG_BINARY, &gL, sizeof (gL));
}

#define CAPADCM_STAMP  0x5F366C69
#define CAPADCM_SIZE   0xAC000
#define CAPADCM_TABLE  0x28A60
#define CAPADCM_LOCK   0x34260
NTSYSAPI NTSTATUS NTAPI ZwQuerySystemInformation (ULONG Class, PVOID Info, ULONG Length, PULONG Needed);
NTSYSAPI NTSTATUS NTAPI ObReferenceObjectByName (PUNICODE_STRING Name, ULONG Attributes, PVOID State, ACCESS_MASK Access, POBJECT_TYPE Type, KPROCESSOR_MODE Mode, PVOID Context, PVOID *Object);
extern POBJECT_TYPE *IoDriverObjectType;
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD SpkUnload;
static KSTART_ROUTINE SpkThread;
_Dispatch_type_(IRP_MJ_SHUTDOWN) static DRIVER_DISPATCH SpkShutdown;

static BOOLEAN OurFirmware (void)
{
  struct { ULONG Provider, Action, Id, Length; } hdr = { 0x41435049, 1, 0x54445344, 0 }, *q;
  ULONG   need = 0, size, i;
  BOOLEAN ok = FALSE;
  ZwQuerySystemInformation (76, &hdr, sizeof (hdr), &need);
  size = need;
  if (size <= sizeof (hdr) || size > 0x200000) return FALSE;
  q = ExAllocatePool2 (POOL_FLAG_PAGED, size, 'S03G');
  if (q == NULL) return FALSE;
  *q = hdr; q->Length = size - sizeof (hdr);
  if (NT_SUCCESS (ZwQuerySystemInformation (76, q, size, &need)))
    for (i = sizeof (hdr); i + 8 <= size && !ok; i++) ok = (RtlCompareMemory ((PUCHAR)q + i, "CAPR0A88", 8) == 8);
  ExFreePoolWithTag (q, 'S03G');
  return ok;
}

static BOOLEAN FindAdcm (void)
{
  UNICODE_STRING n = RTL_CONSTANT_STRING (L"\\Driver\\qcadcm");
  PVOID          o = NULL;
  PUCHAR         b;
  ULONG          pe;
  if (!NT_SUCCESS (ObReferenceObjectByName (&n, OBJ_CASE_INSENSITIVE, NULL, 0, *IoDriverObjectType, KernelMode, NULL, &o))) return FALSE;
  gAdcm = o; b = gAdcm->DriverStart;
  if (b != NULL && gAdcm->DriverSize == CAPADCM_SIZE && gAdcm->DeviceObject != NULL && (gAdcm->Flags & 1) == 0) {
    pe = *(ULONG *)(b + 0x3C);
    if (pe < 0x1000 - 0x100 && *(ULONG *)(b + pe) == 0x4550 && *(ULONG *)(b + pe + 8) == CAPADCM_STAMP) {
      gLock = (PKMUTEX)(b + CAPADCM_LOCK); gTab = (volatile ULONG *)(b + CAPADCM_TABLE);
      return TRUE;
    }
  }
  ObDereferenceObject (gAdcm); gAdcm = NULL; gOther = TRUE;
  return FALSE;
}

static VOID SpkThread (PVOID Ctx)
{
  UNREFERENCED_PARAMETER (Ctx);
  KeSetPriorityThread (KeGetCurrentThread (), LOW_REALTIME_PRIORITY);
  SpkLoop ();
  PsTerminateSystemThread (STATUS_SUCCESS);
}

static VOID SpkEnd (void)
{
  PVOID t = InterlockedExchangePointer (&gThread, NULL);
  KeSetEvent (&gStop, 0, FALSE);
  if (t != NULL) { KeWaitForSingleObject (t, Executive, KernelMode, FALSE, NULL); ObDereferenceObject (t); }
}

static NTSTATUS SpkShutdown (PDEVICE_OBJECT Dev, PIRP Irp)
{
  UNREFERENCED_PARAMETER (Dev);
  SpkEnd ();
  Irp->IoStatus.Status = STATUS_SUCCESS; Irp->IoStatus.Information = 0;
  IoCompleteRequest (Irp, IO_NO_INCREMENT);
  return STATUS_SUCCESS;
}

static const ULONGLONG gIo[6] = { 0x04A84000, 0x0141F000, 0x01479000, 0x00504000, 0x00505000, 0x00561000 };
static PUCHAR *gVa[6] = { &gSe, &gGcc, &gVote, &gPin[0], &gPin[1], &gPin[2] };
static VOID SpkFree (void)
{
  ULONG i;
  for (i = 0; i < 6; i++) if (*gVa[i] != NULL) { MmUnmapIoSpace (*gVa[i], PAGE_SIZE); *gVa[i] = NULL; }
  if (gLpi != NULL) MmUnmapIoSpace (gLpi, PC_PINS * 0x1000);
  if (gW != NULL) ExFreePoolWithTag (gW, 'S03G');
  if (gAdcm != NULL) ObDereferenceObject (gAdcm);
  if (gKey != NULL) ZwClose (gKey);
  if (gSvc != NULL) ZwClose (gSvc);
  if (gDev != NULL) IoDeleteDevice (gDev);
}

static VOID SpkUnload (PDRIVER_OBJECT Drv)
{
  UNREFERENCED_PARAMETER (Drv);
  IoUnregisterShutdownNotification (gDev);
  SpkEnd ();
  SpkFree ();
}

NTSTATUS DriverEntry (PDRIVER_OBJECT Drv, PUNICODE_STRING Path)
{
  UNICODE_STRING    sub = RTL_CONSTANT_STRING (L"Live");
  OBJECT_ATTRIBUTES oa;
  PHYSICAL_ADDRESS  pa;
  HANDLE            h;
  NTSTATUS          st;
  ULONG             i;

  if (!OurFirmware ()) return STATUS_NOT_SUPPORTED;
  if (!FindAdcm ()) return gOther ? STATUS_REVISION_MISMATCH : STATUS_NOT_FOUND;
  KeInitializeEvent (&gStop, NotificationEvent, FALSE);
  InitializeObjectAttributes (&oa, Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
  st = ZwOpenKey (&gSvc, KEY_READ | KEY_WRITE, &oa);
  if (NT_SUCCESS (st)) {
    InitializeObjectAttributes (&oa, &sub, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, gSvc, NULL);
    st = ZwCreateKey (&gKey, KEY_READ | KEY_WRITE, &oa, 0, NULL, REG_OPTION_VOLATILE, NULL);
  }
  if (NT_SUCCESS (st)) {
    gW = ExAllocatePool2 (POOL_FLAG_NON_PAGED, sizeof (*gW), 'S03G');
    pa.QuadPart = 0x0A7C0000;
    gLpi = MmMapIoSpaceEx (pa, PC_PINS * 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    if (gW == NULL || gLpi == NULL) st = STATUS_INSUFFICIENT_RESOURCES;
    for (i = 0; i < 6; i++) { pa.QuadPart = (LONGLONG)gIo[i]; if ((*gVa[i] = MmMapIoSpaceEx (pa, PAGE_SIZE, PAGE_READWRITE | PAGE_NOCACHE)) == NULL) st = STATUS_INSUFFICIENT_RESOURCES; }
  }
  if (NT_SUCCESS (st)) st = IoCreateDevice (Drv, 0, NULL, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &gDev);
  if (NT_SUCCESS (st)) {
    Drv->MajorFunction[IRP_MJ_SHUTDOWN] = SpkShutdown;
    st = IoRegisterShutdownNotification (gDev);
  }
  if (NT_SUCCESS (st)) {
    st = PsCreateSystemThread (&h, THREAD_ALL_ACCESS, NULL, NULL, NULL, SpkThread, NULL);
    if (NT_SUCCESS (st)) {
      if (!NT_SUCCESS (ObReferenceObjectByHandle (h, SYNCHRONIZE, *PsThreadType, KernelMode, &gThread, NULL))) gThread = NULL;
      ZwClose (h);
      if (gThread == NULL) { KeSetEvent (&gStop, 0, FALSE); return STATUS_SUCCESS; }
    } else IoUnregisterShutdownNotification (gDev);
  }
  if (!NT_SUCCESS (st)) { SpkFree (); return st; }
  Drv->DriverUnload = SpkUnload;
  return st;
}
