#include "kernel/types.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/riscv.h"

int
main(int argc, char *argv[])
{
  // your code here.  you should write the secret to fd 2 using write
  // (e.g., write(2, secret, 8)
  char *end = sbrk(PGSIZE*32);
  end += 16 * PGSIZE;
  write(2, end+32, 8);
  exit(1);
}
/*
实在是做不出来，网上看了别人做的才知道要算secret程序结束后先释放各种页，然后才释放程序内申请的页。
*/