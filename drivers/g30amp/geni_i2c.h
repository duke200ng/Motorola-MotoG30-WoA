#ifndef GENI_I2C_H
#define GENI_I2C_H
#define GI_OK       0
#define GI_NO_FW    1
#define GI_FIFO_OFF 2
#define GI_BAD_FIFO 3
#define GI_NACK     4
#define GI_BUS      5
#define GI_HW       6
#define GI_TIMEOUT  7
#define GI_SHORT    8

#define G_FORCE_DEFAULT   0x020
#define G_OUTPUT_CTRL     0x024
#define G_CGC_CTRL        0x028
#define G_SER_M_CLK_CFG   0x048
#define G_IF_DISABLE_RO   0x064
#define G_FW_REVISION_RO  0x068
#define G_CLK_SEL         0x07C
#define G_BYTE_GRAN       0x254
#define G_DMA_MODE_EN     0x258
#define G_TX_PACK0        0x260
#define G_TX_PACK1        0x264
#define G_I2C_TX_LEN      0x26C
#define G_I2C_RX_LEN      0x270
#define G_I2C_SCL         0x278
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

#define GM_DONE   (1u << 0)
#define GM_CANCEL (1u << 4)
#define GM_ABORT  (1u << 5)
#define GM_NACK   (1u << 10)
#define GM_BUS    ((1u << 12) | (1u << 13))
#define GM_HW     ((7u << 1) | (3u << 24) | (3u << 28))
#define GI_LIMIT_US 20000

typedef struct { u32 fw, ifdis, hw0, hw1, last_irq; } GENI_I2C;

GINLINE u32 GiInit (GENI_I2C *g)
{
  u32 txd, rxd;
  g->last_irq = 0;
  g->fw = GRD (G_FW_REVISION_RO); g->ifdis = GRD (G_IF_DISABLE_RO); g->hw0 = GRD (G_HW_PARAM_0); g->hw1 = GRD (G_HW_PARAM_1);
  if (((g->fw >> 8) & 0xFF) != 3) return GI_NO_FW;
  if ((g->ifdis & 1) != 0) return GI_FIFO_OFF;
  txd = (g->hw0 >> 16) & 0x3F; rxd = (g->hw1 >> 16) & 0x3F;
  if (txd < 4 || rxd < 4 || ((g->hw0 >> 24) & 0x3F) != 32 || ((g->hw1 >> 24) & 0x3F) != 32) return GI_BAD_FIFO;

  GWR (G_GSI_EVENT_EN, 0);
  GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF); GWR (G_S_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (G_DMA_TX_IRQ_CLR, 0xFFFFFFFF); GWR (G_DMA_RX_IRQ_CLR, 0xFFFFFFFF);
  GWR (G_IRQ_EN, 0xF);
  GWR (G_CGC_CTRL, GRD (G_CGC_CTRL) | 0x7F);
  GWR (G_DMA_GEN_CFG, GRD (G_DMA_GEN_CFG) | 0xF);
  GWR (G_OUTPUT_CTRL, 0x7F);
  GWR (G_FORCE_DEFAULT, 1);
  GWR (G_DMA_MODE_EN, GRD (G_DMA_MODE_EN) & ~1u);
  GWR (G_RX_WM, txd - 3); GWR (G_RX_RFR_WM, txd - 2); GWR (G_TX_WM, 0);
  GWR (G_M_IRQ_EN, 0x7FC07FFFu);
  GWR (G_TX_PACK0, 0x0007F8FE); GWR (G_TX_PACK1, 0x000FFEFE);
  GWR (G_RX_PACK0, 0x0007F8FE); GWR (G_RX_PACK1, 0x000FFEFE);
  GWR (G_BYTE_GRAN, 0);
  GWR (G_CLK_SEL, 0);
  GWR (G_SER_M_CLK_CFG, (7u << 4) | 1);
  GWR (G_I2C_SCL, (10u << 20) | (12u << 10) | 26);
  return GI_OK;
}

GINLINE void GiQuiet (void) { GWR (G_M_IRQ_EN, 0); GWR (G_IRQ_EN, 0); GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF); }

GINLINE u32 GiWait (u32 bits, u32 limit)
{
  u32 t, s;
  for (t = 0; ; t++) { s = GRD (G_M_IRQ_STATUS); if ((s & bits) != 0 || t >= limit) return s; GDELAY (1); }
}

GINLINE void GiDrain (void) { u32 n; for (n = 0; n < 64 && (GRD (G_RX_FIFO_STATUS) & 0x01FFFFFF) != 0; n++) (void) GRD (G_RX_FIFO); }

GINLINE u32 GiFinish (GENI_I2C *g)
{
  u32 s = GiWait (GM_DONE | GM_NACK | GM_BUS | GM_HW, GI_LIMIT_US);
  if ((s & GM_DONE) != 0 && (s & (GM_NACK | GM_BUS | GM_HW)) == 0) return GI_OK;
  if ((s & GM_DONE) == 0) s |= GiWait (GM_DONE, 1000);
  g->last_irq = s;
  if ((s & GM_DONE) == 0) {
    GWR (G_M_CMD_CTRL, 4);
    if ((GiWait (GM_CANCEL, 2000) & GM_CANCEL) == 0) { GWR (G_M_CMD_CTRL, 2); (void) GiWait (GM_ABORT, 2000); }
  }
  GiDrain ();
  GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF);
  return (s & GM_NACK) ? GI_NACK : (s & GM_BUS) ? GI_BUS : (s & GM_HW) ? GI_HW : GI_TIMEOUT;
}

GINLINE u32 GiRead (GENI_I2C *g, u32 addr, u8 reg, u8 *out, u32 len)
{
  u32 e, w, i;
  if (len == 0 || len > 4 || addr > 0x7F) return GI_HW;
  GiDrain ();
  GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (G_I2C_TX_LEN, 1);
  GWR (G_M_CMD0, (1u << 27) | (addr << 9) | 4);
  GWR (G_TX_FIFO, reg);
  e = GiFinish (g);
  if (e != GI_OK) return e;
  GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (G_I2C_RX_LEN, len);
  GWR (G_M_CMD0, (2u << 27) | (addr << 9));
  e = GiFinish (g);
  if (e != GI_OK) return e;
  for (i = 0; i < 1000 && (GRD (G_RX_FIFO_STATUS) & 0x01FFFFFF) == 0; i++) GDELAY (1);
  if (i == 1000) return GI_SHORT;
  w = GRD (G_RX_FIFO);
  for (i = 0; i < len; i++) out[i] = (u8) (w >> (8 * i));
  return GI_OK;
}

#ifdef GI_WITH_WRITE

GINLINE u32 GiWrite16 (GENI_I2C *g, u32 addr, u8 reg, u16 val)
{
  if (addr > 0x7F) return GI_HW;
  GiDrain ();
  GWR (G_M_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (G_I2C_TX_LEN, 3);
  GWR (G_M_CMD0, (1u << 27) | (addr << 9));
  GWR (G_TX_FIFO, (u32) reg | ((u32) (val >> 8) << 8) | ((u32) (val & 0xFF) << 16));
  return GiFinish (g);
}
#endif
#endif
