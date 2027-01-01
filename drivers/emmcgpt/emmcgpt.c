#include <wdm.h>
#include <ntdddisk.h>
#include <ntddstor.h>

#ifndef InterlockedExchange
#define InterlockedExchange _InterlockedExchange
#endif
#ifndef InterlockedIncrement
#define InterlockedIncrement _InterlockedIncrement
#endif
#ifndef MdlMappingNoExecute
#define MdlMappingNoExecute 0x40000000
#endif

#define TAG             'tpGe'

#ifndef STATUS_MEDIA_WRITE_PROTECTED
#define STATUS_MEDIA_WRITE_PROTECTED ((NTSTATUS)0xC00000A2L)
#endif

enum { PROBE_PENDING = 0, PROBE_NOT_TARGET = 1, PROBE_TARGET = 2 };

typedef struct _DEVEXT {
    PDEVICE_OBJECT Self;
    PDEVICE_OBJECT Lower;
    PDEVICE_OBJECT Pdo;
    IO_REMOVE_LOCK RemoveLock;
    volatile LONG  Probe;
    ULONGLONG      AllowStart;
    ULONGLONG      AllowEnd;
    ULONGLONG      PrimaryOff;
    ULONGLONG      BackupOff;
    volatile LONG  Blocked;
    PUCHAR         Primary;
    PUCHAR         Backup;
} DEVEXT, *PDEVEXT;

static ULONG g_HideOthers = 0;
static UNICODE_STRING g_RegPath;

DRIVER_INITIALIZE DriverEntry;

#include "gptpatch.h"

static NTSTATUS SyncRead(PDEVICE_OBJECT dev, PVOID buf, ULONG len, ULONGLONG off)
{
    KEVENT ev; IO_STATUS_BLOCK iosb; LARGE_INTEGER o; PIRP irp; NTSTATUS st;
    o.QuadPart = (LONGLONG)off;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildSynchronousFsdRequest(IRP_MJ_READ, dev, buf, len, &o, &ev, &iosb);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    st = IoCallDriver(dev, irp);
    if (st == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); st = iosb.Status; }
    if (NT_SUCCESS(st) && iosb.Information != len) st = STATUS_UNSUCCESSFUL;
    return st;
}

static NTSTATUS SyncIoctl(PDEVICE_OBJECT dev, ULONG code, PVOID out, ULONG outLen)
{
    KEVENT ev; IO_STATUS_BLOCK iosb; PIRP irp; NTSTATUS st;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    irp = IoBuildDeviceIoControlRequest(code, dev, NULL, 0, out, outLen, FALSE, &ev, &iosb);
    if (!irp) return STATUS_INSUFFICIENT_RESOURCES;
    st = IoCallDriver(dev, irp);
    if (st == STATUS_PENDING) { KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL); st = iosb.Status; }
    return st;
}

