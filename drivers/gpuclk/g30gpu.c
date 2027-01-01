#include <ntddk.h>
#include <wdmsec.h>
#include "g30gpu.h"

#define GPUCC_PA  0x05990000ull
#define TSENS_PA  0x04411000ull
#define SROT_PA   0x04410000ull
#define FUSE_PA   0x01B46000ull
static volatile UCHAR *gCc, *gTm;
#define CRD(o)     READ_REGISTER_ULONG ((volatile ULONG *)(gCc + (o)))
#define CWR(o, v)  WRITE_REGISTER_ULONG ((volatile ULONG *)(gCc + (o)), (v))
#define CDELAY(n)  KeStallExecutionProcessor (n)
#include "g30clk.h"

static PDEVICE_OBJECT gDev;
static FAST_MUTEX     gLock;
static KEVENT         gStop;
static PKTHREAD       gThread;
static CLK_GUARD      gGuard = { G30GPU_LEVELS - 1, 0, 0 };
static ULONG          gWant, gRun, gBin, gAllowed, gSwitches, gError, gFails;
static BOOLEAN        gClosing;
static UNICODE_STRING gLink = RTL_CONSTANT_STRING (L"\\DosDevices\\G30Gpu");

NTSYSAPI NTSTATUS NTAPI ZwQuerySystemInformation (ULONG Class, PVOID Info, ULONG Length, PULONG Needed);
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD G30Unload;
static KSTART_ROUTINE G30Thread;
static DRIVER_DISPATCH G30Open, G30Control, G30Shutdown;

static BOOLEAN OurFirmware (void)
{
  static const char want[] = "CAPR0A88";
  struct { ULONG Provider, Action, Id, Length; } *q;
  ULONG    size = 0, need = 0, i;
  PUCHAR   p;
  BOOLEAN  ok = FALSE;
  ULONG    hdr[4] = { 0x41435049 , 1, 0x54445344 , 0 };

  ZwQuerySystemInformation (76, hdr, sizeof (hdr), &need);
  size = need;
  if (size <= sizeof (hdr) || size > 0x200000) return FALSE;
  q = ExAllocatePool2 (POOL_FLAG_PAGED, size, 'G03G');
  if (q == NULL) return FALSE;
  q->Provider = hdr[0]; q->Action = 1; q->Id = hdr[2]; q->Length = size - sizeof (hdr);
  if (NT_SUCCESS (ZwQuerySystemInformation (76, q, size, &need))) {
    p = (PUCHAR)(q + 1);
    for (i = 0; i + 8 <= size - sizeof (hdr) && !ok; i++) ok = (RtlCompareMemory (p + i, want, 8) == 8);
  }
  ExFreePoolWithTag (q, 'G03G');
  return ok;
}

static volatile UCHAR *MapIo (ULONGLONG Pa, SIZE_T Len)
{
  PHYSICAL_ADDRESS a;
  a.QuadPart = (LONGLONG)Pa;
  return MmMapIoSpaceEx (a, Len, PAGE_READWRITE | PAGE_NOCACHE);
}

static BOOLEAN ReadTemp (ULONG Sensor, int *Temp10)
{
  ULONG i, v;
  for (i = 0; i < 20; i++) {
    v = READ_REGISTER_ULONG ((volatile ULONG *)(gTm + 0xA0 + Sensor * 4));
    if (v & (1u << 21)) {
      *Temp10 = (int)(v << 20) >> 20;
      return (*Temp10 > -400 && *Temp10 < 1500);
    }
    KeStallExecutionProcessor (5);
  }
  return FALSE;
}

static NTSTATUS RunLevel (ULONG Level)
{
  ULONG e;
  if (Level == gRun) return STATUS_SUCCESS;
  e = ClkSet (Level);
  gSwitches++;
  if (e == CLK_OK) { gRun = Level; gFails = 0; return STATUS_SUCCESS; }
  gError = e;
  gRun = (((CRD (RCG_CFG) & CFG_MASK) >> 8) == 3) ? 0 : gRun;
  gWant = 0;
  gFails++;
  return STATUS_IO_DEVICE_ERROR;
}

