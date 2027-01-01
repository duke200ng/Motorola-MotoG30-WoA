#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned char u8; typedef unsigned int u32;
#include "geni_names.gen.h"
static u32 R[0x1000], txq[64], rxq[64]; static int txn, rxn, cmd, tlen, rlen, sent, us, fault, busy, dead_wait;
static u8 mem[1 << 24]; static u32 page; static int csn; static u8 csb[40000]; static int cslen, msgs, maxrx; static u32 cmds;
static void cs_end(void){ if(!cslen) return; msgs++; if(csb[0]==0xFF) page=((u32)csb[1]<<15)|((u32)csb[2]<<7);
  else if(csb[0]&0x80) for(int i=1;i<cslen;i++) mem[page+(csb[0]&0x7F)+i-1]=csb[i]; cslen=0; }
static u32 want=0x31; static u8 chip(u8 b){ u8 o=0; if(((R[G_SPI_DEMUX_SEL/4]<<4)|R[G_SPI_CPHA/4])!=want) return 0xFF; if(cslen>=2 && !(csb[0]&0x80)) o=mem[page+csb[0]+cslen-2]; csb[cslen++]=b; return o; }
static void run(void){
  if(!busy||fault==1) return; int n=tlen; if(txn*4<n) return; 
  for(int i=0;i<n;i++){ u8 b=(u8)(txq[i/4]>>(8*(i&3))),o=(R[G_SPI_LOOPBACK/4]&1)?b:chip(b); if((cmd>>27)&2){ if(!(i&3)) rxq[rxn++]=0; rxq[rxn-1]|=(u32)o<<(8*(i&3)); } }
  if(rxn>16){ puts("RX OVERFLOW"); exit(1);} if(rxn>maxrx) maxrx=rxn;
  if(!(cmd&4)) cs_end(); txn=0; busy=0; R[G_M_IRQ_STATUS/4]|=(fault==2)?8:1; }
static u32 rd(u32 o){ if(o==G_M_IRQ_STATUS){run();return R[o/4];} if(o==G_RX_FIFO_STATUS) return rxn; if(o==G_RX_FIFO){ if(!rxn){puts("RX UNDERRUN");exit(1);} u32 v=rxq[0]; memmove(rxq,rxq+1,sizeof(rxq)-4); rxn--; return v;} return R[o/4]; }
static void wr(u32 o,u32 v){ if(o&3||o>=0x4000){puts("BAD OFFSET");exit(1);} if(o==G_M_IRQ_CLEAR){R[G_M_IRQ_STATUS/4]&=~v;return;}
  if(o==G_M_CMD0){ if(busy){puts("CMD WHILE BUSY");exit(1);} cmds++; cmd=v; tlen=R[G_SPI_TX_LEN/4]; rlen=R[G_SPI_RX_LEN/4]; if(((v>>27)&2)&&rlen!=tlen){puts("LEN MISMATCH");exit(1);} busy=1; txn=0; return; }
  if(o==G_TX_FIFO){ if(!busy||txn>=16){puts("TX OVERFLOW");exit(1);} txq[txn++]=v; return; }
  if(o==G_M_CMD_CTRL){ busy=0; txn=0; cslen=0; if(fault!=3) R[G_M_IRQ_STATUS/4]|=(v==4)?16:32; return; } R[o/4]=v; }
#define GINLINE static
#define GRD(c,o) rd(o)
#define GWR(c,o,v) wr(o,v)
#define GDELAY(n) (us+=(n))
#include "geni_spi.h"
static GENI_SPI g; static int bad;
#define CK(x) do{ if(!(x)){ printf("FAIL line %d: %s\n",__LINE__,#x); bad++; } }while(0)
static u32 wrp(u32 a){ u8 b[3]={0xFF,(u8)(a>>15),(u8)(a>>7)}; return GeniXfer(&g,b,0,3,0); }
int main(void){
  static u8 a[17000], b[17000]; u32 e;
  CK(GeniInit(&g,3,1,3)==GE_NO_FW); R[G_FW_REVISION_RO/4]=0x103; R[G_IF_DISABLE_RO/4]=1; CK(GeniInit(&g,3,1,3)==GE_FIFO_OFF);
  R[G_IF_DISABLE_RO/4]=0; CK(GeniInit(&g,3,1,3)==GE_BAD_FIFO); R[G_HW_PARAM_0/4]=R[G_HW_PARAM_1/4]=0x20100000; CK(GeniInit(&g,3,1,3)==GE_OK);
  CK(g.chunk==56); CK(R[G_SPI_DEMUX_SEL/4]==3&&R[G_SPI_CPHA/4]==1&&R[G_SER_M_CLK_CFG/4]==0x31);
  CK(GeniLoopback(&g)==GE_OK); CK(msgs==0); CK(R[G_SPI_LOOPBACK/4]==0);
  memcpy(mem+0x1F64E,"\x0A\xFF\xFF\x25\x65\x03",6); CK(wrp(0x1F64E)==0);
  CK(GeniXfer(&g,0,b,2+78+6,0)==0); CK(!memcmp(b+2+0x4E,mem+0x1F64E,6));
  { u8 t[8]={0x4E}; CK(GeniXfer(&g,t,b,8,0)==0); CK(b[5]==0x25&&b[6]==0x65&&b[7]==0x03); }
  for(u32 n=1;n<=300;n++){ int m=msgs; a[0]=0x80; for(u32 i=1;i<=n;i++) a[i]=(u8)(rand()); CK(wrp(0x20000)==0); CK(GeniXfer(&g,a,0,n+1,0)==0); CK(msgs==m+2); CK(!memcmp(mem+0x20000,a+1,n)); CK(GeniXfer(&g,0,b,n+2,0)==0); CK(!memcmp(b+2,a+1,n)); }
  a[0]=0x80; for(u32 i=1;i<=16384;i++) a[i]=(u8)rand(); us=0; cmds=0; CK(wrp(0x30000)==0); CK(GeniXfer(&g,a,0,16385,0)==0); CK(!memcmp(mem+0x30000,a+1,16384)); printf("16 KB block: %u commands\n",cmds);
  { int m=msgs; u8 h[2]={0,0}; CK(wrp(0x30000)==0); CK(GeniXfer(&g,h,0,2,1)==0); CK(GeniXfer(&g,0,b,100,0)==0); CK(msgs==m+2); CK(!memcmp(b,a+1,100)); }
  fault=1; us=0; CK((e=GeniXfer(&g,0,b,70,0))==GE_TIMEOUT); CK(us<30000); printf("dead engine: gives up after %d us\n",us); fault=0; CK(GeniXfer(&g,0,b,70,0)==0);
  fault=2; CK(GeniXfer(&g,0,b,70,0)==GE_HW_ERR); CK(g.last_irq&8); fault=0; CK(GeniXfer(&g,0,b,70,0)==0);
  { u32 id[NVT_TRIES], k; for(k=0;k<NVT_TRIES;k++){ want=NvtCandidate(k); page=0; CK(NvtFind(&g,id)==k+1); CK(id[k]==0x256503); CK(((R[G_SPI_DEMUX_SEL/4]<<4)|R[G_SPI_CPHA/4])==want); if(k) CK(id[0]==0xFFFFFF); }
    want=0x99; us=0; CK(NvtFind(&g,id)==0); CK(R[G_SPI_DEMUX_SEL/4]==0&&R[G_SPI_CPHA/4]==0); printf("no chip: search ends after %d us\n",us); }
  printf(bad?"%d checks FAILED\n":"all checks right, largest receive use %d of 16\n",bad?bad:maxrx); return bad; }
