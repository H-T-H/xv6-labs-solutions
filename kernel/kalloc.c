// Physical memory allocator, for user processes,
// kernel stacks, page-table pages,
// and pipe buffers. Allocates whole 4096-byte pages.

#include "types.h"
#include "param.h"
#include "memlayout.h"
#include "spinlock.h"
#include "riscv.h"
#include "defs.h"

void freerange(void *pa_start, void *pa_end);

extern char end[]; // first address after kernel.
                   // defined by kernel.ld.

struct run {
  struct run *next;
};

struct {
  struct spinlock lock;
  struct run *freelist;
  int freecount;//记录空闲页面数量
} kmem[NCPU];

void
kinit()
{
  for(int i = 0; i < NCPU; i++){
    initlock(&kmem[i].lock, "kmem");//给所有cpu初始化锁
    kmem[i].freecount = 0;//初始化计数器
  }
  
  freerange(end, (void*)PHYSTOP);
}

void
freerange(void *pa_start, void *pa_end)
{
  char *p;
  p = (char*)PGROUNDUP((uint64)pa_start);
  for(; p + PGSIZE <= (char*)pa_end; p += PGSIZE)
    kfree(p);
}

// Free the page of physical memory pointed at by pa,
// which normally should have been returned by a
// call to kalloc().  (The exception is when
// initializing the allocator; see kinit above.)
void
kfree(void *pa)
{
  push_off();//关中断
  int id = cpuid();
  pop_off();//开中断

  struct run *r;
  if(((uint64)pa % PGSIZE) != 0 || (char*)pa < end || (uint64)pa >= PHYSTOP)
    panic("kfree");

  // Fill with junk to catch dangling refs.
  memset(pa, 1, PGSIZE);

  r = (struct run*)pa;

  acquire(&kmem[id].lock);
  r->next = kmem[id].freelist;
  kmem[id].freelist = r;
  kmem[id].freecount++;//计数器+1
  release(&kmem[id].lock);
}

// Allocate one 4096-byte page of physical memory.
// Returns a pointer that the kernel can use.
// Returns 0 if the memory cannot be allocated.

//逻辑: 判断是否有空页，如果没空页则进行窃取程序，从其他cpu窃取一些页面
//窃取程序：尝试读取其他cpu的空页情况，如果都没空页则报错
//有空页，则从拥有最多空页的cpu那里获取一半的页面
//然后进行分配
void *
kalloc(void)
{
  struct run *r;
  //判断当前是否有空页

  push_off();//关中断
  int id = cpuid();
  pop_off();//开中断

  acquire(&kmem[id].lock);//获取锁

  r = kmem[id].freelist;
  if(!r){//如果没有页面，执行窃取程序
    release(&kmem[id].lock);//先释放锁
    stealpage(id);//偷一些页面到编号号为id的cpu
    acquire(&kmem[id].lock);//结束后重新获取锁
    r = kmem[id].freelist;//更新r
  }
  //再次检查是否有空页,如果依然没有页面,则所有page均耗尽
  
  if(!r){//如果还是没有页面
    release(&kmem[id].lock);//释放锁
    return 0;
  } else{//有页面，开始分配
    kmem[id].freelist = r->next;
    kmem[id].freecount--;//计数器-1
    release(&kmem[id].lock);//释放锁

    memset((char*)r, 5, PGSIZE); // fill with junk
    return (void*)r;
  }
}

//辅助函数，从遍历到的第一个有页面的cpu窃取一些页面
void stealpage(int id){
  for(int i = (id + 1) % 8; i != id; i = (i + 1) % 8){//遍历所有cpu,除了自己
    //获取空闲页面数量
    //获取锁,先获取id小的锁
    if(id > i){
      acquire(&kmem[i].lock);
      acquire(&kmem[id].lock);
    } else{
      acquire(&kmem[id].lock);
      acquire(&kmem[i].lock);
    }
    int count = kmem[i].freecount;
    if(count == 0){//该cpu也没页面,跳过该cpu
      //释放两个锁
      if(id > i){
        release(&kmem[id].lock);
        release(&kmem[i].lock);
      } else{
        release(&kmem[i].lock);
        release(&kmem[id].lock);
      }
      continue;
    } else if(count == 1){//只有一个，全偷了
      struct run *stolen_page = kmem[i].freelist;
      kmem[i].freelist = 0;
      kmem[i].freecount = 0;
      stolen_page->next = kmem[id].freelist;
      kmem[id].freelist = stolen_page;
      kmem[id].freecount++;

      //偷完释放锁
      if(id > i){
        release(&kmem[id].lock);
        release(&kmem[i].lock);
      } else{
        release(&kmem[i].lock);
        release(&kmem[id].lock);
      }
    } else{//该cpu有2个以上页面,开始偷
      int n_to_steal = count / 2;
      
      struct run *stolen_head = kmem[i].freelist;
      struct run *stolen_tail = stolen_head;
      for(int j = 0; j < n_to_steal - 1; j++){
        stolen_tail = stolen_tail->next;
      }
      
      // 3. 更新被偷CPU(i)的空闲链表和计数
      kmem[i].freelist = stolen_tail->next;
      kmem[i].freecount -= n_to_steal;
      
      // 4. 断开被偷走的链表，使其成为一个独立的链表
      stolen_tail->next = kmem[id].freelist;
      
      // 5. 将偷来的链表交给当前CPU(id)
      kmem[id].freelist = stolen_head;
      kmem[id].freecount += n_to_steal;
      //偷完释放锁
      if(id > i){
        release(&kmem[id].lock);
        release(&kmem[i].lock);
      } else{
        release(&kmem[i].lock);
        release(&kmem[id].lock);
      }
      return;//已完成，跳出循环
    }
  }
}