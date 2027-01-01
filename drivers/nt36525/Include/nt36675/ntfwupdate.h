#pragma once

#include <wdm.h>
#include <wdf.h>
#include <controller.h>

/*
* Rob Green, a member of the NTDEV list, provides the
* following set of macros that'll keep you from having
* to scratch your head and count zeros ever again.
* Using these defintions, all you'll have to do is write:
*
* interval.QuadPart = RELATIVE(SECONDS(5));
*/

#ifndef ABSOLUTE
#define ABSOLUTE(wait) (wait)
#endif

#ifndef RELATIVE
#define RELATIVE(wait) (-(wait))
#endif

#ifndef NANOSECONDS
#define NANOSECONDS(nanos) \
	(((signed __int64)(nanos)) / 100L)
#endif

#ifndef MICROSECONDS
#define MICROSECONDS(micros) \
	(((signed __int64)(micros)) * NANOSECONDS(1000L))
#endif

#ifndef MILLISECONDS
#define MILLISECONDS(milli) \
	(((signed __int64)(milli)) * MICROSECONDS(1000L))
#endif

#ifndef SECONDS
#define SECONDS(seconds) \
	(((signed __int64)(seconds)) * MILLISECONDS(1000L))
#endif

#define SPI_WRITE_MASK(a)	(a | 0x80)
#define SPI_READ_MASK(a)	(a & 0x7F)

#define ENG_RST_ADDR 0x7FFF80
#define SWRST_N8_ADDR 0x03F0FE		//novatek,swrst-n8-addr
#define SPI_RD_FAST_ADDR 0x03F310	//novatek,spi-rd-fast-addr

/* Global pages */
#define nt36675_PAGE_CHIP_INFO	0x3F004
#define nt36675_PAGE_CRC	    0x3F135

#define NVT_TRANSFER_LEN (16 * 1024)

#define NT36525_EVENT_BUF_ADDR      0x21C00
#define NT36525_BOOT_RDY_ADDR       0x3F10D
#define NT36525_G_ILM_CHECKSUM_ADDR 0x3F100
#define NT36525_G_DLM_CHECKSUM_ADDR 0x3F104
#define NT36525_ILM_LENGTH_ADDR     0x3F118
#define NT36525_R_ILM_CHECKSUM_ADDR 0x3F120
#define NT36525_ILM_DES_ADDR        0x3F128
#define NT36525_DLM_DES_ADDR        0x3F12C
#define NT36525_DLM_LENGTH_ADDR     0x3F130
#define NT36525_BLD_CRC_FLAG_ADDR   0x3F133
#define NT36525_BLD_CRC_EN_ADDR     0x3F30E
#define NVT_BUILD                   5
#define NVT_CHIP_VER_TRIM_ADDR      0x3F004
#define NVT_CHIP_VER_TRIM_OLD_ADDR  0x1F64E
#define NVT_RESET_STATE_INIT        0xA0
#define NVT_RESET_STATE_MAX         0xAF
#define NT36525_MAX_X               720
#define NT36525_MAX_Y               1600

#define FWBUFFER_SIZE 0x22000

enum nt36675_cmds {
    nt36675_CMD_ENTER_SLEEP = 0x11,
    nt36675_CMD_ENTER_WKUP_GESTURE = 0x13,
    nt36675_CMD_UNLOCK = 0x35,
    nt36675_CMD_BOOTLOADER_RESET = 0x69,
    nt36675_CMD_SW_RESET = 0xaa,
    nt36675_CMD_SET_PAGE = 0xff,
};

enum nt36675_spi_events {
    nt36675_EVT_REPORT = 0x00,
    nt36675_EVT_CRC = 0x35,
    nt36675_EVT_CHIPID = 0x7f,
    nt36675_EVT_HOST_CMD = 0x50,
    nt36675_EVT_HS_OR_SUBCMD = 0x51,   /* Handshake or subcommand byte */
    nt36675_EVT_RESET_COMPLETE = 0x60,
    nt36675_EVT_FWINFO = 0x78,
    nt36675_EVT_PROJECTID = 0x9a,
};

NTSTATUS
NVTLoadFirmwareFile(
    WDFDEVICE FxDevice,
    SPB_CONTEXT* SpbContext
);

int nt36675_bootloader_reset(IN SPB_CONTEXT* SpbContext);

int nt36675_eng_reset(IN SPB_CONTEXT* SpbContext);

int nt36675_set_page(IN SPB_CONTEXT* SpbContext, IN unsigned int pageaddr);

int nt36675_write_addr(IN SPB_CONTEXT* SpbContext, unsigned int addr, unsigned char data);
NTSTATUS nvt_read(IN SPB_CONTEXT* SpbContext, unsigned int addr, PUCHAR Data, ULONG Length);
VOID NvtDiag(WDFDEVICE FxDevice, PCWSTR Name, ULONG Value);
VOID NvtDiagBin(WDFDEVICE FxDevice, PCWSTR Name, PVOID Data, ULONG Length);
VOID NvtReadTrimId(WDFDEVICE FxDevice, SPB_CONTEXT* SpbContext);
extern volatile LONG gNvtReady;
