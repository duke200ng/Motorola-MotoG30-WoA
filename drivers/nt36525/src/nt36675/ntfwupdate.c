#include <nt36675\ntfwupdate.h>
#include <ntfwupdate.tmh>


PUCHAR fwbuf = NULL;
volatile LONG gNvtReady = 0;

#define NVT_MAX_PARTS 32
#define NVT_TABLE     0x30
#define NVT_ROW       0x10

typedef struct { unsigned int FileAddr, ChipAddr, Size, Crc; } NVT_PART;

int nt36675_set_page(IN SPB_CONTEXT* SpbContext, IN unsigned int pageaddr)
{
    unsigned char buf[2] = { 0 };

    buf[0] = (pageaddr >> 15) & 0xFF;
    buf[1] = (pageaddr >> 7) & 0xFF;

    return SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(nt36675_CMD_SET_PAGE), buf, 2);
}

int nt36675_write_addr(IN SPB_CONTEXT* SpbContext, unsigned int addr, unsigned char data)
{
    int ret;
    unsigned char buf[1];

    buf[0] = data;

    ret = nt36675_set_page(SpbContext, addr);
    if (ret)
        return ret;
    return SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(addr & 0x7F), buf, 1);
}

NTSTATUS nvt_read(IN SPB_CONTEXT* SpbContext, unsigned int addr, PUCHAR Data, ULONG Length)
{
    UCHAR tmp[256];
    ULONG off = addr & 0x7F;
    NTSTATUS status;

    if (off + Length > sizeof(tmp))
        return STATUS_INVALID_PARAMETER;

    status = nt36675_set_page(SpbContext, addr);
    if (!NT_SUCCESS(status))
        return status;

    status = SpbReadDataSynchronously(SpbContext, 0, tmp, off + Length, TRUE);
    if (!NT_SUCCESS(status))
        return status;

    RtlCopyMemory(Data, tmp + off, Length);
    return STATUS_SUCCESS;
}

static VOID NvtDelayMs(LONG ms)
{
    LARGE_INTEGER Interval;
    Interval.QuadPart = RELATIVE(MILLISECONDS(ms));
    KeDelayExecutionThread(KernelMode, FALSE, &Interval);
}

