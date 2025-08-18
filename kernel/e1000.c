#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"
#include "e1000_dev.h"

#define TX_RING_SIZE 16
static struct tx_desc tx_ring[TX_RING_SIZE] __attribute__((aligned(16)));
static char *tx_bufs[TX_RING_SIZE];

#define RX_RING_SIZE 16
static struct rx_desc rx_ring[RX_RING_SIZE] __attribute__((aligned(16)));
static char *rx_bufs[RX_RING_SIZE];

// remember where the e1000's registers live.
static volatile uint32 *regs;

struct spinlock e1000_lock;

// called by pci_init().
// xregs is the memory address at which the
// e1000's registers are mapped.
void
e1000_init(uint32 *xregs)
{
  int i;

  initlock(&e1000_lock, "e1000");

  regs = xregs;

  // Reset the device
  regs[E1000_IMS] = 0; // disable interrupts
  regs[E1000_CTL] |= E1000_CTL_RST;
  regs[E1000_IMS] = 0; // redisable interrupts
  __sync_synchronize();

  // [E1000 14.5] Transmit initialization
  memset(tx_ring, 0, sizeof(tx_ring));
  for (i = 0; i < TX_RING_SIZE; i++) {
    tx_ring[i].status = E1000_TXD_STAT_DD;
    tx_bufs[i] = 0;
  }
  regs[E1000_TDBAL] = (uint64) tx_ring;
  if(sizeof(tx_ring) % 128 != 0)
    panic("e1000");
  regs[E1000_TDLEN] = sizeof(tx_ring);
  regs[E1000_TDH] = regs[E1000_TDT] = 0;
  
  // [E1000 14.4] Receive initialization
  memset(rx_ring, 0, sizeof(rx_ring));
  for (i = 0; i < RX_RING_SIZE; i++) {
    rx_bufs[i] = kalloc();
    if (!rx_bufs[i])
      panic("e1000");
    rx_ring[i].addr = (uint64) rx_bufs[i];
  }
  regs[E1000_RDBAL] = (uint64) rx_ring;
  if(sizeof(rx_ring) % 128 != 0)
    panic("e1000");
  regs[E1000_RDH] = 0;
  regs[E1000_RDT] = RX_RING_SIZE - 1;
  regs[E1000_RDLEN] = sizeof(rx_ring);

  // filter by qemu's MAC address, 52:54:00:12:34:56
  regs[E1000_RA] = 0x12005452;
  regs[E1000_RA+1] = 0x5634 | (1<<31);
  // multicast table
  for (int i = 0; i < 4096/32; i++)
    regs[E1000_MTA + i] = 0;

  // transmitter control bits.
  regs[E1000_TCTL] = E1000_TCTL_EN |  // enable
    E1000_TCTL_PSP |                  // pad short packets
    (0x10 << E1000_TCTL_CT_SHIFT) |   // collision stuff
    (0x40 << E1000_TCTL_COLD_SHIFT);
  regs[E1000_TIPG] = 10 | (8<<10) | (6<<20); // inter-pkt gap

  // receiver control bits.
  regs[E1000_RCTL] = E1000_RCTL_EN | // enable receiver
    E1000_RCTL_BAM |                 // enable broadcast
    E1000_RCTL_SZ_2048 |             // 2048-byte rx buffers
    E1000_RCTL_SECRC;                // strip CRC
  
  // ask e1000 for receive interrupts.
  regs[E1000_RDTR] = 0; // interrupt after every received packet (no timer)
  regs[E1000_RADV] = 0; // interrupt after every packet (no timer)
  regs[E1000_IMS] = (1 << 7); // RXDW -- Receiver Descriptor Write Back
}

int
e1000_transmit(char *buf, int len)
{
  acquire(&e1000_lock);
  //获取寄存器内容
  uint index = regs[E1000_TDT];
  struct tx_desc *desc = &tx_ring[index];
  if((desc->status & E1000_TXD_STAT_DD) == 0){//没有设置说明还没有完成之前的传输请求
    release(&e1000_lock);
    return -1;
  }
  if(tx_bufs[index])//如果有上次遗留的页面则释放
    kfree(tx_bufs[index]);
  tx_bufs[index] = buf;
  desc->addr = (uint64)buf;
  desc->cmd = E1000_TXD_CMD_EOP | E1000_TXD_CMD_RS;
  desc->status = 0;
  desc->length = len;
  regs[E1000_TDT] = (index + 1) % TX_RING_SIZE;//+1并取模
  release(&e1000_lock);
  return 0;
}

static void
e1000_recv(void)
{
  int count = 0;//记录这次需要发送多少个数据包
  struct{
    int length;
    uint64 addr;
  }data[RX_RING_SIZE];//取出的数据存放在这个数组里

  acquire(&e1000_lock);
  //先循环取出数据
  uint index = (regs[E1000_RDT] + 1) % RX_RING_SIZE;//第一个检查的索引
  struct rx_desc *desc = &rx_ring[index];
  while((desc->status & E1000_RXD_STAT_DD)){//循环取出所有环中的数据包
    if(count > 16){//超过16个包,跳出循环.
      break;
    }
    data[count].addr = desc->addr;//复制数据地址
    data[count].length = desc->length;//复制数据长度
    count++;

    //申请新页替换发送出去的数据包
    char *mem = kalloc();
    desc->addr = (uint64)mem;
    desc->status = 0;//status位清零
    
    //更新RDT寄存器
    regs[E1000_RDT] = index;

    //更新desc
    index = (index + 1) % RX_RING_SIZE;
    desc = &rx_ring[index];
  }
  release(&e1000_lock);

  //循环提交数据包
  for(int i = 0; i < count; i++){
    net_rx((char*)data[i].addr, data[i].length);
  }
}

void
e1000_intr(void)
{
  // tell the e1000 we've seen this interrupt;
  // without this the e1000 won't raise any
  // further interrupts.
  regs[E1000_ICR] = 0xffffffff;

  e1000_recv();
}