static VOID G30Thread (PVOID Context)
{
  LARGE_INTEGER t;
  UNREFERENCED_PARAMETER (Context);
  t.QuadPart = -10000LL * GUARD_MS;
  while (KeWaitForSingleObject (&gStop, Executive, KernelMode, FALSE, &t) == STATUS_TIMEOUT) {
    int     temp = 0;
    BOOLEAN ok = ReadTemp (G30GPU_SENSOR, &temp);
    ULONG   lvl;
    ExAcquireFastMutex (&gLock);
    lvl = ClkGuard (&gGuard, gWant, ok, temp);
    if (!gClosing && gFails < 10) RunLevel (lvl);
    ExReleaseFastMutex (&gLock);
  }
  PsTerminateSystemThread (STATUS_SUCCESS);
}

static NTSTATUS Done (PIRP Irp, NTSTATUS St, ULONG_PTR Info)
{
  Irp->IoStatus.Status = St;
  Irp->IoStatus.Information = Info;
  IoCompleteRequest (Irp, IO_NO_INCREMENT);
  return St;
}

static NTSTATUS G30Open (PDEVICE_OBJECT Dev, PIRP Irp) { UNREFERENCED_PARAMETER (Dev); return Done (Irp, STATUS_SUCCESS, 0); }

static VOID Park (void)
{
  ExAcquireFastMutex (&gLock);
  gClosing = TRUE; gWant = 0;
  RunLevel (0);
  ExReleaseFastMutex (&gLock);
}

static NTSTATUS G30Shutdown (PDEVICE_OBJECT Dev, PIRP Irp) { UNREFERENCED_PARAMETER (Dev); Park (); return Done (Irp, STATUS_SUCCESS, 0); }

static NTSTATUS G30Control (PDEVICE_OBJECT Dev, PIRP Irp)
{
  PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation (Irp);
  PVOID              buf = Irp->AssociatedIrp.SystemBuffer;
  ULONG              i;

  UNREFERENCED_PARAMETER (Dev);
  switch (s->Parameters.DeviceIoControl.IoControlCode) {
  case IOCTL_G30GPU_GET: {
    G30GPU_STATE *o = buf;
    if (s->Parameters.DeviceIoControl.OutputBufferLength < sizeof (*o)) return Done (Irp, STATUS_BUFFER_TOO_SMALL, 0);
    RtlZeroMemory (o, sizeof (*o));
    o->Version = G30GPU_VERSION;
    for (i = 0; i < G30GPU_SENSORS; i++) if (ReadTemp (i, &o->Temp[i])) o->TempValid |= 1u << i;
    ExAcquireFastMutex (&gLock);
    for (i = 0; i < G30GPU_LEVELS; i++) o->Mhz[i] = ClkLevels[i].Mhz;
    o->Allowed = gAllowed; o->WantedMhz = ClkLevels[gWant].Mhz; o->CurrentMhz = ClkNow (); o->Limited = gRun < gWant;
    o->SpeedBin = gBin; o->Switches = gSwitches; o->LastError = gError;
    o->Rcg = CRD (RCG_CFG); o->Pll0Mode = CRD (PLL0_MODE); o->Pll1Mode = CRD (PLL1_MODE);
    ExReleaseFastMutex (&gLock);
    return Done (Irp, STATUS_SUCCESS, sizeof (*o));
  }
  case IOCTL_G30GPU_SET: {
    NTSTATUS st = STATUS_INVALID_PARAMETER;
    ULONG    mhz;
    if (s->Parameters.DeviceIoControl.InputBufferLength < sizeof (ULONG)) return Done (Irp, st, 0);
    mhz = *(ULONG *)buf;
    ExAcquireFastMutex (&gLock);
    for (i = 0; i < G30GPU_LEVELS; i++) {
      if (ClkLevels[i].Mhz != mhz || !(gAllowed & (1u << i)) || gClosing) continue;
      gError = 0; gFails = 0; gWant = i;
      st = RunLevel (i < gGuard.Cap ? i : gGuard.Cap);
    }
    ExReleaseFastMutex (&gLock);
    return Done (Irp, st, 0);
  }
  }
  return Done (Irp, STATUS_INVALID_DEVICE_REQUEST, 0);
}

static VOID Unmap (void)
{
  if (gCc) MmUnmapIoSpace ((PVOID)gCc, 0x2000);
  if (gTm) MmUnmapIoSpace ((PVOID)gTm, 0x1000);
}