static void SaveProbeResult(PDEVEXT x)
{
    OBJECT_ATTRIBUTES oa; HANDLE key; UNICODE_STRING path, name; NTSTATUS st;
    WCHAR buf[300];
    ULONGLONG v[4];
    RtlInitEmptyUnicodeString(&path, buf, sizeof(buf));
    if (!NT_SUCCESS(RtlAppendUnicodeStringToString(&path, &g_RegPath))) return;
    if (!NT_SUCCESS(RtlAppendUnicodeToString(&path, L"\\Parameters"))) return;
    InitializeObjectAttributes(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    st = ZwCreateKey(&key, KEY_SET_VALUE, &oa, 0, NULL, REG_OPTION_NON_VOLATILE, NULL);
    if (!NT_SUCCESS(st)) return;
    v[0] = x->AllowStart / SECTOR; v[1] = x->AllowEnd / SECTOR - 1; v[2] = x->BackupOff / SECTOR; v[3] = g_HideOthers;
    RtlInitUnicodeString(&name, L"TargetUserdataLbaStartEndBackupHide");
    ZwSetValueKey(key, &name, 0, REG_BINARY, v, sizeof(v));
    ZwClose(key);
}

static void ProbeDisk(PDEVEXT x)
{
    DISK_GEOMETRY geo; GET_LENGTH_INFORMATION len;
    PUCHAR p = NULL, b = NULL;
    ULONGLONG last, start, end;
    NTSTATUS st;

    st = SyncIoctl(x->Lower, IOCTL_DISK_GET_DRIVE_GEOMETRY, &geo, sizeof(geo));
    if (!NT_SUCCESS(st) || geo.BytesPerSector != SECTOR) goto not_target;
    st = SyncIoctl(x->Lower, IOCTL_DISK_GET_LENGTH_INFO, &len, sizeof(len));
    if (!NT_SUCCESS(st) || len.Length.QuadPart < (LONGLONG)(SECTOR * 1024)) goto not_target;
    last = (ULONGLONG)len.Length.QuadPart / SECTOR - 1;

    p = ExAllocatePoolWithTag(NonPagedPoolNx, (SIZE_T)GPT_BYTES, TAG);
    b = ExAllocatePoolWithTag(NonPagedPoolNx, (SIZE_T)GPT_BYTES, TAG);
    if (!p || !b) goto not_target;
    if (!NT_SUCCESS(SyncRead(x->Lower, p, (ULONG)GPT_BYTES, SECTOR))) goto not_target;

    x->BackupOff = (last - (GPT_SECTORS - 1)) * SECTOR;
    if (!NT_SUCCESS(SyncRead(x->Lower, b, (ULONG)GPT_BYTES, x->BackupOff))) goto not_target;
    if (!BuildImages(p, b, last, g_HideOthers, &start, &end)) goto not_target;

    x->Primary = p; x->Backup = b;
    x->PrimaryOff = SECTOR;
    x->AllowStart = start * SECTOR;
    x->AllowEnd = (end + 1) * SECTOR;
    InterlockedExchange(&x->Probe, PROBE_TARGET);
    SaveProbeResult(x);
    DbgPrint("emmcgpt: target disk, userdata LBA %llu-%llu, hide=%lu\n", start, end, g_HideOthers);
    return;

not_target:
    if (p) ExFreePoolWithTag(p, TAG);
    if (b) ExFreePoolWithTag(b, TAG);
    InterlockedExchange(&x->Probe, PROBE_NOT_TARGET);
}

static NTSTATUS PassDown(PDEVEXT x, PIRP irp)
{
    NTSTATUS st;
    IoSkipCurrentIrpStackLocation(irp);
    st = IoCallDriver(x->Lower, irp);
    IoReleaseRemoveLock(&x->RemoveLock, irp);
    return st;
}

static NTSTATUS Refuse(PDEVEXT x, PIRP irp)
{
    InterlockedIncrement(&x->Blocked);
    irp->IoStatus.Status = STATUS_MEDIA_WRITE_PROTECTED;
    irp->IoStatus.Information = 0;
    IoCompleteRequest(irp, IO_NO_INCREMENT);
    IoReleaseRemoveLock(&x->RemoveLock, irp);
    return STATUS_MEDIA_WRITE_PROTECTED;
}

static BOOLEAN InsideUserdata(PDEVEXT x, ULONGLONG off, ULONGLONG len)
{
    if (len == 0) return TRUE;
    if (off + len < off) return FALSE;
    return off >= x->AllowStart && off + len <= x->AllowEnd;
}

static void PatchRange(PUCHAR dst, ULONGLONG off, ULONGLONG len, const UCHAR *img, ULONGLONG imgOff)
{
    ULONGLONG lo = off > imgOff ? off : imgOff;
    ULONGLONG hi = (off + len) < (imgOff + GPT_BYTES) ? (off + len) : (imgOff + GPT_BYTES);
    if (lo < hi) RtlCopyMemory(dst + (lo - off), img + (lo - imgOff), (SIZE_T)(hi - lo));
}

static BOOLEAN Overlaps(ULONGLONG off, ULONGLONG len, ULONGLONG a, ULONGLONG alen)
{
    return off < a + alen && a < off + len;
}

static NTSTATUS ReadDone(PDEVICE_OBJECT dev, PIRP irp, PVOID ctx)
{
    PDEVEXT x = (PDEVEXT)ctx;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    UNREFERENCED_PARAMETER(dev);
    if (irp->PendingReturned) IoMarkIrpPending(irp);
    if (NT_SUCCESS(irp->IoStatus.Status) && irp->IoStatus.Information) {
        ULONGLONG off = (ULONGLONG)s->Parameters.Read.ByteOffset.QuadPart;
        ULONGLONG len = irp->IoStatus.Information;
        PUCHAR va = NULL;
        if (irp->MdlAddress)
            va = MmGetSystemAddressForMdlSafe(irp->MdlAddress, NormalPagePriority | MdlMappingNoExecute);
        else
            va = irp->AssociatedIrp.SystemBuffer ? irp->AssociatedIrp.SystemBuffer : irp->UserBuffer;
        if (va) {
            PatchRange(va, off, len, x->Primary, x->PrimaryOff);
            PatchRange(va, off, len, x->Backup, x->BackupOff);
        } else {
            irp->IoStatus.Status = STATUS_INSUFFICIENT_RESOURCES;
            irp->IoStatus.Information = 0;
        }
    }
    IoReleaseRemoveLock(&x->RemoveLock, irp);
    return STATUS_CONTINUE_COMPLETION;
}

static NTSTATUS DispatchRead(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    ULONGLONG off, len;
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }
    if (x->Probe != PROBE_TARGET) return PassDown(x, irp);
    off = (ULONGLONG)s->Parameters.Read.ByteOffset.QuadPart;
    len = s->Parameters.Read.Length;
    if (!Overlaps(off, len, x->PrimaryOff, GPT_BYTES) && !Overlaps(off, len, x->BackupOff, GPT_BYTES))
        return PassDown(x, irp);
    IoCopyCurrentIrpStackLocationToNext(irp);
    IoSetCompletionRoutine(irp, ReadDone, x, TRUE, TRUE, TRUE);
    return IoCallDriver(x->Lower, irp);
}

