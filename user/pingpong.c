#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

int
main(int argc, char *argv[])
{
    int p1[2];
    int p2[2];
    pipe(p1);
    pipe(p2);
    if(fork() == 0){//子进程
        close(p1[1]);//关闭pipe1写端
        close(p2[0]);//关闭pipe2读端
        char buf[1];
        read(p1[0],buf,1);
        printf("%d: received ping\n",getpid());
        write(p2[1],buf,1);
        close(p1[0]);
        close(p2[1]);
        exit(0);
    }else{//父进程
        close(p1[0]);
        close(p2[1]);
        char buf[1];
        buf[0] = 'p';
        write(p1[1],buf,1);
        read(p2[0],buf,1);
        printf("%d: received pong\n",getpid());
        close(p1[1]);//关闭pipe1写端
        close(p2[0]);//关闭pipe2读端
        exit(0);
    }
}