VOID NvtDiag(WDFDEVICE FxDevice, PCWSTR Name, ULONG Value)
{
    WDFKEY key = NULL;
    UNICODE_STRING name;

    if (FxDevice == NULL || KeGetCurrentIrql() != PASSIVE_LEVEL)
        return;
    if (!NT_SUCCESS(WdfDeviceOpenRegistryKey(FxDevice, PLUGPLAY_REGKEY_DEVICE,
            KEY_READ | KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    RtlInitUnicodeString(&name, Name);
    WdfRegistryAssignULong(key, &name, Value);
    WdfRegistryClose(key);
}

VOID NvtDiagBin(WDFDEVICE FxDevice, PCWSTR Name, PVOID Data, ULONG Length)
{
    WDFKEY key = NULL;
    UNICODE_STRING name;

    if (FxDevice == NULL || KeGetCurrentIrql() != PASSIVE_LEVEL)
        return;
    if (!NT_SUCCESS(WdfDeviceOpenRegistryKey(FxDevice, PLUGPLAY_REGKEY_DEVICE,
            KEY_READ | KEY_SET_VALUE, WDF_NO_OBJECT_ATTRIBUTES, &key)))
        return;
    RtlInitUnicodeString(&name, Name);
    WdfRegistryAssignValue(key, &name, REG_BINARY, Length, Data);
    WdfRegistryClose(key);
}

int nt36675_eng_reset(IN SPB_CONTEXT* SpbContext)
{
    int ret = nt36675_write_addr(SpbContext, ENG_RST_ADDR, 0x5A);
    NvtDelayMs(1);
    return ret;
}

int nt36675_bootloader_reset(IN SPB_CONTEXT* SpbContext)
{
    int ret;

    ret = nt36675_write_addr(SpbContext, SWRST_N8_ADDR, nt36675_CMD_BOOTLOADER_RESET);
    if (ret)
        return ret;

    /* MCU has to reboot from bootloader: this is the typical boot time */
    NvtDelayMs(5);

    return nt36675_write_addr(SpbContext, SPI_RD_FAST_ADDR, 0x00);
}

static unsigned int NvtGet32(const UCHAR* p)
{
    return p[0] | p[1] << 8 | p[2] << 16 | (unsigned int)p[3] << 24;
}

static BOOLEAN NvtReadTable(const UCHAR* File, ULONG Bytes, NVT_PART* Part, ULONG* Count)
{
    ULONG head, rows, overlays, i;

    if (Bytes < 0x100)
        return FALSE;
    head = NvtGet32(File);
    if (head > Bytes)
        return FALSE;
    rows = head > NVT_TABLE ? (head - NVT_TABLE + NVT_ROW - 1) / NVT_ROW : 0;
    overlays = (File[0x28] & 0x10) ? (File[0x28] & 0x0F) : 0;
    if (rows > NVT_MAX_PARTS - 2 - overlays)
        return FALSE;
    *Count = 2 + rows + overlays;

    for (i = 0; i < *Count; i++) {
        NVT_PART* p = &Part[i];

        if (i < 2) {
            const UCHAR* r = File + i * 12;
            p->FileAddr = NvtGet32(r); p->ChipAddr = NvtGet32(r + 4); p->Size = NvtGet32(r + 8);
            p->Crc = NvtGet32(File + 0x18 + i * 4);
        } else {
            BOOLEAN overlay = i >= 2 + rows;
            ULONG base = overlay ? Part[1].FileAddr : NVT_TABLE;
            ULONG row = (overlay ? i - 2 - rows : i - 2) * NVT_ROW;
            const UCHAR* r;

            if (base > Bytes || row + NVT_ROW > Bytes - base)
                return FALSE;
            r = File + base + row;
            p->ChipAddr = NvtGet32(r); p->Size = NvtGet32(r + 4); p->FileAddr = NvtGet32(r + 8); p->Crc = NvtGet32(r + 12);
        }
        if (p->Size && (p->FileAddr >= Bytes || p->Size >= Bytes - p->FileAddr))
            return FALSE;
    }
    return TRUE;
}

static NTSTATUS nvt_set_crc_bank(SPB_CONTEXT* SpbContext, unsigned int des, unsigned int lenaddr,
    unsigned int crcaddr, const NVT_PART* m)
{
    unsigned char b[4];
    NTSTATUS st = nt36675_set_page(SpbContext, des);

    if (!NT_SUCCESS(st))
        return st;
    b[0] = (unsigned char)m->ChipAddr; b[1] = (unsigned char)(m->ChipAddr >> 8); b[2] = (unsigned char)(m->ChipAddr >> 16);
    st = SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(des & 0x7F), b, 3);
    if (!NT_SUCCESS(st))
        return st;
    b[0] = (unsigned char)m->Size; b[1] = (unsigned char)(m->Size >> 8);
    st = SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(lenaddr & 0x7F), b, 2);
    if (!NT_SUCCESS(st))
        return st;
    b[0] = (unsigned char)m->Crc; b[1] = (unsigned char)(m->Crc >> 8); b[2] = (unsigned char)(m->Crc >> 16); b[3] = (unsigned char)(m->Crc >> 24);
    return SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(crcaddr & 0x7F), b, 4);
}

static NTSTATUS nvt_start_firmware(SPB_CONTEXT* SpbContext, const NVT_PART* map)
{
    unsigned char v = 0;
    NTSTATUS st;

    st = nvt_set_crc_bank(SpbContext, NT36525_ILM_DES_ADDR, NT36525_ILM_LENGTH_ADDR, NT36525_G_ILM_CHECKSUM_ADDR, &map[0]);
    if (NT_SUCCESS(st))
        st = nvt_set_crc_bank(SpbContext, NT36525_DLM_DES_ADDR, NT36525_DLM_LENGTH_ADDR, NT36525_G_DLM_CHECKSUM_ADDR, &map[1]);
    if (NT_SUCCESS(st))
        st = nvt_read(SpbContext, NT36525_BLD_CRC_EN_ADDR, &v, 1);
    if (NT_SUCCESS(st))
        st = nt36675_write_addr(SpbContext, NT36525_BLD_CRC_EN_ADDR, v | 0x80);

    if (NT_SUCCESS(st))
        st = nt36675_write_addr(SpbContext, NT36525_EVENT_BUF_ADDR | nt36675_EVT_RESET_COMPLETE, 0x00);
    if (NT_SUCCESS(st))
        st = nt36675_write_addr(SpbContext, NT36525_EVENT_BUF_ADDR | nt36675_EVT_HOST_CMD, 0xAE);
    if (NT_SUCCESS(st))
        st = nt36675_write_addr(SpbContext, NT36525_BOOT_RDY_ADDR, 1);
    NvtDelayMs(5);
    return st;
}