static NTSTATUS DispatchWrite(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }
    if (x->Probe == PROBE_TARGET &&
        !InsideUserdata(x, (ULONGLONG)s->Parameters.Write.ByteOffset.QuadPart, s->Parameters.Write.Length))
        return Refuse(x, irp);
    return PassDown(x, irp);
}

#define DEVTYPE(c)  ((c) >> 16)
#define FUNC(c)     (((c) >> 2) & 0xFFF)
#define DT_DISK     0x07
#define DT_SCSI     0x04
#define DT_STORAGE  0x2D

typedef struct { ULONG Size; ULONG Action; ULONG Flags; ULONG ParameterBlockOffset; ULONG ParameterBlockLength;
                 ULONG DataSetRangesOffset; ULONG DataSetRangesLength; } DSM_HDR;
typedef struct { LONGLONG StartingOffset; ULONGLONG LengthInBytes; } DSM_RANGE;

static BOOLEAN IoctlWrites(PDEVEXT x, PIRP irp, ULONG code)
{
    ULONG f = FUNC(code), t = DEVTYPE(code);
    if (t == DT_DISK) {
        switch (f) {
        case 0x002:      case 0x004:
        case 0x006:           case 0x007:
        case 0x00b:        case 0x013:
        case 0x015:     case 0x016:
        case 0x019:               case 0x029:
        case 0x034:          case 0x040:
        case 0x7a1:  case 0x7a2:
            return TRUE;
        }
        return FALSE;
    }
    if (t == DT_SCSI) {
        switch (f) {
        case 0x403:  case 0x404:
        case 0x406:       case 0x407:
            return FALSE;
        }
        return TRUE;
    }
    if (t == DT_STORAGE) {
        switch (f) {
        case 0x0590:   case 0x0701:
        case 0x0702:    case 0x04f0:
            return TRUE;
        case 0x0501: {
            PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
            ULONG inLen = s->Parameters.DeviceIoControl.InputBufferLength, i, n;
            DSM_HDR *h = irp->AssociatedIrp.SystemBuffer;
            if (!h || inLen < sizeof(DSM_HDR)) return FALSE;
            if (h->Action != 1  && h->Action != 0x80000001u) return FALSE;
            if (h->Flags & 1 ) return TRUE;
            if (h->DataSetRangesOffset > inLen || h->DataSetRangesLength > inLen - h->DataSetRangesOffset) return TRUE;
            n = h->DataSetRangesLength / sizeof(DSM_RANGE);
            for (i = 0; i < n; i++) {
                DSM_RANGE *r = (DSM_RANGE *)((PUCHAR)h + h->DataSetRangesOffset) + i;
                if (r->StartingOffset < 0 || !InsideUserdata(x, (ULONGLONG)r->StartingOffset, r->LengthInBytes)) return TRUE;
            }
            return FALSE;
        }
        }
    }
    return FALSE;
}

