#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"

void prime(int) __attribute__((noreturn));
//递归函数
void prime(int fd){
    int prime_num;
    if(read(fd,&prime_num,sizeof(int)) == 0){
        close(fd);
        exit(0);
    }
    printf("prime %d\n",prime_num);

    int new_p[2];
    pipe(new_p);

    if(fork() == 0){//子进程
        close(fd);
        close(new_p[1]);
        prime(new_p[0]);
    } else{//父进程
        int buf;
        close(new_p[0]);
        while(read(fd,&buf,sizeof(int))){
            if(buf % prime_num != 0){
                write(new_p[1],&buf,sizeof(int));
            }
        }
        close(new_p[1]);
        close(fd);
        wait(0);
        exit(0);
    }
}

int
main(int argc, char *argv[])
{
int p[2];
pipe(p);

if(fork() == 0){//子进程
    close(p[1]);
    prime(p[0]);
    exit(0);
} else{//父进程
    close(p[0]);
    for(int i =2;i <= 280;i++){
        write(p[1],&i,sizeof(i));
    }
    close(p[1]);
    wait(0);
    exit(0);
}
}