static NTSTATUS nvt_check_fw_reset_state(SPB_CONTEXT* SpbContext, PUCHAR LastState)
{
    UCHAR st = 0;
    int retry;

    for (retry = 0; retry < 10; retry++) {
        if (NT_SUCCESS(nvt_read(SpbContext, NT36525_EVENT_BUF_ADDR | nt36675_EVT_RESET_COMPLETE, &st, 1))) {
            *LastState = st;
            if (st >= NVT_RESET_STATE_INIT && st <= NVT_RESET_STATE_MAX)
                return STATUS_SUCCESS;
        }
        NvtDelayMs(10);
    }
    return STATUS_IO_TIMEOUT;
}

static NTSTATUS nvt_write_sram(SPB_CONTEXT* SpbContext, const UCHAR* src, unsigned int SRAM_addr, unsigned int size)
{
    NTSTATUS status;
    unsigned int len;

    while (size) {
        len = min(size, NVT_TRANSFER_LEN);

        status = nt36675_set_page(SpbContext, SRAM_addr);
        if (!NT_SUCCESS(status))
            return status;

        RtlCopyMemory(fwbuf, src, len);
        status = SpbWriteDataSynchronously(SpbContext, SPI_WRITE_MASK(SRAM_addr & 0x7F), fwbuf, len);
        if (!NT_SUCCESS(status))
            return status;

        SRAM_addr += len;
        src += len;
        size -= len;
    }
    return STATUS_SUCCESS;
}

VOID NvtReadTrimId(WDFDEVICE FxDevice, SPB_CONTEXT* SpbContext)
{
    UCHAR id[6];

    nt36675_eng_reset(SpbContext);
    nt36675_bootloader_reset(SpbContext);

    RtlZeroMemory(id, sizeof(id));
    nvt_read(SpbContext, NVT_CHIP_VER_TRIM_ADDR, id, sizeof(id));
    NvtDiagBin(FxDevice, L"NvtTrim3F004", id, sizeof(id));

    RtlZeroMemory(id, sizeof(id));
    nvt_read(SpbContext, NVT_CHIP_VER_TRIM_OLD_ADDR, id, sizeof(id));
    NvtDiagBin(FxDevice, L"NvtTrim1F64E", id, sizeof(id));
}