static NTSTATUS DispatchIoctl(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }
    if (x->Probe == PROBE_TARGET && IoctlWrites(x, irp, s->Parameters.DeviceIoControl.IoControlCode))
        return Refuse(x, irp);
    return PassDown(x, irp);
}

static NTSTATUS DispatchScsi(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }
    if (x->Probe == PROBE_TARGET) {
        PUCHAR srb = (PUCHAR)s->Parameters.Others.Argument1;
        ULONG flags = 0;
        if (srb) {
            if (Rd32(srb + 8) == 0x53524258u ) flags = Rd32(srb + 24);
            else flags = Rd32(srb + 12);
        }
        if (flags & 0x80 ) return Refuse(x, irp);
    }
    return PassDown(x, irp);
}

static NTSTATUS SignalDone(PDEVICE_OBJECT dev, PIRP irp, PVOID ctx)
{
    UNREFERENCED_PARAMETER(dev); UNREFERENCED_PARAMETER(irp);
    KeSetEvent((PKEVENT)ctx, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static NTSTATUS UsageDone(PDEVICE_OBJECT dev, PIRP irp, PVOID ctx)
{
    PDEVEXT x = (PDEVEXT)ctx;
    if (irp->PendingReturned) IoMarkIrpPending(irp);
    if (!(x->Lower->Flags & DO_POWER_PAGABLE)) dev->Flags &= ~DO_POWER_PAGABLE;
    IoReleaseRemoveLock(&x->RemoveLock, irp);
    return STATUS_CONTINUE_COMPLETION;
}

static NTSTATUS DispatchPnp(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    PIO_STACK_LOCATION s = IoGetCurrentIrpStackLocation(irp);
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }

    switch (s->MinorFunction) {
    case IRP_MN_START_DEVICE: {
        KEVENT ev;
        KeInitializeEvent(&ev, NotificationEvent, FALSE);
        IoCopyCurrentIrpStackLocationToNext(irp);
        IoSetCompletionRoutine(irp, SignalDone, &ev, TRUE, TRUE, TRUE);
        st = IoCallDriver(x->Lower, irp);
        if (st == STATUS_PENDING) KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL);
        st = irp->IoStatus.Status;
        if (NT_SUCCESS(st)) {
            if (x->Lower->Characteristics & FILE_REMOVABLE_MEDIA) dev->Characteristics |= FILE_REMOVABLE_MEDIA;
            if (x->Probe == PROBE_PENDING) ProbeDisk(x);
        }
        IoCompleteRequest(irp, IO_NO_INCREMENT);
        IoReleaseRemoveLock(&x->RemoveLock, irp);
        return st;
    }
    case IRP_MN_REMOVE_DEVICE:
        IoSkipCurrentIrpStackLocation(irp);
        st = IoCallDriver(x->Lower, irp);
        IoReleaseRemoveLockAndWait(&x->RemoveLock, irp);
        IoDetachDevice(x->Lower);
        if (x->Primary) ExFreePoolWithTag(x->Primary, TAG);
        if (x->Backup) ExFreePoolWithTag(x->Backup, TAG);
        IoDeleteDevice(dev);
        return st;
    case IRP_MN_DEVICE_USAGE_NOTIFICATION:
        if (!dev->AttachedDevice || (dev->AttachedDevice->Flags & DO_POWER_PAGABLE))
            dev->Flags |= DO_POWER_PAGABLE;
        IoCopyCurrentIrpStackLocationToNext(irp);
        IoSetCompletionRoutine(irp, UsageDone, x, TRUE, TRUE, TRUE);
        return IoCallDriver(x->Lower, irp);
    default:
        return PassDown(x, irp);
    }
}

static NTSTATUS DispatchPower(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) {
        PoStartNextPowerIrp(irp);
        irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st;
    }
    PoStartNextPowerIrp(irp);
    IoSkipCurrentIrpStackLocation(irp);
    st = PoCallDriver(x->Lower, irp);
    IoReleaseRemoveLock(&x->RemoveLock, irp);
    return st;
}

