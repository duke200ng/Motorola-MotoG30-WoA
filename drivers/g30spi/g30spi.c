#include <ntddk.h>
#include <wdf.h>
#include <ntstrsafe.h>
#include <spb.h>
#include <spbcx.h>

typedef UCHAR u8;
typedef ULONG u32;
#define GINLINE            static
#define GRD(c, o)          READ_REGISTER_ULONG ((volatile ULONG *)((PUCHAR)(c) + (o)))
#define GWR(c, o, v)       WRITE_REGISTER_ULONG ((volatile ULONG *)((PUCHAR)(c) + (o)), (v))
#define GDELAY(us)         KeStallExecutionProcessor (us)
#include "geni_spi.h"

#define SE2_BASE           0x04A88000ULL
#define GCC_QUP_PAGE       0x0141F000ULL
#define GCC_VOTE_PAGE      0x01479000ULL
#define GCC_VOTE           0x00C
#define VOTE_BITS          ((1u << 6) | (1u << 7) | (1u << 8) | (1u << 9) | (1u << 12))
#define CBCR_M_AHB         0x004
#define CBCR_S_AHB         0x008
#define CBCR_CORE          0x00C
#define CBCR_CORE2X        0x014
#define CBCR_SE2           0x3A4
#define RCG_SE2_CFG        0x3AC
#define CLK_OFF            0x80000000u
#define TOUCH_CS           0
#define TOUCH_CPHA         0
#define TOUCH_DIV          3

typedef struct {
  WDFDEVICE    Device;
  WDFWORKITEM  Work;
  SPBREQUEST   Request;
  ULONG        Transfers;
  PUCHAR       Se, Gcc, Vote;
  SIZE_T       SeLen;
  GENI_SPI     Geni;
  ULONG        Errors;
} G30_CTX;
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME (G30_CTX, GetCtx)

DRIVER_INITIALIZE DriverEntry;
EVT_WDF_DRIVER_DEVICE_ADD G30DeviceAdd;
EVT_WDF_DEVICE_PREPARE_HARDWARE G30Prepare;
EVT_WDF_DEVICE_RELEASE_HARDWARE G30Release;
EVT_WDF_DEVICE_D0_ENTRY G30D0Entry;
EVT_WDF_WORKITEM G30Work;
EVT_SPB_TARGET_CONNECT G30Connect;
EVT_SPB_CONTROLLER_READ G30Read;
EVT_SPB_CONTROLLER_WRITE G30Write;
EVT_SPB_CONTROLLER_SEQUENCE G30Sequence;

static VOID Log (WDFDEVICE Device, PCWSTR Name, ULONG Value)
{
  WDFKEY key;
  UNICODE_STRING n;

  if (KeGetCurrentIrql () != PASSIVE_LEVEL) return;
  if (!NT_SUCCESS (WdfDeviceOpenRegistryKey (Device, PLUGPLAY_REGKEY_DEVICE, KEY_READ | KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key))) return;
  RtlInitUnicodeString (&n, Name);
  WdfRegistryAssignULong (key, &n, Value);
  WdfRegistryClose (key);
}

static ULONG ClocksOn (G30_CTX *c)
{
  static const ULONG cb[] = { CBCR_M_AHB, CBCR_S_AHB, CBCR_CORE, CBCR_CORE2X, CBCR_SE2 };
  ULONG v = GRD (c->Vote, GCC_VOTE), i, t, off = 0;

  if ((v & VOTE_BITS) != VOTE_BITS) GWR (c->Vote, GCC_VOTE, v | VOTE_BITS);
  for (i = 0; i < ARRAYSIZE (cb); i++) {
    for (t = 0; t < 2000 && (GRD (c->Gcc, cb[i]) & CLK_OFF) != 0; t++) KeStallExecutionProcessor (1);
    if ((GRD (c->Gcc, cb[i]) & CLK_OFF) != 0) off |= 1u << i;
  }
  if (((GRD (c->Gcc, RCG_SE2_CFG) >> 8) & 7) != 0) off |= 1u << 8;
  return off;
}