NTSTATUS
NVTLoadFirmwareFile(WDFDEVICE FxDevice, SPB_CONTEXT* SpbContext)
{
    static ULONG loadCount = 0;
    HANDLE handle;
    NTSTATUS ntstatus;
    IO_STATUS_BLOCK ioStatusBlock;
    LARGE_INTEGER byteOffset;
    UNICODE_STRING uniName;
    UNICODE_STRING ntFWPath = { 0 };
    OBJECT_ATTRIBUTES objAttr;
    WDFKEY hKey = NULL;
    UNICODE_STRING NVTFWFilePathKey;
    WDFSTRING NVTFWFilePath = NULL;
    PUCHAR buffer = NULL;
    ULONG fwsize = 0;
    NVT_PART part[NVT_MAX_PARTS];
    ULONG parts = 0, n;
    UCHAR rstate = 0, crc[8];
    ULONG step = 0;
    int retry;

    if (KeGetCurrentIrql() != PASSIVE_LEVEL)
        return STATUS_INVALID_DEVICE_STATE;

    InterlockedExchange(&gNvtReady, 0);
    NvtDiag(FxDevice, L"NvtLoadCount", ++loadCount);
    NvtDiag(FxDevice, L"NvtBuild", NVT_BUILD);

    RtlInitUnicodeString(&NVTFWFilePathKey, L"NVTFWImagePath");
    buffer = (PUCHAR)ExAllocatePoolZero(NonPagedPoolNx, FWBUFFER_SIZE, TOUCH_POOL_TAG);
    fwbuf = (PUCHAR)ExAllocatePoolZero(NonPagedPoolNx, NVT_TRANSFER_LEN + 2, TOUCH_POOL_TAG);
    ntFWPath.MaximumLength = 256 * sizeof(WCHAR);
    ntFWPath.Buffer = (PWCH)ExAllocatePoolZero(NonPagedPoolNx, ntFWPath.MaximumLength, TOUCH_POOL_TAG);
    if (buffer == NULL || fwbuf == NULL || ntFWPath.Buffer == NULL) {
        ntstatus = STATUS_INSUFFICIENT_RESOURCES;
        goto done;
    }

    step = 1;
    ntstatus = WdfStringCreate(NULL, WDF_NO_OBJECT_ATTRIBUTES, &NVTFWFilePath);
    if (!NT_SUCCESS(ntstatus))
        goto done;
    ntstatus = WdfDeviceOpenRegistryKey(FxDevice, PLUGPLAY_REGKEY_DRIVER, GENERIC_READ,
        WDF_NO_OBJECT_ATTRIBUTES, &hKey);
    if (!NT_SUCCESS(ntstatus))
        goto done;
    ntstatus = WdfRegistryQueryString(hKey, &NVTFWFilePathKey, NVTFWFilePath);
    WdfRegistryClose(hKey);
    if (!NT_SUCCESS(ntstatus))
        goto done;
    WdfStringGetUnicodeString(NVTFWFilePath, &uniName);

    RtlAppendUnicodeToString(&ntFWPath, L"\\DosDevices\\");
    RtlAppendUnicodeStringToString(&ntFWPath, &uniName);
    InitializeObjectAttributes(&objAttr, &ntFWPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);

    step = 2;
    ntstatus = ZwCreateFile(&handle, GENERIC_READ, &objAttr, &ioStatusBlock, NULL,
        FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OPEN, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(ntstatus))
        goto done;
    byteOffset.QuadPart = 0;
    ntstatus = ZwReadFile(handle, NULL, NULL, NULL, &ioStatusBlock, buffer, FWBUFFER_SIZE, &byteOffset, NULL);
    ZwClose(handle);
    if (!NT_SUCCESS(ntstatus))
        goto done;
    fwsize = (ULONG)ioStatusBlock.Information;
    NvtDiag(FxDevice, L"NvtFwFileBytes", fwsize);

    step = 3;
    ntstatus = STATUS_INVALID_IMAGE_FORMAT;
    if (!NvtReadTable(buffer, fwsize, part, &parts))
        goto done;
    NvtDiag(FxDevice, L"NvtPartitions", parts);

    for (retry = 0; retry < 3; retry++) {
        NvtDiag(FxDevice, L"NvtTries", retry + 1);

        step = 4;
        ntstatus = nt36675_bootloader_reset(SpbContext);
        if (!NT_SUCCESS(ntstatus))
            continue;

        step = 5;
        for (n = 0; n < parts && NT_SUCCESS(ntstatus); n++) {
            if (part[n].Size)
                ntstatus = nvt_write_sram(SpbContext, buffer + part[n].FileAddr, part[n].ChipAddr, part[n].Size + 1);
        }
        if (!NT_SUCCESS(ntstatus))
            continue;

        step = 6;
        ntstatus = nvt_start_firmware(SpbContext, part);
        if (!NT_SUCCESS(ntstatus))
            continue;

        step = 7;
        ntstatus = nvt_check_fw_reset_state(SpbContext, &rstate);
        NvtDiag(FxDevice, L"NvtResetState", rstate);

        crc[0] = 0;
        nvt_read(SpbContext, NT36525_BLD_CRC_FLAG_ADDR, crc, 1);
        NvtDiag(FxDevice, L"NvtCrcFlag", crc[0]);
        RtlZeroMemory(crc, sizeof(crc));
        nvt_read(SpbContext, NT36525_R_ILM_CHECKSUM_ADDR, crc, sizeof(crc));
        NvtDiagBin(FxDevice, L"NvtCrcRead", crc, sizeof(crc));
        if (!NT_SUCCESS(ntstatus))
            continue;

        step = 9;
        break;
    }

    if (NT_SUCCESS(ntstatus)) {
        UCHAR fwinfo[17] = { 0 };
        if (NT_SUCCESS(nvt_read(SpbContext, NT36525_EVENT_BUF_ADDR | nt36675_EVT_FWINFO, fwinfo, sizeof(fwinfo))))
            NvtDiagBin(FxDevice, L"NvtFwInfo", fwinfo, sizeof(fwinfo));

        nt36675_set_page(SpbContext, NT36525_EVENT_BUF_ADDR);
        InterlockedExchange(&gNvtReady, 1);
    }

done:
    NvtDiag(FxDevice, L"NvtLoadStep", step);
    NvtDiag(FxDevice, L"NvtLoadStatus", (ULONG)ntstatus);
    Trace(TRACE_LEVEL_INFORMATION, TRACE_INTERRUPT, "NVT load step %d status 0x%08lX", step, ntstatus);

    if (NVTFWFilePath)
        WdfObjectDelete(NVTFWFilePath);
    if (buffer)
        ExFreePoolWithTag(buffer, TOUCH_POOL_TAG);
    if (fwbuf) {
        ExFreePoolWithTag(fwbuf, TOUCH_POOL_TAG);
        fwbuf = NULL;
    }
    if (ntFWPath.Buffer)
        ExFreePoolWithTag(ntFWPath.Buffer, TOUCH_POOL_TAG);

    return ntstatus;
}