static NTSTATUS DispatchPass(PDEVICE_OBJECT dev, PIRP irp)
{
    PDEVEXT x = dev->DeviceExtension;
    NTSTATUS st = IoAcquireRemoveLock(&x->RemoveLock, irp);
    if (!NT_SUCCESS(st)) { irp->IoStatus.Status = st; IoCompleteRequest(irp, IO_NO_INCREMENT); return st; }
    return PassDown(x, irp);
}

static NTSTATUS AddDevice(PDRIVER_OBJECT drv, PDEVICE_OBJECT pdo)
{
    PDEVICE_OBJECT dev, lower;
    PDEVEXT x;
    NTSTATUS st = IoCreateDevice(drv, sizeof(DEVEXT), NULL, FILE_DEVICE_DISK, FILE_DEVICE_SECURE_OPEN, FALSE, &dev);
    if (!NT_SUCCESS(st)) return st;
    x = dev->DeviceExtension;
    RtlZeroMemory(x, sizeof(*x));
    lower = IoAttachDeviceToDeviceStack(dev, pdo);
    if (!lower) { IoDeleteDevice(dev); return STATUS_NO_SUCH_DEVICE; }
    x->Self = dev; x->Lower = lower; x->Pdo = pdo;
    IoInitializeRemoveLock(&x->RemoveLock, TAG, 0, 0);
    dev->DeviceType = lower->DeviceType;
    dev->Characteristics = lower->Characteristics;
    dev->Flags |= lower->Flags & (DO_DIRECT_IO | DO_BUFFERED_IO | DO_POWER_PAGABLE);
    dev->AlignmentRequirement = lower->AlignmentRequirement;
    dev->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

static void Unload(PDRIVER_OBJECT drv)
{
    UNREFERENCED_PARAMETER(drv);
    if (g_RegPath.Buffer) ExFreePoolWithTag(g_RegPath.Buffer, TAG);
}

static void ReadSettings(PUNICODE_STRING reg)
{
    OBJECT_ATTRIBUTES oa; HANDLE key; UNICODE_STRING path, name; WCHAR buf[300];
    UCHAR info[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 8]; ULONG got;
    RtlInitEmptyUnicodeString(&path, buf, sizeof(buf));
    if (!NT_SUCCESS(RtlAppendUnicodeStringToString(&path, reg))) return;
    if (!NT_SUCCESS(RtlAppendUnicodeToString(&path, L"\\Parameters"))) return;
    InitializeObjectAttributes(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE, NULL, NULL);
    if (!NT_SUCCESS(ZwOpenKey(&key, KEY_QUERY_VALUE, &oa))) return;
    RtlInitUnicodeString(&name, L"HideOthers");
    if (NT_SUCCESS(ZwQueryValueKey(key, &name, KeyValuePartialInformation, info, sizeof(info), &got))) {
        PKEY_VALUE_PARTIAL_INFORMATION v = (PKEY_VALUE_PARTIAL_INFORMATION)info;
        if (v->Type == REG_DWORD && v->DataLength == 4) g_HideOthers = *(ULONG *)v->Data ? 1 : 0;
    }
    ZwClose(key);
}

NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg)
{
    ULONG i;
    g_RegPath.Length = 0;
    g_RegPath.MaximumLength = reg->Length + sizeof(WCHAR);
    g_RegPath.Buffer = ExAllocatePoolWithTag(PagedPool, g_RegPath.MaximumLength, TAG);
    if (g_RegPath.Buffer) RtlCopyUnicodeString(&g_RegPath, reg);
    ReadSettings(reg);
    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++) drv->MajorFunction[i] = DispatchPass;
    drv->MajorFunction[IRP_MJ_READ] = DispatchRead;
    drv->MajorFunction[IRP_MJ_WRITE] = DispatchWrite;
    drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchIoctl;
    drv->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = DispatchScsi;
    drv->MajorFunction[IRP_MJ_PNP] = DispatchPnp;
    drv->MajorFunction[IRP_MJ_POWER] = DispatchPower;
    drv->DriverExtension->AddDevice = AddDevice;
    drv->DriverUnload = Unload;
    return STATUS_SUCCESS;
}
