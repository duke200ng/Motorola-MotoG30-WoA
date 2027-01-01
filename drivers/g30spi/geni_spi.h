#ifndef GENI_SPI_H
#define GENI_SPI_H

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

typedef struct {
  void *ctx;
  u32  fw, ifdis, hw0, hw1;
  u32  chunk;
  u32  last_irq;
} GENI_SPI;

GINLINE u32 GeniInit (GENI_SPI *g, u32 cs, u32 cpha, u32 clk_div)
{
  void *c = g->ctx;
  u32  txd, rxd;

  g->last_irq = 0;
  g->fw    = GRD (c, G_FW_REVISION_RO);
  g->ifdis = GRD (c, G_IF_DISABLE_RO);
  g->hw0   = GRD (c, G_HW_PARAM_0);
  g->hw1   = GRD (c, G_HW_PARAM_1);
  if (((g->fw >> 8) & 0xFF) != 1) return GE_NO_FW;
  if ((g->ifdis & 1) != 0)        return GE_FIFO_OFF;
  txd = (g->hw0 >> 16) & 0x3F;
  rxd = (g->hw1 >> 16) & 0x3F;
  if (txd < 4 || rxd < 4 || ((g->hw0 >> 24) & 0x3F) != 32 || ((g->hw1 >> 24) & 0x3F) != 32) return GE_BAD_FIFO;
  g->chunk = (((txd < rxd) ? txd : rxd) - 2) * 4;

  GWR (c, G_GSI_EVENT_EN, 0);
  GWR (c, G_M_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (c, G_S_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (c, G_DMA_TX_IRQ_CLR, 0xFFFFFFFF);
  GWR (c, G_DMA_RX_IRQ_CLR, 0xFFFFFFFF);
  GWR (c, G_IRQ_EN, 0xF);
  GWR (c, G_CGC_CTRL, GRD (c, G_CGC_CTRL) | 0x7F);
  GWR (c, G_DMA_GEN_CFG, GRD (c, G_DMA_GEN_CFG) | 0xF);
  GWR (c, G_OUTPUT_CTRL, 0x7F);
  GWR (c, G_FORCE_DEFAULT, 1);
  GWR (c, G_DMA_MODE_EN, GRD (c, G_DMA_MODE_EN) & ~1u);
  GWR (c, G_RX_WM, txd - 3);
  GWR (c, G_RX_RFR_WM, txd - 2);
  GWR (c, G_TX_WM, 0);
  GWR (c, G_M_IRQ_EN, GRD (c, G_M_IRQ_EN) | GM_ALL);

  GWR (c, G_SPI_LOOPBACK, 0);
  GWR (c, G_SPI_DEMUX_SEL, cs);
  GWR (c, G_SPI_CPHA, cpha);
  GWR (c, G_SPI_CPOL, 0);
  GWR (c, G_SPI_DEMUX_INV, 0);
  GWR (c, G_SPI_TRANS_CFG, GRD (c, G_SPI_TRANS_CFG) & ~2u);
  GWR (c, G_SPI_DELAY_CNT, 0);
  GWR (c, G_TX_PACK0, 0x0007F8FE);
  GWR (c, G_TX_PACK1, 0x000FFEFE);
  GWR (c, G_RX_PACK0, 0x0007F8FE);
  GWR (c, G_RX_PACK1, 0x000FFEFE);
  GWR (c, G_BYTE_GRAN, 0);
  GWR (c, G_SPI_WORD_LEN, 4);
  GWR (c, G_CLK_SEL, 0);
  GWR (c, G_SER_M_CLK_CFG, (clk_div << 4) | 1);
  return GE_OK;
}

GINLINE u32 GeniWait (GENI_SPI *g, u32 bits, u32 limit_us)
{
  u32 t, s;
  for (t = 0; ; t++) {
    s = GRD (g->ctx, G_M_IRQ_STATUS);
    if ((s & bits) != 0 || t >= limit_us) return s;
    GDELAY (1);
  }
}

GINLINE void GeniRecover (GENI_SPI *g)
{
  void *c = g->ctx;
  u32  n;

  GWR (c, G_M_IRQ_CLEAR, 0xFFFFFFFF);
  GWR (c, G_M_CMD_CTRL, 4);
  if ((GeniWait (g, GM_CANCEL, 2000) & GM_CANCEL) == 0) {
    GWR (c, G_M_CMD_CTRL, 2);
    GeniWait (g, GM_ABORT, 2000);
  }
  for (n = 0; n < 64 && (GRD (c, G_RX_FIFO_STATUS) & 0x01FFFFFF) != 0; n++) (void) GRD (c, G_RX_FIFO);
  GWR (c, G_M_IRQ_CLEAR, 0xFFFFFFFF);
}

GINLINE u32 GeniXfer (GENI_SPI *g, const u8 *tx, u8 *rx, u32 len, u32 keep_cs)
{
  void *c = g->ctx;
  u32  done = 0;

  while (done < len) {
    u32 n = len - done, i, j, w, s, got, cmd = (rx != 0) ? 3u : 1u;
    if (n > g->chunk) n = g->chunk;

    for (i = 0; i < 64 && (GRD (c, G_RX_FIFO_STATUS) & 0x01FFFFFF) != 0; i++) (void) GRD (c, G_RX_FIFO);
    GWR (c, G_M_IRQ_CLEAR, 0xFFFFFFFF);
    GWR (c, G_SPI_TX_LEN, n);
    if (rx != 0) GWR (c, G_SPI_RX_LEN, n);
    GWR (c, G_M_CMD0, (cmd << 27) | ((keep_cs != 0 || done + n < len) ? 4u : 0u));

    for (i = 0; i < n; i += 4) {
      w = 0;
      if (tx != 0) for (j = 0; j < 4 && i + j < n; j++) w |= (u32) tx[done + i + j] << (8 * j);
      GWR (c, G_TX_FIFO, w);
    }

    s = GeniWait (g, GM_DONE | GM_ERRORS, GENI_CMD_LIMIT_US);
    if ((s & GM_ERRORS) != 0 || (s & GM_DONE) == 0) {
      g->last_irq = s;
      GeniRecover (g);
      return (s & GM_ERRORS) ? GE_HW_ERR : GE_TIMEOUT;
    }
    if (rx != 0) {
      for (got = 0; got < n; got += 4) {
        for (i = 0; i < 1000 && (GRD (c, G_RX_FIFO_STATUS) & 0x01FFFFFF) == 0; i++) GDELAY (1);
        if (i == 1000) { g->last_irq = s; GeniRecover (g); return GE_SHORT_RX; }
        w = GRD (c, G_RX_FIFO);
        for (j = 0; j < 4 && got + j < n; j++) rx[done + got + j] = (u8) (w >> (8 * j));
      }
    }
    done += n;
  }
  return GE_OK;
}

GINLINE u32 GeniLoopback (GENI_SPI *g)
{
  u8  t[70], r[70];
  u32 i, e;

  for (i = 0; i < sizeof (t); i++) { t[i] = (u8) (i * 37); r[i] = 0xEE; }
  GWR (g->ctx, G_SPI_LOOPBACK, 1);
  e = GeniXfer (g, t, r, sizeof (t), 0);
  GWR (g->ctx, G_SPI_LOOPBACK, 0);
  if (e != GE_OK) return e;
  for (i = 0; i < sizeof (t); i++) if (t[i] != r[i]) return GE_LOOPBACK;
  return GE_OK;
}

GINLINE void GeniSelect (GENI_SPI *g, u32 cs, u32 cpha)
{
  GWR (g->ctx, G_SPI_DEMUX_SEL, cs);
  GWR (g->ctx, G_SPI_CPHA, cpha);
}

GINLINE u32 NvtPage (GENI_SPI *g, u32 addr)
{
  u8 b[3];
  b[0] = 0xFF; b[1] = (u8) (addr >> 15); b[2] = (u8) (addr >> 7);
  return GeniXfer (g, b, 0, 3, 0);
}

GINLINE u32 NvtPoke (GENI_SPI *g, u32 addr, u8 val)
{
  u8  b[2];
  u32 e = NvtPage (g, addr);
  b[0] = (u8) (addr | 0x80); b[1] = val;
  return (e != GE_OK) ? e : GeniXfer (g, b, 0, 2, 0);
}

GINLINE u32 NvtId (GENI_SPI *g)
{
  u8  t[8], r[8];
  u32 i;
  for (i = 0; i < 8; i++) { t[i] = 0; r[i] = 0; }
  t[0] = 0x4E;
  if (NvtPage (g, 0x1F64E) != GE_OK || GeniXfer (g, t, r, 8, 0) != GE_OK) return 0;
  return ((u32) r[5] << 16) | ((u32) r[6] << 8) | r[7];
}

GINLINE void NvtReset (GENI_SPI *g)
{
  u32 i;
  NvtPoke (g, 0x7FFF80, 0x5A);
  for (i = 0; i < 20; i++) GDELAY (50);
  NvtPoke (g, 0x3F0FE, 0x69);
  for (i = 0; i < 100; i++) GDELAY (50);
  NvtPoke (g, 0x3F310, 0x00);
}

#define NVT_TRIES 6
GINLINE u32 NvtCandidate (u32 i)
{
  return (i == 0) ? 0x00u : (i == 1) ? 0x01u : (i == 2) ? 0x30u : (i == 3) ? 0x31u : (i == 4) ? 0x10u : 0x20u;
}
GINLINE u32 NvtFind (GENI_SPI *g, u32 *ids)
{
  u32 i;
  for (i = 0; i < NVT_TRIES; i++) ids[i] = 0;
  for (i = 0; i < NVT_TRIES; i++) {
    GeniSelect (g, NvtCandidate (i) >> 4, NvtCandidate (i) & 1);
    ids[i] = NvtId (g);
    if (ids[i] != 0x256503) { NvtReset (g); ids[i] = NvtId (g); }
    if (ids[i] == 0x256503) return i + 1;
  }
  GeniSelect (g, 0, 0);
  return 0;
}
#endif
