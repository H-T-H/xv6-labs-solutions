#include "kernel/types.h"
#include "kernel/stat.h"
#include "user/user.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"

char*
fmtname(char *path)
{
  static char buf[DIRSIZ+1];
  char *p;

  // Find first character after last slash.
  for(p=path+strlen(path); p >= path && *p != '/'; p--);
  p++;

  // Return name.
  if(strlen(p) >= DIRSIZ)
    return p;
  memmove(buf, p, strlen(p));
  buf[strlen(p)] = 0;
  return buf;
}


void find(char *path,char *name){
    char new_path[512], *p;
    int fd;
    struct dirent de;
    struct stat st;
    char *no_path_1 = ".";
    char *no_path_2 = "..";
    fd = open(path, O_RDONLY);
    fstat(fd, &st);
    switch(st.type){
    case T_DEVICE://什么都不做
    case T_FILE://如果文件名匹配输出文件绝对位置
        if(!strcmp(name,fmtname(path))){
            printf("%s\n", path);
        }
        break;
    case T_DIR://遍历目录递归find
        strcpy(new_path, path);
        p = new_path+strlen(new_path);
        *p++ = '/';
        while(read(fd, &de, sizeof(de)) == sizeof(de)){
            if(de.inum == 0) // 跳过空的目录项
                continue;
            memmove(p, de.name, DIRSIZ);
            p[DIRSIZ] = 0;
            if(strcmp(fmtname(new_path), no_path_1) && strcmp(fmtname(new_path), no_path_2)){//如果不是.或者..则进行递归
                find(new_path,name);//对新path调用find
            }
        }
    }
    close(fd);
}

int
main(int argc, char *argv[])
{
char *path = argv[1];
char *name = argv[2];
find(path, name);
exit(0);
}
