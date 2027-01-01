#define GE_OK          0
#define GE_NO_FW       1
#define GE_FIFO_OFF    2
#define GE_BAD_FIFO    3
#define GE_TIMEOUT     4
#define GE_HW_ERR      5
#define GE_SHORT_RX    6
#define GE_LOOPBACK    7
#define G_FORCE_DEFAULT   0x020
#define G_OUTPUT_CTRL     0x024
#define G_CGC_CTRL        0x028
#define G_STATUS          0x040
#define G_SER_M_CLK_CFG   0x048
#define G_IF_DISABLE_RO   0x064
#define G_FW_REVISION_RO  0x068
#define G_CLK_SEL         0x07C
#define G_SPI_CPHA        0x224
#define G_SPI_LOOPBACK    0x22C
#define G_SPI_CPOL        0x230
#define G_SPI_DEMUX_INV   0x24C
#define G_SPI_DEMUX_SEL   0x250
#define G_BYTE_GRAN       0x254
#define G_DMA_MODE_EN     0x258
#define G_SPI_TRANS_CFG   0x25C
#define G_TX_PACK0        0x260
#define G_TX_PACK1        0x264
#define G_SPI_WORD_LEN    0x268
#define G_SPI_TX_LEN      0x26C
#define G_SPI_RX_LEN      0x270
#define G_SPI_PREPOST_DLY 0x274
#define G_SPI_DELAY_CNT   0x278
#define G_RX_PACK0        0x284
#define G_RX_PACK1        0x288
#define G_M_CMD0          0x600
#define G_M_CMD_CTRL      0x604
#define G_M_IRQ_STATUS    0x610
#define G_M_IRQ_EN        0x614
#define G_M_IRQ_CLEAR     0x618
#define G_S_IRQ_CLEAR     0x648
#define G_TX_FIFO         0x700
#define G_RX_FIFO         0x780
#define G_RX_FIFO_STATUS  0x804
#define G_TX_WM           0x80C
#define G_RX_WM           0x810
#define G_RX_RFR_WM       0x814
#define G_DMA_TX_IRQ_CLR  0xC44
#define G_DMA_RX_IRQ_CLR  0xD44
#define G_GSI_EVENT_EN    0xE18
#define G_IRQ_EN          0xE1C
#define G_HW_PARAM_0      0xE24
#define G_HW_PARAM_1      0xE28
#define G_DMA_GEN_CFG     0xE30
#define GM_DONE    (1u << 0)
#define GM_CANCEL  (1u << 4)
#define GM_ABORT   (1u << 5)
#define GM_ERRORS  ((7u << 1) | (3u << 24) | (3u << 28))
#define GM_ALL     ((0x7Fu << 0) | (3u << 22) | (3u << 24) | (3u << 26) | (3u << 28) | (1u << 30))
#define GENI_CMD_LIMIT_US  20000