static VOID G30Unload (PDRIVER_OBJECT Drv)
{
  UNREFERENCED_PARAMETER (Drv);
  KeSetEvent (&gStop, 0, FALSE);
  KeWaitForSingleObject (gThread, Executive, KernelMode, FALSE, NULL);
  ObDereferenceObject (gThread);
  Park ();
  IoUnregisterShutdownNotification (gDev);
  IoDeleteSymbolicLink (&gLink);
  IoDeleteDevice (gDev);
  Unmap ();
}

NTSTATUS DriverEntry (PDRIVER_OBJECT Drv, PUNICODE_STRING Path)
{
  static const GUID  cls = { 0x8f0c5d1e, 0x3b52, 0x4c1a, { 0x9d, 0x37, 0x61, 0x0a, 0x47, 0x33, 0x30, 0x01 } };
  UNICODE_STRING     name = RTL_CONSTANT_STRING (L"\\Device\\G30Gpu"), sddl = RTL_CONSTANT_STRING (L"D:P(A;;GA;;;SY)(A;;GA;;;BA)(A;;GRGW;;;IU)");
  volatile UCHAR     *fuse, *srot;
  HANDLE             h = NULL;
  NTSTATUS           st;
  ULONG              ctrl;

  UNREFERENCED_PARAMETER (Path);
  if (!OurFirmware ()) return STATUS_NOT_SUPPORTED;
  fuse = MapIo (FUSE_PA, 0x1000);
  if (fuse == NULL) return STATUS_INSUFFICIENT_RESOURCES;
  gBin = (READ_REGISTER_ULONG ((volatile ULONG *)(fuse + 4)) >> 21) & 0xFF;
  MmUnmapIoSpace ((PVOID)fuse, 0x1000);
  gAllowed = ClkAllowed (gBin);
  srot = MapIo (SROT_PA, 0x1000);
  if (srot == NULL) return STATUS_INSUFFICIENT_RESOURCES;
  ctrl = READ_REGISTER_ULONG ((volatile ULONG *)(srot + 4));
  MmUnmapIoSpace ((PVOID)srot, 0x1000);
  if (!(ctrl & 1)) return STATUS_DEVICE_NOT_READY;
  gCc = MapIo (GPUCC_PA, 0x2000);
  gTm = MapIo (TSENS_PA, 0x1000);
  if (gCc == NULL || gTm == NULL) { Unmap (); return STATUS_INSUFFICIENT_RESOURCES; }
  if ((CRD (RCG_CFG) & CFG_MASK) != CFG_PARK) { Unmap (); return STATUS_DEVICE_CONFIGURATION_ERROR; }

  ExInitializeFastMutex (&gLock);
  KeInitializeEvent (&gStop, NotificationEvent, FALSE);
  st = IoCreateDeviceSecure (Drv, 0, &name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &sddl, &cls, &gDev);
  if (!NT_SUCCESS (st)) { Unmap (); return st; }
  Drv->MajorFunction[IRP_MJ_CREATE] = Drv->MajorFunction[IRP_MJ_CLOSE] = G30Open;
  Drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = G30Control;
  Drv->MajorFunction[IRP_MJ_SHUTDOWN] = G30Shutdown;
  Drv->DriverUnload = G30Unload;
  st = IoCreateSymbolicLink (&gLink, &name);
  if (!NT_SUCCESS (st)) { IoDeleteDevice (gDev); Unmap (); return st; }
  st = IoRegisterShutdownNotification (gDev);
  if (NT_SUCCESS (st)) {
    st = PsCreateSystemThread (&h, THREAD_ALL_ACCESS, NULL, NULL, NULL, G30Thread, NULL);
    if (!NT_SUCCESS (st)) IoUnregisterShutdownNotification (gDev);
  }
  if (!NT_SUCCESS (st)) { IoDeleteSymbolicLink (&gLink); IoDeleteDevice (gDev); Unmap (); return st; }
  ObReferenceObjectByHandle (h, SYNCHRONIZE, *PsThreadType, KernelMode, (PVOID *)&gThread, NULL);
  ZwClose (h);
  gDev->Flags &= ~DO_DEVICE_INITIALIZING;
  return STATUS_SUCCESS;
}