NTSTATUS G30Prepare (WDFDEVICE Device, WDFCMRESLIST Raw, WDFCMRESLIST Trans)
{
  G30_CTX *c = GetCtx (Device);
  PHYSICAL_ADDRESS pa;
  ULONG i;

  UNREFERENCED_PARAMETER (Raw);
  for (i = 0; i < WdfCmResourceListGetCount (Trans); i++) {
    PCM_PARTIAL_RESOURCE_DESCRIPTOR d = WdfCmResourceListGetDescriptor (Trans, i);
    if (d != NULL && d->Type == CmResourceTypeMemory && c->Se == NULL) {
      if (d->u.Memory.Start.QuadPart != (LONGLONG)SE2_BASE || d->u.Memory.Length < 0x1000) return STATUS_DEVICE_CONFIGURATION_ERROR;
      c->SeLen = d->u.Memory.Length;
      c->Se = MmMapIoSpaceEx (d->u.Memory.Start, c->SeLen, PAGE_READWRITE | PAGE_NOCACHE);
    }
  }
  pa.QuadPart = GCC_QUP_PAGE;  c->Gcc  = MmMapIoSpaceEx (pa, PAGE_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
  pa.QuadPart = GCC_VOTE_PAGE; c->Vote = MmMapIoSpaceEx (pa, PAGE_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
  if (c->Se == NULL || c->Gcc == NULL || c->Vote == NULL) return STATUS_INSUFFICIENT_RESOURCES;
  return STATUS_SUCCESS;
}

NTSTATUS G30Release (WDFDEVICE Device, WDFCMRESLIST Trans)
{
  G30_CTX *c = GetCtx (Device);

  UNREFERENCED_PARAMETER (Trans);
  if (c->Se   != NULL) MmUnmapIoSpace (c->Se, c->SeLen);
  if (c->Gcc  != NULL) MmUnmapIoSpace (c->Gcc, PAGE_SIZE);
  if (c->Vote != NULL) MmUnmapIoSpace (c->Vote, PAGE_SIZE);
  c->Se = c->Gcc = c->Vote = NULL;
  return STATUS_SUCCESS;
}

NTSTATUS G30D0Entry (WDFDEVICE Device, WDF_POWER_DEVICE_STATE Previous)
{
  G30_CTX *c = GetCtx (Device);
  ULONG off, e, l = 0xFF;

  UNREFERENCED_PARAMETER (Previous);
  Log (Device, L"G30Step", 1);
  off = ClocksOn (c);
  Log (Device, L"G30ClocksOff", off);
  if (off != 0) return STATUS_DEVICE_HARDWARE_ERROR;

  Log (Device, L"G30Step", 2);
  c->Geni.ctx = c->Se;
  e = GeniInit (&c->Geni, TOUCH_CS, TOUCH_CPHA, TOUCH_DIV);
  Log (Device, L"G30Firmware", c->Geni.fw);
  Log (Device, L"G30FifoOff", c->Geni.ifdis);
  Log (Device, L"G30Hw0", c->Geni.hw0);
  Log (Device, L"G30Hw1", c->Geni.hw1);
  Log (Device, L"G30Init", e);
  if (e != GE_OK) return STATUS_DEVICE_HARDWARE_ERROR;

  Log (Device, L"G30Step", 3);
  l = GeniLoopback (&c->Geni);
  Log (Device, L"G30Loopback", l);
  Log (Device, L"G30LastIrq", c->Geni.last_irq);
  if (l != GE_OK) return STATUS_DEVICE_HARDWARE_ERROR;
  {
    static const PCWSTR name[NVT_TRIES] = { L"G30Id00", L"G30Id01", L"G30Id30", L"G30Id31", L"G30Id10", L"G30Id20" };
    u32 ids[NVT_TRIES], i, found = NvtFind (&c->Geni, ids);
    for (i = 0; i < NVT_TRIES; i++) Log (Device, name[i], ids[i]);
    Log (Device, L"G30ChipId", found ? ids[found - 1] : ids[0]);
    Log (Device, L"G30Wiring", found ? NvtCandidate (found - 1) : 0xFF);
  }
  Log (Device, L"G30Step", 4);
  return STATUS_SUCCESS;
}

NTSTATUS G30Connect (WDFDEVICE Controller, SPBTARGET Target)
{
  UNREFERENCED_PARAMETER (Controller);
  UNREFERENCED_PARAMETER (Target);
  return STATUS_SUCCESS;
}

static VOID Queue (WDFDEVICE Controller, SPBREQUEST Request, ULONG Transfers)
{
  G30_CTX *c = GetCtx (Controller);
  c->Request = Request;
  c->Transfers = Transfers;
  WdfWorkItemEnqueue (c->Work);
}

VOID G30Read  (WDFDEVICE C, SPBTARGET T, SPBREQUEST R, size_t Length) { UNREFERENCED_PARAMETER (T); UNREFERENCED_PARAMETER (Length); Queue (C, R, 1); }
VOID G30Write (WDFDEVICE C, SPBTARGET T, SPBREQUEST R, size_t Length) { UNREFERENCED_PARAMETER (T); UNREFERENCED_PARAMETER (Length); Queue (C, R, 1); }
VOID G30Sequence (WDFDEVICE C, SPBTARGET T, SPBREQUEST R, ULONG Count) { UNREFERENCED_PARAMETER (T); Queue (C, R, Count); }

VOID G30Work (WDFWORKITEM Item)
{
  WDFDEVICE  dev = (WDFDEVICE)WdfWorkItemGetParentObject (Item);
  G30_CTX   *c = GetCtx (dev);
  SPBREQUEST req = c->Request;
  NTSTATUS   st = STATUS_SUCCESS;
  ULONG_PTR  total = 0;
  ULONG      i, e;

  for (i = 0; i < c->Transfers && NT_SUCCESS (st); i++) {
    SPB_TRANSFER_DESCRIPTOR d;
    PMDL   mdl = NULL;
    size_t left;

    SPB_TRANSFER_DESCRIPTOR_INIT (&d);
    SpbRequestGetTransferParameters (req, i, &d, &mdl);
    if (d.DelayInUs != 0 && d.DelayInUs <= 10000) KeStallExecutionProcessor (d.DelayInUs);
    if (d.Direction != SpbTransferDirectionFromDevice && d.Direction != SpbTransferDirectionToDevice) { st = STATUS_INVALID_PARAMETER; break; }
    for (left = d.TransferLength; left != 0 && NT_SUCCESS (st); mdl = mdl->Next) {
      PUCHAR p;
      ULONG  n, more;

      if (mdl == NULL) { st = STATUS_INVALID_PARAMETER; break; }
      n = MmGetMdlByteCount (mdl);
      if (n > left) n = (ULONG)left;
      if (n == 0) continue;
      p = MmGetSystemAddressForMdlSafe (mdl, NormalPagePriority | MdlMappingNoExecute);
      if (p == NULL) { st = STATUS_INSUFFICIENT_RESOURCES; break; }
      left -= n;
      more = (left != 0 || i + 1 < c->Transfers);
      e = (d.Direction == SpbTransferDirectionFromDevice) ? GeniXfer (&c->Geni, NULL, p, n, more) : GeniXfer (&c->Geni, p, NULL, n, more);
      if (e != GE_OK) {
        st = (e == GE_TIMEOUT) ? STATUS_IO_TIMEOUT : STATUS_IO_DEVICE_ERROR;
        if (++c->Errors <= 20) { Log (dev, L"G30Errors", c->Errors); Log (dev, L"G30LastError", e); Log (dev, L"G30LastIrq", c->Geni.last_irq); }
        break;
      }
      total += n;
    }
  }
  WdfRequestSetInformation ((WDFREQUEST)req, NT_SUCCESS (st) ? total : 0);
  SpbRequestComplete (req, st);
}

NTSTATUS G30DeviceAdd (WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
  WDF_PNPPOWER_EVENT_CALLBACKS pnp;
  WDF_OBJECT_ATTRIBUTES        a;
  SPB_CONTROLLER_CONFIG        cfg;
  WDF_WORKITEM_CONFIG          wc;
  WDFDEVICE                    dev;
  G30_CTX                     *c;
  NTSTATUS                     st;

  UNREFERENCED_PARAMETER (Driver);
  st = SpbDeviceInitConfig (Init);
  if (!NT_SUCCESS (st)) return st;

  WDF_PNPPOWER_EVENT_CALLBACKS_INIT (&pnp);
  pnp.EvtDevicePrepareHardware = G30Prepare;
  pnp.EvtDeviceReleaseHardware = G30Release;
  pnp.EvtDeviceD0Entry = G30D0Entry;
  WdfDeviceInitSetPnpPowerEventCallbacks (Init, &pnp);

  WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE (&a, G30_CTX);
  st = WdfDeviceCreate (&Init, &a, &dev);
  if (!NT_SUCCESS (st)) return st;
  c = GetCtx (dev);
  c->Device = dev;

  SPB_CONTROLLER_CONFIG_INIT (&cfg);
  cfg.ControllerDispatchType = WdfIoQueueDispatchSequential;
  cfg.EvtSpbTargetConnect = G30Connect;
  cfg.EvtSpbIoRead = G30Read;
  cfg.EvtSpbIoWrite = G30Write;
  cfg.EvtSpbIoSequence = G30Sequence;
  st = SpbDeviceInitialize (dev, &cfg);
  if (!NT_SUCCESS (st)) return st;

  WDF_WORKITEM_CONFIG_INIT (&wc, G30Work);
  wc.AutomaticSerialization = FALSE;
  WDF_OBJECT_ATTRIBUTES_INIT (&a);
  a.ParentObject = dev;
  return WdfWorkItemCreate (&wc, &a, &c->Work);
}

NTSTATUS DriverEntry (PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
  WDF_DRIVER_CONFIG cfg;
  WDF_DRIVER_CONFIG_INIT (&cfg, G30DeviceAdd);
  return WdfDriverCreate (DriverObject, RegistryPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
}
