#include <ntddk.h>
typedef UCHAR u8; typedef USHORT u16; typedef ULONG u32;
static PUCHAR gSe, gGcc, gVote, gPin[3];
static HANDLE gKey;
#define GINLINE       static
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
#define STEP(n)       Step (n)
static VOID Put (PCWSTR Name, ULONG Type, PVOID Data, ULONG Len)
{
  UNICODE_STRING n;
  RtlInitUnicodeString (&n, Name);
  ZwSetValueKey (gKey, &n, 0, Type, Data, Len);
}
static VOID Step (ULONG N) { Put (L"Step", REG_DWORD, &N, sizeof (N)); ZwFlushKey (gKey); }
#include "ampcheck.h"

NTSYSAPI NTSTATUS NTAPI ZwQuerySystemInformation (ULONG Class, PVOID Info, ULONG Length, PULONG Needed);
DRIVER_INITIALIZE DriverEntry;
static DRIVER_UNLOAD AmpUnload;
static VOID AmpUnload (PDRIVER_OBJECT Drv) { UNREFERENCED_PARAMETER (Drv); }

static BOOLEAN OurFirmware (void)
{
  struct { ULONG Provider, Action, Id, Length; } hdr = { 0x41435049, 1, 0x54445344, 0 }, *q;
  ULONG   need = 0, size, i;
  BOOLEAN ok = FALSE;
  ZwQuerySystemInformation (76, &hdr, sizeof (hdr), &need);
  size = need;
  if (size <= sizeof (hdr) || size > 0x200000) return FALSE;
  q = ExAllocatePool2 (POOL_FLAG_PAGED, size, 'A03G');
  if (q == NULL) return FALSE;
  *q = hdr; q->Length = size - sizeof (hdr);
  if (NT_SUCCESS (ZwQuerySystemInformation (76, q, size, &need)))
    for (i = sizeof (hdr); i + 8 <= size && !ok; i++) ok = (RtlCompareMemory ((PUCHAR)q + i, "CAPR0A88", 8) == 8);
  ExFreePoolWithTag (q, 'A03G');
  return ok;
}

static PUCHAR MapPage (ULONGLONG Pa)
{
  PHYSICAL_ADDRESS a;
  a.QuadPart = (LONGLONG)Pa;
  return MmMapIoSpaceEx (a, PAGE_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
}

NTSTATUS DriverEntry (PDRIVER_OBJECT Drv, PUNICODE_STRING Path)
{
  static const ULONGLONG pa[6] = { 0x04A84000, 0x0141F000, 0x01479000, 0x00504000, 0x00505000, 0x00561000 };
  PUCHAR           *va[6] = { &gSe, &gGcc, &gVote, &gPin[0], &gPin[1], &gPin[2] };
  UNICODE_STRING    sub = RTL_CONSTANT_STRING (L"Parameters");
  OBJECT_ATTRIBUTES oa;
  HANDLE            svc;
  AMPCHECK         *a;
  NTSTATUS          st;
  ULONG             i;

  if (!OurFirmware ()) return STATUS_NOT_SUPPORTED;
  InitializeObjectAttributes (&oa, Path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
  st = ZwOpenKey (&svc, KEY_READ | KEY_WRITE, &oa);
  if (!NT_SUCCESS (st)) return st;
  InitializeObjectAttributes (&oa, &sub, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, svc, NULL);
  st = ZwCreateKey (&gKey, KEY_READ | KEY_WRITE, &oa, 0, NULL, 0, NULL);
  ZwClose (svc);
  if (!NT_SUCCESS (st)) return st;
  a = ExAllocatePool2 (POOL_FLAG_NON_PAGED, sizeof (*a), 'A03G');
  st = (a != NULL) ? STATUS_SUCCESS : STATUS_INSUFFICIENT_RESOURCES;
  for (i = 0; i < 6; i++) if ((*va[i] = MapPage (pa[i])) == NULL) st = STATUS_INSUFFICIENT_RESOURCES;
  if (NT_SUCCESS (st)) {
    AmpCheck (a);
    Put (L"Report", REG_BINARY, a, sizeof (*a));
    ZwFlushKey (gKey);
  }
  for (i = 0; i < 6; i++) if (*va[i] != NULL) MmUnmapIoSpace (*va[i], PAGE_SIZE);
  if (a != NULL) ExFreePoolWithTag (a, 'A03G');
  ZwClose (gKey);
  Drv->DriverUnload = AmpUnload;
  return st;
}
