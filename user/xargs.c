/*
自己写的思路跟ai差太多，让ai修改改的面目全非，就成这样了，反正过了make grade
*/
#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/param.h"
#include "user/user.h"
int
main(int argc, char *argv[])
{

    char *new_argv[MAXARG];
    char line[512];
    int base_argc = argc - 1;
    for (int i = 1; i < argc; i++) {
        new_argv[i - 1] = argv[i];
    }
    
    while(1){
        int char_index = 0;
        char c;
        //读取一行
        while(read(0, &c, 1) > 0){
            if(c == '\n'){
                break;
            }
            line[char_index++] = c;
        }

        if (char_index == 0) {
            break; 
        }
        
        line[char_index] = '\0';

        int current_argc = base_argc;
        char *p = line;
        while(*p != '\0'){
            if(*p == '\0'){
                break;
            }
            new_argv[current_argc++] = p;

            while(*p != ' ' && *p != '\0'){
                p++;
            }

            if(*p == ' '){
                *p = '\0';
                p++;
            }
        }
        new_argv[current_argc] = 0;

        if(fork() == 0){
            exec(new_argv[0], new_argv);
        }else{
            wait(0);
        }
    }
    exit(0);
}
